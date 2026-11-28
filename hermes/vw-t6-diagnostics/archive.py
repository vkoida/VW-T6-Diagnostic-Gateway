#!/usr/bin/env python3
"""Read-only local report archive. Import exported JSON, list and compare."""
import argparse, datetime, json, os, re
from pathlib import Path
def utc(): return datetime.datetime.now(datetime.timezone.utc).isoformat()
def load(path):
    d=json.loads(Path(path).read_text())
    if not isinstance(d,dict) or not re.fullmatch(r"[a-fA-F0-9-]{1,80}",str(d.get("report_id",""))): raise ValueError("Invalid report ID")
    if d.get("scope") not in ("engine_obd_only","engine_dpf_read_only","engine_session_test","engine_adaptation_research"): raise ValueError("Unexpected report scope")
    return d
def archive(source,folder):
    d=load(source);folder=Path(folder);folder.mkdir(parents=True,exist_ok=True,mode=0o700)
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
    path=folder/(stamp+"-"+d["report_id"]+".json")
    fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,"w") as out: json.dump({"archived_at_utc":utc(),"report":d},out,indent=2,ensure_ascii=False)
    return str(path)
def compare(a,b):
    def sections(p):
        d=json.loads(Path(p).read_text());d=d.get("report",d)
        r=d.get("parameters",d.get("after",d.get("before",{})))
        return {k:{"status":v.get("status"),"codes":v.get("codes"),"value":v.get("value",v.get("candidate_value")),"raw_hex":v.get("raw_hex"),"unit":v.get("unit")} for k,v in r.items() if isinstance(v,dict)}
    x,y=sections(a),sections(b)
    return {k:{"first":x.get(k),"second":y.get(k)} for k in sorted(x.keys()|y.keys()) if x.get(k)!=y.get(k)}
def main():
    p=argparse.ArgumentParser();sub=p.add_subparsers(dest="cmd",required=True)
    i=sub.add_parser("import");i.add_argument("source");i.add_argument("--folder",default="reports")
    c=sub.add_parser("compare");c.add_argument("first");c.add_argument("second")
    l=sub.add_parser("list");l.add_argument("--folder",default="reports")
    a=p.parse_args()
    if a.cmd=="import": result=archive(a.source,a.folder)
    elif a.cmd=="compare": result=compare(a.first,a.second)
    else: result=sorted(str(x) for x in Path(a.folder).glob("*.json"))
    print(json.dumps(result,ensure_ascii=False,indent=2))
if __name__=="__main__": main()
