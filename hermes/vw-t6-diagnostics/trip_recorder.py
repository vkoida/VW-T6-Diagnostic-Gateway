#!/usr/bin/env python3
"""Read-only MQTT subscriber, local trip recorder and offline reports."""
import argparse,csv,datetime as dt,json,math,os,re,sqlite3,time
from pathlib import Path
from vehicle import config,setting
BASE="vehicle/t6/"
DEFAULT="/opt/data/t6-analytics/vehicle_history.sqlite3"
UNITS=dict(rpm="rpm",speed="km/h",coolant="°C",load="%",intake_pressure="kPa",maf="g/s",fuel_level="%",ecu_voltage="V",oil_temperature="°C",fuel_rate="L/h",intake_temperature="°C",barometric_pressure="kPa",ambient_temperature="°C",engine_runtime="s",throttle_position="%",fuel_rail_pressure="kPa",accelerator_d="%",accelerator_e="%",absolute_load="%",egr_commanded="%",egr_error="%",actual_torque_percent="%",requested_torque_percent="%",reference_torque="N·m",mil_distance="km",distance_since_clear="km",warmups_since_clear="",catalyst_temperature_b1s1="°C",relative_throttle="%",mil="",dtc_count="",odometer="km",boost="kPa")
UNITS.update({"experimental_"+k:u for k,u in dict(dpf_soot_calc="g",dpf_soot_measured="g",dpf_distance="km",dpf_time="min",dpf_fuel="L",dpf_ash="g",dpf_regen_duration="s",ecu_odometer="km",dpf_inlet_temp="°C",dpf_outlet_temp="°C",dsg_temp="",dpf_soot_calc_alt="g",dpf_soot_measured_alt="g").items()})
UNITS.update({"egt_b1s"+str(i):"°C" for i in range(1,5)})
def stamp(t=None):
    return dt.datetime.fromtimestamp(time.time() if t is None else t,dt.timezone.utc).isoformat()
def open_db(path):
    p=Path(path).expanduser();p.parent.mkdir(parents=True,exist_ok=True,mode=0o700)
    fd=os.open(p,os.O_CREAT|os.O_RDWR,0o600);os.close(fd)
    db=sqlite3.connect(p,timeout=15)
    db.executescript("""
    CREATE TABLE IF NOT EXISTS trips(id INTEGER PRIMARY KEY AUTOINCREMENT,started REAL NOT NULL,ended REAL,reason TEXT,summary TEXT);
    CREATE TABLE IF NOT EXISTS samples(id INTEGER PRIMARY KEY,ts REAL NOT NULL,name TEXT NOT NULL,value REAL NOT NULL,trip_id INTEGER,firmware TEXT);
    CREATE INDEX IF NOT EXISTS trip_samples ON samples(trip_id,name,ts,id);
    CREATE INDEX IF NOT EXISTS name_time ON samples(name,ts);
    CREATE INDEX IF NOT EXISTS sample_time ON samples(ts);
    CREATE TABLE IF NOT EXISTS health(id INTEGER PRIMARY KEY CHECK(id=1),updated REAL,state TEXT);
    """)
    return db
def stats(db,where,args):
    result={}
    for name,n,lo,hi,avg in db.execute("SELECT name,count(*),min(value),max(value),avg(value) FROM samples WHERE "+where+" GROUP BY name",args):
        first=db.execute("SELECT ts,value FROM samples WHERE "+where+" AND name=? ORDER BY ts,id LIMIT 1",(*args,name)).fetchone()
        last=db.execute("SELECT ts,value FROM samples WHERE "+where+" AND name=? ORDER BY ts DESC,id DESC LIMIT 1",(*args,name)).fetchone()
        versions=[r[0] for r in db.execute("SELECT DISTINCT firmware FROM samples WHERE "+where+" AND name=?",(*args,name))]
        result[name]={"unit":UNITS.get(name),"samples":n,"min":lo,"max":hi,"sample_mean":avg,"first":first[1],"last":last[1],"first_utc":stamp(first[0]),"last_utc":stamp(last[0]),"firmware_versions":versions,"experimental":name.startswith("experimental_")}
    return result
def finish(db,tid,end,reason):
    report=stats(db,"trip_id=?",(tid,))
    db.execute("UPDATE trips SET ended=max(started,?),reason=?,summary=? WHERE id=? AND ended IS NULL",(end,reason,json.dumps(report,ensure_ascii=False,allow_nan=False),tid))
