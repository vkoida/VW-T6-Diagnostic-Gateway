"""Read-only archive health projection. No MQTT, HTTP, or vehicle calls."""
import argparse,datetime,json,time
from pathlib import Path
from scan_archive import load,DEFAULT
from scan_analysis import summarize
def utc(t):return datetime.datetime.fromtimestamp(t,datetime.timezone.utc).isoformat()
def build(folder,now=None):
    now=time.time() if now is None else now
    catalog=json.loads(Path(__file__).with_name("vehicle_catalog.json").read_text())
    rows={m["address"]:{**m,"status":"not_checked","fault_evidence_count":None,"dtcs":None,"last_archive_time":None,"report_id":None,"age_seconds":None,"history":[]} for m in catalog["modules"]}
    reports=[];invalid=0
    for p in Path(folder).glob("*.json"):
        try:
            t=p.stat().st_mtime;d,_=load(p)
            if d.get("status")!="finished" or d.get("targets_completed")!=d.get("targets_total") or d.get("scope") not in ("candidate_module_scan","individual_module_scan"):continue
            if len(d["modules"])!=d["targets_total"]:raise ValueError("incomplete")
            reports.append((t,p.name,d,summarize(d)))
        except (OSError,ValueError,TypeError,KeyError,AttributeError):invalid+=1
    reports.sort(key=lambda x:(x[0],x[1]))
    previous={};changes=[];last_full=None
    for t,_,d,s in reports:
        if d["scope"]=="candidate_module_scan":last_full={"report_id":d["report_id"],"archived_at":utc(t),"responded":d["responded"],"targets":d["targets_total"]}
        raw={m["address"]:m for m in d["modules"]}
        for m in s["modules"]:
            address=m["address"]
            if address not in rows:continue
            r=rows[address]; rr=raw[address];read=rr["reads"].get("19022F",{})
            match=all(m[k]==r[k] for k in ("part","software","asam"))
            valid=match and m["dtc_status"]=="positive" and read.get("requested_status_mask")==47 and isinstance(read.get("status_availability_mask"),int)
            codes=[x for x in m["dtcs"] if x["fault_evidence"]] if valid else None
            if valid:
                sig=(m["part"],m["software"],m["asam"],read["status_availability_mask"])
                code_set={x["dtc_hex"] for x in codes}
                if address in previous and previous[address][0]==sig:
                    old=previous[address][1]
                    for kind,delta in (("newly_reported",code_set-old),("no_longer_reported",old-code_set)):
                        for code in sorted(delta):changes.append({"address":address,"dtc":code,"kind":kind,"report_id":d["report_id"],"archived_at":utc(t)})
                previous[address]=(sig,code_set)
            else:previous.pop(address,None)
            status=("confirmed" if any(x["flags"]["confirmed"] for x in codes) else "pending" if any(x["flags"]["pending"] for x in codes) else "fault_evidence" if codes else "no_matching_dtc") if valid else ("identity_or_dtc_unverified" if rr.get("responded") else "no_response")
            r.update(status=status,fault_evidence_count=len(codes) if valid else None,dtcs=codes,last_archive_time=utc(t),age_seconds=max(0,int(now-t)),report_id=d["report_id"],scope=d["scope"],responded_at_scan=bool(rr.get("responded")),stale=now-t>86400)
            r["history"].append({"report_id":d["report_id"],"archived_at":utc(t),"status":status,"fault_evidence_count":r["fault_evidence_count"]})
    for r in rows.values():r["history"]=r["history"][-20:]
    vals=list(rows.values())
    return {"schema":"t6_vehicle_health_v1","integration_version":"2.4.4","time_basis":"archive file mtime, not ECU fault or scan time","live_vehicle_availability_verified":False,"installation_list_verified":False,"known_modules":len(vals),"reports":len(reports),"invalid_reports":invalid,"last_full":last_full,"modules":vals,"with_evidence":sum((r["fault_evidence_count"] or 0)>0 for r in vals),"no_matching_dtc":sum(r["status"]=="no_matching_dtc" for r in vals),"unknown":sum(r["fault_evidence_count"] is None for r in vals),"stale_or_unchecked":sum(r.get("stale",True) for r in vals),"changes":changes[-100:]}
def main():
    p=argparse.ArgumentParser();p.add_argument("--folder",type=Path,default=DEFAULT);a=p.parse_args()
    print(json.dumps(build(a.folder),indent=2))
if __name__=="__main__":main()
