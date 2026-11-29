"""Candidate signed 208C interpretation; preserve stored evidence."""
import math,re
def normalize_measured(raw,scale,offset):
    if not isinstance(raw,str) or not re.fullmatch(r"62208C[0-9A-F]{4}",raw.upper()):return None
    if not all(type(x) in (int,float) and math.isfinite(x) for x in (scale,offset)):return None
    v=int(raw[-4:],16)
    if v==65535:return None
    result=(v-65536 if v>=32768 else v)*scale+offset
    return result if math.isfinite(result) else None

def normalize_rows(name,rows):
    if name!="dpf_soot_measured":return rows
    out=[]
    for t,raw,v,u,valid,scale,offset in rows:
        corrected=normalize_measured(raw,scale,offset) if valid else None
        out.append((t,raw,corrected,u,int(corrected is not None),scale,offset))
    return out
