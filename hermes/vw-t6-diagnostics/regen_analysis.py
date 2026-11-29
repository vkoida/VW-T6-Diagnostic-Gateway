#!/usr/bin/env python3
"""Offline hypothesis detection from received samples, not ECU regeneration status."""
import argparse, datetime as dt, json, sqlite3, math
from pathlib import Path
from bisect import bisect_left
def detect(db,hours,now=None):
    now=now or dt.datetime.now(dt.timezone.utc)
    cutoff=(now-dt.timedelta(hours=hours)).isoformat()
    def series(name,unit,scale,offset):
        rows=db.execute("SELECT observed,value,valid,unit,scale,offset,uptime FROM samples WHERE name=? AND observed>=? ORDER BY observed,id",(name,cutoff)).fetchall()
        return [(dt.datetime.fromisoformat(t).timestamp(),float(v) if ok and v is not None and math.isfinite(v) and u==unit and sc is not None and off is not None and math.isclose(sc,scale,rel_tol=1e-6) and math.isclose(off,offset,abs_tol=1e-6) else None,up) for t,v,ok,u,sc,off,up in rows]
    soot=series("dpf_soot_calc","g",.01,0)
    distance=series("dpf_distance","km",.1,0)
    egt=[series("egt_b1s"+str(i),"°C",.1,-40) for i in range(1,5)]
    def nearby(rows,t,window=90):
        return [r for r in rows if abs(r[0]-t)<=window and r[1] is not None]
    def contiguous(a,b,limit):
        return 0<b[0]-a[0]<=limit and a[2] is not None and b[2] is not None and 0<=b[2]-a[2]<=limit*1000+5000 and abs((b[2]-a[2])/1000-(b[0]-a[0]))<=15
    events=[]
    for a,b in zip(distance,distance[1:]):
        if not contiguous(a,b,120) or a[1] is None or b[1] is None or a[1]<20 or b[1]>5 or a[1]-b[1]<20:continue
        before=[r for r in nearby(soot,a[0]) if r[0]<=a[0]]
        after=[r for r in nearby(soot,b[0]) if r[0]>=b[0]]
        if not before or not after:continue
        x,y=before[-1],after[0]
        if not contiguous(x,y,300) or x[1]-y[1]<5:continue
        peaks=[];hot=False
        for rows in egt:
            # At least 3 hot samples over >=10s, gaps <=30s, no reboot.
            run=[];peak=None
            for r in rows:
                if r[0]<a[0]-900 or r[0]>b[0]+90:continue
                if r[1] is None or r[1]<500:
                    run=[];continue
                if run and not contiguous(run[-1],r,30):run=[]
                run.append(r);peak=r[1] if peak is None else max(peak,r[1])
                if len(run)>=3 and run[-1][0]-run[0][0]>=10 and b[0]-run[-1][0]<=180 and run[-1][0]<=b[0]+90 and run[-1][2] is not None and b[2] is not None and abs(b[2]-run[-1][2])<=270000:hot=True
            peaks.append(peak)
        events.append({"classification":"possible_regeneration_completion" if hot else "possible_counter_reset_with_soot_drop","thermal_evidence":hot,"observed_between_utc":[dt.datetime.fromtimestamp(r[0],dt.timezone.utc).isoformat() for r in (a,b)],"distance_candidate_before":a[1],"distance_candidate_after":b[1],"soot_candidate_before":x[1],"soot_candidate_after":y[1],"nearby_egt_peaks_c":peaks})
    return {"window_hours":hours,"possible_events":events,"verified_regeneration_status":None,"sample_counts":{"soot":len(soot),"distance":len(distance),"egt":[len(r) for r in egt]},"note":"Experimental screening only: distance reset and soot drop; sustained hot EGT increases evidence. No heat evidence means a lower-confidence candidate, not confirmation. Thresholds are research choices, not VW specifications. No confirmed event, exact start/end or proof of absence. Gaps, reboot, invalid data and changed calibration can hide events. Sensor locations unverified."}
def main():
    p=argparse.ArgumentParser();p.add_argument("--db",required=True);p.add_argument("--hours",type=int,default=168);a=p.parse_args()
    with sqlite3.connect(Path(a.db).expanduser().resolve().as_uri()+"?mode=ro",uri=True) as db:r=detect(db,max(1,min(8760,a.hours)))
    print(json.dumps(r,indent=2,allow_nan=False))
if __name__=="__main__":main()
