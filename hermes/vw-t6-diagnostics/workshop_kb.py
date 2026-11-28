#!/usr/bin/env python3
"""Owner-managed local PDF text index. No vehicle/network operations."""
import argparse, hashlib, json, os, re, sqlite3, subprocess, tempfile
from pathlib import Path
DEFAULT_DB=Path(os.environ.get("HERMES_HOME","/opt/data"))/"t6-analytics"/"workshop"/"manual.sqlite3"
MAX_PDF=200*1024*1024
def build(pdf,db):
    pdf=Path(pdf);db=Path(db)
    if not pdf.is_file():raise ValueError("PDF not found: "+str(pdf))
    if pdf.stat().st_size>MAX_PDF:raise ValueError("PDF too large")
    digest=hashlib.sha256()
    with pdf.open("rb") as f:
        for chunk in iter(lambda:f.read(1024*1024),b""):digest.update(chunk)
    text=subprocess.run(["pdftotext","-layout","-enc","UTF-8",str(pdf.resolve()),"-"],capture_output=True,check=True,timeout=180).stdout.decode("utf-8")
    pages=text.split("\f")
    if pages and not pages[-1].strip():pages.pop()
    if not pages or not any(p.strip() for p in pages):raise ValueError("No searchable text; OCR not included")
    db.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(prefix=".manual-",suffix=".sqlite3",dir=db.parent);os.close(fd)
    try:
        with sqlite3.connect(tmp) as c:
            c.execute("CREATE TABLE meta (filename TEXT, sha256 TEXT, pages INTEGER)")
            c.execute("CREATE VIRTUAL TABLE pages USING fts5(body, tokenize='unicode61')")
            c.execute("INSERT INTO meta VALUES (?,?,?)",(pdf.name,digest.hexdigest(),len(pages)))
            c.executemany("INSERT INTO pages(rowid,body) VALUES (?,?)",enumerate(pages,1))
        os.replace(tmp,db)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
    return {"pdf":pdf.name,"sha256":digest.hexdigest(),"pages":len(pages),"nonempty_pages":sum(bool(p.strip()) for p in pages),"index":str(db)}
def connect(db):
    return sqlite3.connect(Path(db).resolve().as_uri()+"?mode=ro",uri=True)
def source(c):
    name,digest,pages=c.execute("SELECT filename,sha256,pages FROM meta").fetchone()
    return {"pdf":name,"sha256":digest,"pages":pages}
def search(db,query,limit=8):
    terms=re.findall(r"\w+",query,flags=re.UNICODE)
    if not terms or len(terms)>20:raise ValueError("Use 1–20 search words")
    match=" AND ".join('"'+t+'"' for t in terms)
    with connect(db) as c:
        src=source(c)
        rows=c.execute("SELECT rowid,snippet(pages,0,'[',']',' … ',45) FROM pages WHERE pages MATCH ? ORDER BY bm25(pages) LIMIT ?",(match,max(1,min(30,limit)))).fetchall()
    return {"source":src,"query":query,"results":[{"pdf_page":n,"excerpt":t} for n,t in rows],"note":"PDF page is 1-based; verify printed page and engine variant in original. Text extraction omits diagrams."}
def page(db,n):
    with connect(db) as c:
        src=source(c);row=c.execute("SELECT body FROM pages WHERE rowid=?",(n,)).fetchone()
    if row is None:raise ValueError("Page out of range")
    return {"source":src,"pdf_page":n,"text":row[0]}
def main():
    p=argparse.ArgumentParser();p.add_argument("--db",type=Path,default=DEFAULT_DB);s=p.add_subparsers(dest="cmd",required=True)
    b=s.add_parser("build");b.add_argument("pdf")
    q=s.add_parser("search");q.add_argument("query");q.add_argument("--limit",type=int,default=8)
    g=s.add_parser("page");g.add_argument("number",type=int)
    a=p.parse_args()
    try:
        r=build(a.pdf,a.db) if a.cmd=="build" else search(a.db,a.query,a.limit) if a.cmd=="search" else page(a.db,a.number)
        print(json.dumps(r,ensure_ascii=False,indent=2))
    except (OSError,ValueError,sqlite3.Error,subprocess.SubprocessError) as e:p.exit(1,"Workshop KB: "+str(e)+"\n")
if __name__=="__main__":main()
