"""Offline scan report summary. No network or vehicle access."""
import argparse,json
from pathlib import Path
BITS=("test_failed","failed_this_cycle","pending","confirmed","not_completed_since_clear","failed_since_clear","not_completed_this_cycle","warning_requested")
def summarize(d):
    if d.get("schema")!="t6_vehicle_scan_v1":raise ValueError("Not a vehicle scan report")
    modules=[]
    for m in d["modules"]:
        reads=m["reads"]; r=reads.get("19022F",reads.get("1902FF",{})); mask=r.get("status_availability_mask",0)
        dtcs=[]
        for x in r.get("dtcs",[]):
            st=x["status_byte"];flags={k:bool(st&(1<<i)) if mask&(1<<i) else None for i,k in enumerate(BITS)}
            dtcs.append({"dtc_hex":x["dtc_hex"],"flags":flags,"fault_evidence":bool(st&mask&0x2f)})
        modules.append({"address":m["address"],"label":m["candidate_label"],"part":reads.get("F187",{}).get("ascii"),"software":reads.get("F189",{}).get("ascii"),"asam":reads.get("F19E",{}).get("ascii"),"dtc_status":r.get("status","not_read"),"dtcs":dtcs,"fault_evidence_count":sum(x["fault_evidence"] for x in dtcs) if r.get("status")=="positive" else None})
    return {"report_id":d["report_id"],"status":d["status"],"modules":modules,"installation_list_verified":False}
def main():
    p=argparse.ArgumentParser();p.add_argument("report");a=p.parse_args()
    with Path(a.report).open() as f:d=json.load(f)
    print(json.dumps(summarize(d),indent=2))
if __name__=="__main__":main()
