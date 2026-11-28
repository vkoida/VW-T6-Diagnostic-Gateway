"""Host-only cached report collector. Fixed HTTP GET, no CAN or POST."""
import argparse, base64, json, os, tempfile, time
from pathlib import Path
from urllib.request import Request, build_opener, HTTPRedirectHandler, ProxyHandler
from scan_archive import archive,load
URL="http://192.168.0.155/vehicle-scan/report.json"
MAX=2*1024*1024
class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self,*args,**kwargs):return None
def collect_once(folder,password):
    if not password:raise ValueError("Missing T6_SCAN_PASSWORD")
    auth=base64.b64encode(("admin:"+password).encode()).decode()
    opener=build_opener(ProxyHandler({}),NoRedirect())
    with opener.open(Request(URL,headers={"Authorization":"Basic "+auth,"Accept":"application/json"},method="GET"),timeout=12) as response:
        raw=response.read(MAX+1)
    if len(raw)>MAX:raise ValueError("Oversize report")
    d=json.loads(raw)
    if not isinstance(d,dict) or d.get("status")!="finished":return {"status":"no_finished_report"}
    if d.get("targets_completed")!=d.get("targets_total") or not d.get("targets_total"):return {"status":"incomplete"}
    folder=Path(folder);folder.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(prefix=".incoming-",dir=folder)
    try:
        with os.fdopen(fd,"wb") as stream:stream.write(raw)
        checked,_=load(tmp)
        dest=folder/(checked["report_id"]+".json")
        if dest.exists():
            if dest.read_bytes()!=raw:raise ValueError("Report ID collision or different serialization")
            return {"status":"already_saved","report_id":checked["report_id"]}
        return archive(tmp,folder)
    finally:
        Path(tmp).unlink(missing_ok=True)
def main():
    p=argparse.ArgumentParser();p.add_argument("--folder",required=True);p.add_argument("--once",action="store_true");a=p.parse_args()
    password=os.environ.get("T6_SCAN_PASSWORD","")
    if not password:p.exit(1,"Set T6_SCAN_PASSWORD in host environment\n")
    while True:
        try:
            r=collect_once(a.folder,password)
            if a.once or r.get("file"):print(json.dumps(r),flush=True)
        except Exception as e:
            print("Scan collector: "+type(e).__name__+": "+str(e),flush=True)
            if a.once:raise SystemExit(1)
        if a.once:return
        time.sleep(20)
if __name__=="__main__":main()
