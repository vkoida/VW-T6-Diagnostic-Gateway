#!/usr/bin/env python3
"""Offline lexical ODX/PDX explorer; does not resolve ODX links or execute services."""
import argparse, hashlib, json, re, zipfile
from pathlib import Path
import xml.etree.ElementTree as ET
MAX_FILE=32*1024*1024
MAX_TOTAL=128*1024*1024
MAX_MEMBERS=512
TARGET="EV_ECM20TDI03004L906056KG"
DEFAULT_TERMS=("IDE00427","IDE00428","IDE07903","IDE00275","G505","G450","differential pressure","ash mass","particle filter","regeneration","Differenzdruck","Aschemasse")
def local(tag):return tag.rsplit("}",1)[-1]
def documents(path):
    path=Path(path)
    if path.suffix.lower()==".pdx":
        with zipfile.ZipFile(path) as z:
            infos=z.infolist()
            if len(infos)>MAX_MEMBERS:raise ValueError("Too many archive members")
            total=0
            for i in infos:
                if i.is_dir() or not (Path(i.filename).suffix.lower().startswith(".odx") or Path(i.filename).suffix.lower()==".xml"):continue
                total+=i.file_size
                if i.file_size>MAX_FILE or total>MAX_TOTAL:raise ValueError("Archive size limit")
                with z.open(i) as stream:data=stream.read(MAX_FILE+1)
                if len(data)>MAX_FILE:raise ValueError("Member size limit")
                yield i.filename,data
    else:
        with path.open("rb") as stream:data=stream.read(MAX_FILE+1)
        if len(data)>MAX_FILE:raise ValueError("File size limit")
        yield path.name,data
def scan(path,terms=DEFAULT_TERMS,limit=250):
    if not terms or any(not t.strip() or len(t)>200 for t in terms):raise ValueError("Invalid search terms")
    result={"schema":"t6_odx_lexical_index_v1","target_asam":TARGET,"dataset_verified":False,"mapping_verified":False,"adaptation_enabled":False,"documents":[],"matches":[],"truncated":False}
    for name,data in documents(path):
        # Restrict to UTF-8/ASCII XML and reject DTD/entity declarations before parsing.
        raw=data.decode("utf-8-sig")
        if "\x00" in raw or re.search(r"<!\s*(DOCTYPE|ENTITY)\b",raw,re.I):raise ValueError("Unsupported XML encoding or DTD/entity declaration")
        root=ET.fromstring(raw)
        names=[(e.text or "").strip() for e in root.iter() if local(e.tag) in ("SHORT-NAME","LONG-NAME")]
        doc={"name":name,"sha256":hashlib.sha256(data).hexdigest(),"target_name_exact":TARGET in names,"target_name_mentioned":TARGET.casefold() in raw.casefold()}
        result["documents"].append(doc)
        for e in root.iter():
            if local(e.tag) not in ("SHORT-NAME","LONG-NAME","DESC","SD","TEXT"):continue
            val=" ".join(" ".join(e.itertext()).split())
            found=[t for t in terms if t.casefold() in val.casefold()]
            if not found:continue
            if len(result["matches"])>=limit:result["truncated"]=True;continue
            result["matches"].append({"document":name,"element":local(e.tag),"text":val[:1000],"terms":found,"target_name_exact_in_document":doc["target_name_exact"]})
    result["note"]="Lexical matches only, not resolved ECU variants, service references, DIDs, scaling or permissions. Exact name in document does not prove correct revision. No commands generated."
    return result
def compare(first,second):
    def load(p):
        with Path(p).open("rb") as stream:data=stream.read(1024*1024+1)
        if len(data)>1024*1024:raise ValueError("Report too large")
        d=json.loads(data)
        if d.get("scope")!="engine_sensor_session_comparison" or d.get("status")!="comparison_finished" or d.get("default_confirmed") is not True or d.get("extended_confirmed") is not True or d.get("identity_matches") is not True or d.get("ecu_part_hex")!="30344C3930363035364B47" or d.get("ecu_software_hex")!="36313638":raise ValueError("Incomplete or incompatible report")
        return d
    a,b=load(first),load(second)
    rows=[]
    for session in ("default_reads","extended_reads"):
        for did in sorted(set(a[session])|set(b[session])):
            x=a[session].get(did);y=b[session].get(did)
            rows.append({"session":session,"did":did,"before":x,"after":y,"same_raw":bool(x and y and x.get("raw_hex")==y.get("raw_hex"))})
    return {"same_report_id":a["report_id"]==b["report_id"],"reports":[a["report_id"],b["report_id"]],"rows":rows,"mapping_verified":False}
def main():
    p=argparse.ArgumentParser();sub=p.add_subparsers(dest="cmd",required=True)
    s=sub.add_parser("scan");s.add_argument("file");s.add_argument("--term",action="append");s.add_argument("--limit",type=int,default=250)
    sub.add_parser("catalog")
    c=sub.add_parser("compare");c.add_argument("first");c.add_argument("second")
    a=p.parse_args()
    if a.cmd=="scan":r=scan(a.file,a.term or DEFAULT_TERMS,max(1,min(1000,a.limit)))
    elif a.cmd=="catalog":r=json.loads(Path(__file__).with_name("diagnostic_catalog.json").read_text())
    else:r=compare(a.first,a.second)
    print(json.dumps(r,ensure_ascii=False,indent=2))
if __name__=="__main__":main()