class Recorder:
    def __init__(self,db,days=90):
        self.db=db;self.days=days;self.tid=None;self.last_rpm=None;self.zero_since=None;self.last_uptime=None;self.firmware=None
        self.last_positive=None;self.last_data=None;self.last_prune=0;self.last_health=0
        self.health={"connected":False,"subscribed":False,"accepted":0,"rejected":0,"last_sample":None,"last_rejection":None}
        with db:
            for tid,start in db.execute("SELECT id,started FROM trips WHERE ended IS NULL").fetchall():
                end=db.execute("SELECT max(ts) FROM samples WHERE trip_id=?",(tid,)).fetchone()[0]
                finish(db,tid,end if end is not None else start,"recorder_restart")
    def close(self,reason,t):
        if self.tid is not None:
            finish(self.db,self.tid,self.last_data if self.last_data is not None else t,reason)
        self.tid=None;self.last_rpm=None;self.zero_since=None;self.last_positive=None;self.last_data=None
    def tick(self,t):
        with self.db:
            if self.tid is not None:
                if self.zero_since is not None and t-self.zero_since>=120:self.close("rpm_zero_timeout",t)
                elif self.last_rpm is not None and t-self.last_rpm>=180:self.close("rpm_missing_timeout",t)
            if t-self.last_prune>=3600:
                self.db.execute("DELETE FROM samples WHERE ts<?",(t-self.days*86400,))
                self.last_prune=t
            if t-self.last_health>=30:
                self.db.execute("INSERT OR REPLACE INTO health VALUES(1,?,?)",(t,json.dumps(self.health)))
                self.last_health=t
    def reject(self,reason):
        self.health["rejected"]+=1;self.health["last_rejection"]=reason
    def feed(self,topic,payload,retained,t):
        if retained:return
        if not topic.startswith(BASE):return
        key=topic[len(BASE):]
        if len(payload)>4096:self.reject("oversize");return
        with self.db:
            if key=="status":
                if payload==b"offline":self.close("adapter_offline",t)
                return
            if key=="adapter/status":
                try:
                    d=json.loads(payload);u=d.get("uptime_s");fw=d.get("firmware")
                    if type(u) is not int or u<0:raise ValueError()
                    if self.last_uptime is not None and u<self.last_uptime:self.close("adapter_reboot",t)
                    self.last_uptime=u
                    self.firmware=fw if isinstance(fw,str) and re.fullmatch(r"[0-9.]{1,20}",fw) else None
                except (ValueError,TypeError,AttributeError):self.reject("bad adapter status")
                return
            if not key.startswith("telemetry/"):return
            name=key.split("/",1)[1]
            if name not in UNITS:self.reject("unknown telemetry name");return
            try:
                value=float(payload)
                if not math.isfinite(value) or abs(value)>1e12 or (name=="rpm" and not 0<=value<=10000):raise ValueError()
            except (ValueError,OverflowError):self.reject("invalid numeric telemetry");return
            # A trip is an observed engine-running interval, not necessarily driving.
            if name=="rpm":
                if value>0:
                    if self.tid is None:
                        self.tid=self.db.execute("INSERT INTO trips(started) VALUES(?)",(t,)).lastrowid
                    self.last_positive=t;self.zero_since=None
                elif self.tid is not None and self.zero_since is None:self.zero_since=t
                self.last_rpm=t
            self.db.execute("INSERT INTO samples(ts,name,value,trip_id,firmware) VALUES(?,?,?,?,?)",(t,name,value,self.tid,self.firmware))
            if self.tid is not None:self.last_data=t
            self.health["accepted"]+=1;self.health["last_sample"]=stamp(t)
def collect(path,days):
    import paho.mqtt.client as mqtt
    with open_db(path) as db:
        rec=Recorder(db,days);c=config();cl=mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
        user=setting(c,"MQTT_USER")
        if user:cl.username_pw_set(user,setting(c,"MQTT_PASSWORD"))
        def connected(client,userdata,flags,reason,properties):
            rec.health["connected"]=not reason.is_failure;rec.health["subscribed"]=False
            print("Trip recorder MQTT:",reason,flush=True)
            if not reason.is_failure:client.subscribe([(BASE+"telemetry/#",0),(BASE+"adapter/status",0),(BASE+"status",0)])
        def subscribed(client,userdata,mid,reasons,properties):
            rec.health["subscribed"]=bool(reasons) and all(not x.is_failure for x in reasons)
            print("Trip recorder subscribed:",rec.health["subscribed"],flush=True)
        def disconnected(client,userdata,flags,reason,properties):
            rec.health["connected"]=False;rec.health["subscribed"]=False
            with db:rec.close("broker_disconnect",time.time())
        def message(client,userdata,m):
            t=time.time();rec.tick(t);rec.feed(m.topic,m.payload,m.retain,t)
        cl.on_connect=connected;cl.on_subscribe=subscribed;cl.on_disconnect=disconnected;cl.on_message=message
        cl.connect(setting(c,"MQTT_HOST","192.168.0.10"),int(setting(c,"MQTT_PORT",1883)),15)
        try:
            while True:
                rc=cl.loop(timeout=1)
                rec.tick(time.time())
                if rc!=mqtt.MQTT_ERR_SUCCESS:raise RuntimeError("MQTT loop failed; systemd will restart")
        except KeyboardInterrupt:pass
        finally:
            cl.disconnect()
            with db:rec.close("collector_stop",time.time())
