#!/usr/bin/env python3
"""Read-only MQTT subscriber and local SQLite history. No vehicle commands."""
import argparse, datetime as dt, json, math, os, sqlite3, re, time
from dpf_journal import init as init_journal, refresh as refresh_journal
from pathlib import Path
from vehicle import config, setting
from dpf_value import normalize_measured, normalize_rows
TOPIC="vehicle/t6/diagnostics/profile"
EGT_TOPIC="vehicle/t6/diagnostics/dpf_standard_raw"
EGT_NAMES=tuple("egt_b1s"+str(i) for i in range(1,5))
PRESSURE_NAMES={"73":"exhaust_pressure_b1","7A":"dpf_delta_b1","7B":"dpf_delta_b2"}
DIDS={"dpf_soot_calc":"208B","dpf_soot_measured":"208C","dpf_distance":"208D","dpf_time":"2089","dpf_fuel":"20D8","dpf_ash":"406C","dpf_regen_duration":"207D","ecu_odometer":"295A"}
def now(): return dt.datetime.now(dt.timezone.utc).isoformat()
def open_db(path):
    p=Path(path).expanduser()
    p.parent.mkdir(parents=True,exist_ok=True,mode=0o700)
    fd=os.open(p,os.O_CREAT|os.O_RDWR,0o600);os.close(fd)
    db=sqlite3.connect(p)
    db.execute("CREATE TABLE IF NOT EXISTS samples(id INTEGER PRIMARY KEY, observed TEXT NOT NULL, name TEXT NOT NULL, raw TEXT NOT NULL, value REAL, unit TEXT, valid INTEGER NOT NULL, scale REAL, offset REAL, uptime INTEGER)")
    db.execute("CREATE INDEX IF NOT EXISTS samples_name_time ON samples(name,observed)")
    init_journal(db)
    db.commit()
    return db
def parse(payload):
    d=json.loads(payload)
    if not isinstance(d,dict) or d.get("firmware") not in ("2.3.3","2.3.4","2.3.5","2.3.6","2.3.7","2.3.8","2.3.9","2.3.10","2.3.11","2.3.12","2.3.13","2.3.14","2.4","2.4.1","2.4.2","2.4.3","2.4.4","2.4.5","2.4.6","2.4.7") or d.get("ecu_part")!="04L906056KG" or d.get("ecu_software")!="6168" or d.get("experimental") is not True: return None
    name=d.get("name")
    if name not in DIDS or d.get("did")!=DIDS[name]: return None
    raw=d.get("response_hex","")
    if not isinstance(raw,str) or not re.fullmatch(r"(?:[0-9A-Fa-f]{2}){0,256}",raw): return None
    val=d.get("candidate_value")
    valid=d.get("valid") is True
    if valid and (type(val) not in (int,float) or not math.isfinite(val) or not raw.upper().startswith("62"+DIDS[name])): return None
    scale,offset=d.get("scale"),d.get("offset")
    if any(type(x) not in (float,int) or not math.isfinite(x) for x in (scale,offset)): return None
    if name=="dpf_soot_measured" and valid:
        val=normalize_measured(raw,scale,offset)
        valid=val is not None
    return (now(),name,raw,val if valid else None,str(d.get("unit",""))[:20],int(valid),scale,offset,int(d.get("uptime_ms",0)))
def parse_egt(payload):
    d=json.loads(payload)
    if not isinstance(d,dict) or d.get("firmware") not in ("2.3.9","2.3.10","2.3.11","2.3.12","2.3.13","2.3.14","2.4","2.4.1","2.4.2","2.4.3","2.4.4","2.4.5","2.4.6","2.4.7") or d.get("pid")!="78" or d.get("ecu_part")!="04L906056KG" or d.get("ecu_software")!="6168":return []
    raw=d.get("raw_hex","")
    if not isinstance(raw,str) or not re.fullmatch(r"(?:[0-9A-Fa-f]{2}){0,256}",raw):return []
    p=bytes.fromhex(raw)
    good=d.get("positive_expected_length") is True and len(p)==11 and p[:2]==bytes((0x41,0x78))
    rows=[];stamp=now()
    for i,name in enumerate(EGT_NAMES):
        val=int.from_bytes(p[3+2*i:5+2*i],"big") if good else 65535
        valid=bool(good and p[2]&(1<<i) and val!=65535)
        rows.append((stamp,name,raw,val/10-40 if valid else None,"°C",int(valid),.1,-40,int(d.get("uptime_ms",0))))
    return rows
def parse_pressure(payload):
    d=json.loads(payload)
    if not isinstance(d,dict) or d.get("firmware") not in ("2.3.11","2.3.12","2.3.13","2.3.14","2.4","2.4.1","2.4.2","2.4.3","2.4.4","2.4.5","2.4.6","2.4.7") or d.get("ecu_part")!="04L906056KG" or d.get("ecu_software")!="6168" or d.get("pid") not in PRESSURE_NAMES:return []
    pid=d["pid"];raw=d.get("raw_hex","")
    if not isinstance(raw,str) or not re.fullmatch(r"(?:[0-9A-Fa-f]{2}){0,256}",raw):return []
    p=bytes.fromhex(raw)
    good=d.get("positive_expected_length") is True and len(p)==(7 if pid=="73" else 9) and p[:2]==bytes((0x41,int(pid,16))) and bool(p[2]&1)
    u=int.from_bytes(p[3:5],"big") if good else 65535
    good=good and u!=65535
    value=(u-65536 if pid!="73" and u>=32768 else u)/10 if good else None
    return [(now(),PRESSURE_NAMES[pid],raw,value,"hPa",int(good),.1,0,int(d.get("uptime_ms",0)))]
