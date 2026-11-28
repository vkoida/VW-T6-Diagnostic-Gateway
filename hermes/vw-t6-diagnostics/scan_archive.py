"""Local owner-managed scan archive; no network or CAN."""
import argparse, datetime, hashlib, json, os, re
from pathlib import Path
from scan_analysis import summarize
DEFAULT=Path(os.environ.get("HERMES_HOME","/opt/data"))/"t6-analytics"/"scans"
def load(path):
    with Path(path).open("rb") as stream: raw=stream.read(2*1024*1024+1)
    if len(raw)>2*1024*1024:raise ValueError("Report too large")
    d=json.loads(raw)
    if d.get("schema")!="t6_vehicle_scan_v1" or not re.fullmatch(r"[a-fA-F0-9]{1,8}-[a-fA-F0-9]{1,8}",d.get("report_id","")):raise ValueError("Invalid scan report")
    if d.get("identity_matches") is not True or d.get("ecu_part_hex")!="30344C3930363035364B47" or d.get("ecu_software_hex")!="36313638":raise ValueError("Unverified or incompatible engine identity")
    return d,raw
def archive(path,folder):
    d,raw=load(path); folder=Path(folder);folder.mkdir(parents=True,exist_ok=True)
    name=folder/(d["report_id"]+".json")
    fd=os.open(name,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,"wb") as stream:stream.write(raw)
    return {"file":str(name),"sha256":hashlib.sha256(raw).hexdigest(),"status":d["status"]}
def compare(a,b):
    x,y=load(a)[0],load(b)[0]
    sa,sb=summarize(x),summarize(y)
    def index(s):return {m["address"]:m for m in s["modules"]}
    aa,bb=index(sa),index(sb);rows=[]
    for address in sorted(set(aa)|set(bb)):
        p,q=aa.get(address),bb.get(address)
        comparable=bool(p and q and p["part"] and p["part"]==q["part"] and p["software"]==q["software"] and p["asam"] and p["asam"]==q["asam"] and p["dtc_status"]==q["dtc_status"]=="positive" and x.get("scan_status_mask",255)==y.get("scan_status_mask",255))
        before={r["dtc_hex"] for r in p["dtcs"] if r["fault_evidence"]} if comparable else set()
        after={r["dtc_hex"] for r in q["dtcs"] if r["fault_evidence"]} if comparable else set()
        rows.append({"address":address,"before":p,"after":q,"comparable":comparable,"new_evidence":sorted(after-before) if comparable else None,"no_longer_reported":sorted(before-after) if comparable else None})
    return {"reports":[x["report_id"],y["report_id"]],"same_vehicle_independently_verified":False,"rows":rows}
def main():
    p=argparse.ArgumentParser();p.add_argument("--folder",type=Path,default=DEFAULT);s=p.add_subparsers(dest="cmd",required=True)
    a=s.add_parser("import");a.add_argument("file");s.add_parser("list");s.add_parser("catalog")
    c=s.add_parser("compare");c.add_argument("before");c.add_argument("after")
    v=p.parse_args()
    if v.cmd=="import":r=archive(v.file,v.folder)
    elif v.cmd=="list":r=[str(f) for f in sorted(v.folder.glob("*.json"))]
    elif v.cmd=="catalog":r=json.loads(Path(__file__).with_name("vehicle_catalog.json").read_text())
    else:r=compare(v.before,v.after)
    print(json.dumps(r,indent=2))
if __name__=="__main__":main()
