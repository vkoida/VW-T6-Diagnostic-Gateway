#!/usr/bin/env python3
"""Offline DPF analysis. No MQTT, HA or CAN writes."""
import argparse, datetime as dt, json, math, sqlite3
from pathlib import Path
from statistics import median
from dpf_value import normalize_rows

NAMES=("dpf_soot_calc","dpf_soot_measured","dpf_distance","dpf_time","dpf_fuel","dpf_ash","dpf_regen_duration","ecu_odometer","egt_b1s1","egt_b1s2","egt_b1s3","egt_b1s4","exhaust_pressure_b1","dpf_delta_b1","dpf_delta_b2")
def analyze(db,hours,now=None):
    now=now or dt.datetime.now(dt.timezone.utc)
    cutoff=(now-dt.timedelta(hours=hours)).isoformat()
    result={}
    for name in NAMES:
        rows=db.execute("SELECT observed,raw,value,unit,valid,scale,offset FROM samples WHERE name=? AND observed>=? ORDER BY observed,id",(name,cutoff)).fetchall()
        rows=normalize_rows(name,rows)
        good=[r for r in rows if r[4] and r[2] is not None and math.isfinite(r[2])]
        variants={(r[3],r[5],r[6]) for r in good}
        comparable=bool(good) and len(variants)==1
        latest=rows[-1] if rows else None
        age=(now-dt.datetime.fromisoformat(latest[0])).total_seconds() if latest else None
        gaps=[(dt.datetime.fromisoformat(b[0])-dt.datetime.fromisoformat(a[0])).total_seconds() for a,b in zip(rows,rows[1:])]
        result[name]={"samples":len(rows),"valid_samples":len(good),"latest_received":latest[0] if latest else None,
            "latest_age_s":age,"recent_valid_event":bool(latest and latest[4] and age is not None and 0<=age<=180),
            "latest_candidate":latest[2] if latest and latest[4] else None,"unit":latest[3] if latest else None,
            "mixed_calibration":len(variants)>1,"min":min(r[2] for r in good) if comparable else None,
            "max":max(r[2] for r in good) if comparable else None,"median_observed":median(r[2] for r in good) if comparable else None,
            "net_change":good[-1][2]-good[0][2] if comparable and len(good)>1 else None,
            "largest_receive_gap_s":max(gaps) if gaps else None}
    return {"window_hours":hours,"generated_utc":now.isoformat(),"parameters":result,"regeneration_detected":None,
        "note":"UDS values experimental; EGT standard decoding, sensor locations unverified. Receipt timestamps, not ECU timestamps. Recent event does not establish ECU online. Median is sample-based, not time-weighted. Gaps may indicate parked vehicle, disabled profile or lost messages. No verified regeneration detection."}

def worksheet(path):
    d=json.loads(Path(path).read_text())
    if not isinstance(d,dict) or d.get("schema")!="t6_dpf_service_worksheet_v1":raise ValueError("Invalid worksheet schema")
    m=d.get("measurements_user_supplied")
    if not isinstance(m,dict):raise ValueError("Missing measurements")
    def num(k):
        v=m.get(k)
        if v is None:return None
        if type(v) not in (int,float) or not math.isfinite(v):raise ValueError("Invalid "+k)
        return v
    a,b=num("bench_before_mbar"),num("bench_after_mbar")
    residual,target=num("residual_ash_g"),num("proposed_ash_g")
    if any(v is not None and v<0 for v in (residual,target)):raise ValueError("Negative ash")
    return {"service_date":d.get("service_date"),"service_type":d.get("service_type"),
        "bench_before_mbar":a,"bench_after_mbar":b,"pressure_change_mbar":b-a if a is not None and b is not None else None,
        "pressure_reduction_pct":100*(a-b)/a if a is not None and a>0 and b is not None and b>=0 else None,
        "conditions_documented":bool(str(m.get("bench_conditions") or "").strip()),"evidence_documented":bool(str(m.get("evidence") or "").strip()),
        "residual_ash_user_g":residual,"proposed_ash_user_g":target,"adaptation_reported":d.get("adaptation_performed"),
        "note":"User-entered measurements; pressure comparison requires identical flow and conditions. Pressure alone cannot establish residual ash. No adaptation verified."}
def main():
    p=argparse.ArgumentParser();sub=p.add_subparsers(dest="cmd",required=True)
    t=sub.add_parser("trend");t.add_argument("--db",required=True);t.add_argument("--hours",type=int,default=24)
    w=sub.add_parser("worksheet");w.add_argument("file")
    a=p.parse_args()
    if a.cmd=="worksheet":r=worksheet(a.file)
    else:
        uri=Path(a.db).expanduser().resolve().as_uri()+"?mode=ro"
        with sqlite3.connect(uri,uri=True) as db:r=analyze(db,max(1,min(8760,a.hours)))
    print(json.dumps(r,ensure_ascii=False,indent=2,allow_nan=False))
if __name__=="__main__":main()