def collect(db,c,days):
    import paho.mqtt.client as mqtt
    cl=mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    user=setting(c,"MQTT_USER")
    if user: cl.username_pw_set(user,setting(c,"MQTT_PASSWORD"))
    state={"connected":False,"accepted_messages":0,"rejected_messages":0,"stored_rows":0,"last_message":None,"last_stored":None,"last_rejection":None,"subscription_ready":False}
    last_health=0.0;last_scan=0.0
    def health(force=False):
        nonlocal last_health
        t=time.monotonic()
        if force or t-last_health>=30:
            with db:db.execute("INSERT OR REPLACE INTO collector_health VALUES(1,?,?)",(now(),json.dumps(state)))
            last_health=t
    def connected(client,userdata,flags,reason,properties):
        state["connected"]=not reason.is_failure;state["subscription_ready"]=False
        print("MQTT connection:",str(reason),flush=True)
        if not reason.is_failure: client.subscribe([(TOPIC,0),(EGT_TOPIC,0)])
        health(True)
    def subscribed(client,userdata,mid,reasons,properties):
        state["subscription_ready"]=bool(reasons) and all(not x.is_failure for x in reasons)
        print("MQTT subscription accepted:",state["subscription_ready"],flush=True);health(True)
    def disconnected(client,userdata,flags,reason,properties):
        state["connected"]=False;state["subscription_ready"]=False;health(True)
    def reject(reason):
        state["rejected_messages"]+=1;state["last_rejection"]=reason
        n=state["rejected_messages"]
        if n<=5 or n%100==0:print("Rejected MQTT message:",reason,"count",n,flush=True)
        health()
    def message(client,userdata,m):
        nonlocal last_scan
        state["last_message"]=now()
        if m.retain or m.topic not in (TOPIC,EGT_TOPIC) or len(m.payload)>4096:
            reject("retained, unexpected topic or oversized");return
        try:
            if m.topic==EGT_TOPIC: rows=parse_egt(m.payload) or parse_pressure(m.payload)
            else:
                row=parse(m.payload);rows=[row] if row else []
        except (ValueError,TypeError,OverflowError):
            reject("invalid payload");return
        if not rows:
            try:
                d=json.loads(m.payload);fw=str(d.get("firmware","missing"))[:20] if isinstance(d,dict) else "missing"
                if not re.fullmatch(r"[0-9.]+",fw):fw="unknown"
            except (ValueError,TypeError):fw="unknown"
            reject("unsupported firmware/schema/identity: "+fw);return
        if rows:
            with db:
                db.executemany("INSERT INTO samples(observed,name,raw,value,unit,valid,scale,offset,uptime) VALUES(?,?,?,?,?,?,?,?,?)",rows)
                cutoff=(dt.datetime.now(dt.timezone.utc)-dt.timedelta(days=days)).isoformat()
                db.execute("DELETE FROM samples WHERE observed<?",(cutoff,))
                if time.monotonic()-last_scan>=60:
                    refresh_journal(db,24);last_scan=time.monotonic()
            state["accepted_messages"]+=1;state["stored_rows"]+=len(rows);state["last_stored"]=now();health(state["accepted_messages"]==1)
    cl.on_connect=connected;cl.on_message=message;cl.on_subscribe=subscribed;cl.on_disconnect=disconnected
    health(True)
    with db:refresh_journal(db,2160)
    cl.connect(setting(c,"MQTT_HOST","192.168.0.10"),int(setting(c,"MQTT_PORT",1883)),15)
    try: cl.loop_forever()
    except KeyboardInterrupt: pass
    finally: cl.disconnect()
def summary(db,hours):
    cutoff=(dt.datetime.now(dt.timezone.utc)-dt.timedelta(hours=hours)).isoformat()
    result={}
    for name in tuple(DIDS)+EGT_NAMES+tuple(PRESSURE_NAMES.values()):
        rows=db.execute("SELECT observed,raw,value,unit,valid,scale,offset FROM samples WHERE name=? AND observed>=? ORDER BY observed,id",(name,cutoff)).fetchall()
        rows=normalize_rows(name,rows)
        good=[r for r in rows if r[4]]
        variants={(r[5],r[6],r[3]) for r in good}
        result[name]={"samples":len(rows),"valid_samples":len(good),"latest":dict(zip(("observed","raw","candidate_value","unit","valid","scale","offset"),rows[-1])) if rows else None,"min":min(r[2] for r in good) if good and len(variants)==1 else None,"max":max(r[2] for r in good) if good and len(variants)==1 else None,"mixed_calibration":len(variants)>1}
    return {"hours":hours,"parameters":result,"regeneration_status":None,"note":"Experimental values; received samples only. No verified regeneration detection. Gaps and different calibration prevent reliable comparisons."}
def main():
    p=argparse.ArgumentParser();p.add_argument("command",choices=["collect","summary"]);p.add_argument("--db",default="~/.local/share/t6-dpf/history.sqlite3");p.add_argument("--hours",type=int,default=24);p.add_argument("--days",type=int,default=90);a=p.parse_args()
    with open_db(a.db) as db:
        if a.command=="collect":collect(db,config(),max(1,min(365,a.days)))
        else:print(json.dumps(summary(db,max(1,min(8760,a.hours))),indent=2))
if __name__=="__main__":main()
