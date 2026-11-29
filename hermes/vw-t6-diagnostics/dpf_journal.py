"""Persistent local evidence journal. No vehicle commands."""
import argparse, datetime as dt, json, math, sqlite3
from pathlib import Path
from dpf_value import normalize_rows
from dpf_analysis import NAMES
from regen_analysis import detect

def init(db):
    db.execute("CREATE TABLE IF NOT EXISTS regen_events (event_key TEXT PRIMARY KEY, ended TEXT NOT NULL, evidence TEXT NOT NULL)")
    db.execute("CREATE TABLE IF NOT EXISTS collector_health (id INTEGER PRIMARY KEY CHECK(id=1), updated TEXT NOT NULL, state TEXT NOT NULL)")

def refresh(db,hours=24,now=None):
    now=now or dt.datetime.now(dt.timezone.utc)
    result=detect(db,hours,now)
    init(db)
    for event in result["possible_events"]:
        start,end=event["observed_between_utc"]
        key=end
        old=db.execute("SELECT evidence FROM regen_events WHERE event_key=?",(key,)).fetchone()
        if old and json.loads(old[0]).get("thermal_evidence") and not event.get("thermal_evidence"):continue
        db.execute("INSERT OR REPLACE INTO regen_events VALUES(?,?,?)",(key,end,json.dumps(event,allow_nan=False)))
    return result

def exists(db,name):
    return db.execute("SELECT 1 FROM sqlite_master WHERE type='table' AND name=?",(name,)).fetchone() is not None

def latest(db,now=None):
    now=now or dt.datetime.now(dt.timezone.utc)
    result={}
    for name in NAMES:
        rows=db.execute("SELECT observed,raw,value,unit,valid,scale,offset FROM samples WHERE name=? ORDER BY observed DESC,id DESC LIMIT 1",(name,)).fetchall()
        # Last valid sample, even when the most recent attempt failed.
        good=db.execute("SELECT observed,raw,value,unit,valid,scale,offset FROM samples WHERE name=? AND valid=1 ORDER BY observed DESC,id DESC LIMIT 100",(name,)).fetchall()
        good=[r for r in normalize_rows(name,good) if r[4] and r[2] is not None and math.isfinite(r[2])]
        row=good[0] if good else None
        age=(now-dt.datetime.fromisoformat(row[0])).total_seconds() if row else None
        result[name]={"last_attempt":rows[0][0] if rows else None,"last_attempt_valid":bool(normalize_rows(name,rows)[0][4]) if rows else None,"observed_utc":row[0] if row else None,"value":row[2] if row else None,"unit":row[3] if row else None,"raw":row[1] if row else None,"age_s":age,"stale":age is None or not 0<=age<=180}
    health=None
    if exists(db,"collector_health"):
        row=db.execute("SELECT updated,state FROM collector_health WHERE id=1").fetchone()
        if row:health={"updated":row[0],"age_s":(now-dt.datetime.fromisoformat(row[0])).total_seconds(),**json.loads(row[1])}
    return {"source":"local SQLite MQTT history","parameters":result,"collector":health,"note":"Last valid observations are asynchronous, not a simultaneous snapshot. Stale data is historical, not live."}

def journal(db,hours=168,now=None):
    now=now or dt.datetime.now(dt.timezone.utc)
    cutoff=(now-dt.timedelta(hours=hours)).isoformat()
    stored=[json.loads(r[0]) for r in db.execute("SELECT evidence FROM regen_events WHERE ended>=? ORDER BY ended",(cutoff,))] if exists(db,"regen_events") else []
    # Detect older evidence on read too, including databases not yet backfilled.
    computed=detect(db,hours,now)["possible_events"]
    events={e["observed_between_utc"][1]:e for e in stored}
    for e in computed:
        key=e["observed_between_utc"][1]
        if key not in events or e.get("thermal_evidence"):events[key]=e
    ordered=[events[k] for k in sorted(events)]
    for i,e in enumerate(ordered):
        e["hours_since_previous_observed_event"]=(dt.datetime.fromisoformat(e["observed_between_utc"][1])-dt.datetime.fromisoformat(ordered[i-1]["observed_between_utc"][1])).total_seconds()/3600 if i else None
    return {"source":"local SQLite","hours":hours,"events":ordered,"latest":ordered[-1] if ordered else None,"verified_regeneration_status":None,"note":"Possible completions only; missing evidence is not absence. Intervals are between observations, not exact regeneration times."}

def read_report(path,command="latest",hours=168):
    uri=Path(path).expanduser().resolve().as_uri()+"?mode=ro"
    with sqlite3.connect(uri,uri=True) as db:
        return latest(db) if command=="latest" else journal(db,hours)

def main():
    p=argparse.ArgumentParser();p.add_argument("command",choices=["latest","journal"]);p.add_argument("--db",default="/opt/data/t6-analytics/history.sqlite3");p.add_argument("--hours",type=int,default=168);a=p.parse_args()
    print(json.dumps(read_report(a.db,a.command,max(1,min(2160,a.hours))),indent=2,ensure_ascii=False,allow_nan=False))
if __name__=="__main__":main()