def trip(db,tid):
    r=db.execute("SELECT id,started,ended,reason,summary FROM trips WHERE id=?",(tid,)).fetchone()
    if not r:raise ValueError("Trip not found")
    i,start,end,reason,summary=r
    values=json.loads(summary) if summary is not None else stats(db,"trip_id=?",(i,))
    return {"id":i,"started_utc":stamp(start),"ended_utc":stamp(end) if end is not None else None,"observed_duration_s":max(0,end-start) if end is not None else None,"end_reason":reason,"parameters":values,"note":"Observed engine-running interval; idle, gaps and ignition-on data may occur. Means are per received sample, not time-weighted. ECU voltage is not battery terminal voltage. Experimental values are as published, not verified or recalibrated."}
def report(db,command,hours=24,ids=(),name=None):
    if command=="trips":
        return {"trips":[dict(id=i,started_utc=stamp(s),ended_utc=stamp(e) if e is not None else None,reason=r) for i,s,e,r in db.execute("SELECT id,started,ended,reason FROM trips ORDER BY id DESC LIMIT 100")]}
    if command=="last_trip":
        r=db.execute("SELECT id FROM trips WHERE ended IS NOT NULL ORDER BY id DESC LIMIT 1").fetchone()
        return trip(db,r[0]) if r else {"trip":None,"note":"No completed observed trip"}
    if command=="trip":return trip(db,ids[0])
    if command=="compare_trips":
        a,b=[trip(db,i) for i in ids];out={}
        for n in sorted(set(a["parameters"])|set(b["parameters"])):
            x,y=a["parameters"].get(n),b["parameters"].get(n)
            comparable=bool(x and y and x["unit"]==y["unit"] and not x["experimental"])
            out[n]={"first_trip":x,"second_trip":y,"sample_mean_delta":y["sample_mean"]-x["sample_mean"] if comparable else None}
        return {"first_trip":a["id"],"second_trip":b["id"],"parameters":out,"note":"Compare operating conditions and sampling coverage; no automatic fault conclusion. Experimental calibration may differ."}
    cutoff=time.time()-hours*3600
    if command=="health":
        r=db.execute("SELECT updated,state FROM health WHERE id=1").fetchone()
        return {"updated_utc":stamp(r[0]),"age_s":time.time()-r[0],**json.loads(r[1])} if r else {"health":None}
    where="ts>=?";args=(cutoff,)
    if command=="battery_history":name="ecu_voltage"
    if name:
        if name not in UNITS:raise ValueError("Unknown parameter")
        where+=" AND name=?";args+=(name,)
    return {"hours":hours,"parameters":stats(db,where,args),"note":"Received samples only; no interpolation. Missing data is not zero."}
def main():
    p=argparse.ArgumentParser();p.add_argument("command",choices=["collect","trips","last_trip","trip","compare_trips","battery_history","engine_history","vehicle_history","trip_export","health"]);p.add_argument("--db",default=DEFAULT);p.add_argument("--days",type=int,default=90);p.add_argument("--hours",type=int,default=24);p.add_argument("--trip",type=int,nargs="+");p.add_argument("--name");p.add_argument("--output");a=p.parse_args()
    if a.command=="collect":return collect(a.db,max(1,min(365,a.days)))
    ids=a.trip or []
    if a.command in ("trip","trip_export","compare_trips") and len(ids)!=(2 if a.command=="compare_trips" else 1):p.error("Provide required trip ID(s) via --trip")
    with sqlite3.connect(Path(a.db).expanduser().resolve().as_uri()+"?mode=ro",uri=True) as db:
        if a.command=="trip_export":
            if not a.output:p.error("--output required")
            trip(db,ids[0])
            with open(a.output,"x",encoding="utf-8",newline="") as stream:
                w=csv.writer(stream);w.writerow(["observed_utc","name","value","unit","firmware"])
                for t,n,v,fw in db.execute("SELECT ts,name,value,firmware FROM samples WHERE trip_id=? ORDER BY ts,id",(ids[0],)):w.writerow([stamp(t),n,v,UNITS.get(n),fw])
            return
        print(json.dumps(report(db,a.command,max(1,min(8760,a.hours)),ids,a.name),ensure_ascii=False,indent=2,allow_nan=False))
if __name__=="__main__":main()
