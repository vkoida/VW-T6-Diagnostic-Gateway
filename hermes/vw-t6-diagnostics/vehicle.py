#!/usr/bin/env python3
import argparse, os, json, time, math, datetime, urllib.request, urllib.parse
from pathlib import Path
BASE='vehicle/t6/'
def config():
    p=Path(__file__).with_name('config.json')
    return json.loads(p.read_text()) if p.exists() else {}
def setting(c,k,default=None): return os.environ.get(k,c.get(k,default))
def decode(v):
    try: return json.loads(v)
    except ValueError: return v
def snapshot(c,seconds):
    import paho.mqtt.client as mqtt
    data={}; errors=[]; live=set(); advanced={}
    client=mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    user=setting(c,'MQTT_USER'); pw=setting(c,'MQTT_PASSWORD')
    if user: client.username_pw_set(user,pw)
    def connected(cl,u,f,rc,p):
        if rc.is_failure: errors.append(str(rc)); return
        cl.subscribe([(BASE+x,0) for x in ('status','adapter/status','telemetry/#','availability/#','diagnostics/#')])
    def message(cl,u,m):
        key=m.topic[len(BASE):]; v=decode(m.payload.decode(errors='replace'))
        if key.startswith(('telemetry/','diagnostics/','adapter/')) and m.retain:return
        if key.startswith('diagnostics/') and isinstance(v,dict) and 'report_id' in v and 'section' in v:
            rid=v['report_id']; phase=v.get('phase','unknown'); section=v['section']
            advanced.setdefault(rid,{})[phase+'/'+section]=v
        elif key=='diagnostics/profile':
            if isinstance(v,dict) and 'name' in v: data.setdefault(key,{})[v['name']]=v
        else: data[key]=v
        if not m.retain: live.add(key)
    client.on_connect=connected; client.on_message=message
    client.connect(setting(c,'MQTT_HOST','192.168.0.10'),int(setting(c,'MQTT_PORT',1883)),15)
    end=time.monotonic()+seconds
    try:
        while time.monotonic()<end and not errors:
            if client.loop(timeout=.2)!=0: errors.append('MQTT connection lost'); break
    finally: client.disconnect()
    online=data.get('status')=='online' and 'adapter/status' in live and not errors
    values={k.split('/',1)[1]:v for k,v in data.items() if k.startswith('telemetry/') and online and data.get('availability/'+k.split('/',1)[1])=='online'}
    return {'observed_at':datetime.datetime.now(datetime.timezone.utc).isoformat(),'adapter_live':online,'broker_status':data.get('status'),'adapter':data.get('adapter/status') if online else None,'telemetry':values,'identity':data.get('diagnostics/identity') if online else None,'experimental_profile':data.get('diagnostics/profile',{}) if online else {},'advanced_reports':advanced,'advanced_note':'Events observed during this capture only; reports can be partial. Check report_id, phase, section status and report_state. No new CAN request is sent.','errors':errors,'note':'Only non-retained readings received during this capture; identity/profile may require manual read on stationary vehicle. Experimental values unverified.'}
def ha(c,path):
    token=setting(c,'HA_TOKEN'); url=setting(c,'HA_URL','http://192.168.0.10:8123')
    if not token: raise ValueError('HA_TOKEN not configured')
    req=urllib.request.Request(url.rstrip('/')+path,headers={'Authorization':'Bearer '+token,'Accept':'application/json'})
    with urllib.request.urlopen(req,timeout=20) as r: return json.load(r)
def entities(c):
    ids=setting(c,'HA_ENTITY_IDS',[])
    if isinstance(ids,str): ids=ids.split(',')
    return [dict(entity_id=x['entity_id'],name=x.get('attributes',{}).get('friendly_name'),state=x['state'],unit=x.get('attributes',{}).get('unit_of_measurement')) for x in ha(c,'/api/states') if x['entity_id'] in ids or (not ids and ('vw_t6' in x['entity_id'] or 'volkswagen_t6' in x['entity_id']))]
def history(c,entity,hours):
    if entity not in {x['entity_id'] for x in entities(c)}: raise ValueError('Entity not in vehicle allowlist; configure HA_ENTITY_IDS')
    start=(datetime.datetime.now(datetime.timezone.utc)-datetime.timedelta(hours=hours)).isoformat()
    rows=ha(c,'/api/history/period/'+urllib.parse.quote(start,safe='')+'?'+urllib.parse.urlencode({'filter_entity_id':entity,'no_attributes':''}))
    samples=[]
    for r in (rows[0] if rows else []):
        try: v=float(r['state']); assert math.isfinite(v)
        except (ValueError,TypeError,AssertionError): continue
        samples.append({'time':r.get('last_changed'),'value':v})
    vals=[r['value'] for r in samples]
    return {'entity':entity,'hours':hours,'count':len(vals),'min':min(vals) if vals else None,'max':max(vals) if vals else None,'first':samples[0] if samples else None,'last':samples[-1] if samples else None,'samples':samples[-200:],'note':'State changes, not uniformly sampled; unavailable states omitted.'}
def main():
    p=argparse.ArgumentParser();p.add_argument('command',choices=['status','telemetry','dtc','dpf','report','entities','history','diagnostics','freeze_frame','readiness','dpf_latest','dpf_journal','dpf_live']);p.add_argument('--seconds',type=int,default=12);p.add_argument('--entity');p.add_argument('--save',help='Save observed JSON to a new local file; never overwrite');p.add_argument('--hours',type=int,default=24);a=p.parse_args();c=config()
    if a.command=='entities': return entities(c)
    if a.command=='history': return history(c,a.entity,max(1,min(168,a.hours)))
    if a.command in ('dpf','dpf_latest','dpf_journal'):
        from dpf_journal import read_report
        return read_report(setting(c,'DPF_HISTORY_DB','/opt/data/t6-analytics/history.sqlite3'),'journal' if a.command=='dpf_journal' else 'latest',max(1,min(2160,a.hours)))
    r=snapshot(c,max(6,min(60,a.seconds)))
    if a.command in ('diagnostics','freeze_frame','readiness','dtc'):
        wanted={'freeze_frame':lambda s:s.startswith('freeze_'),'readiness':lambda s:s=='readiness','dtc':lambda s:s in ('stored','pending','permanent','clear_result')}
        pred=wanted.get(a.command,lambda s:True)
        result={'observed_at':r['observed_at'],'adapter_live':r['adapter_live'],'identity':r['identity'] if a.command=='dtc' else None,'reports':{rid:{key:event for key,event in events.items() if pred(event['section']) or event['section']=='report_state'} for rid,events in r['advanced_reports'].items()},'note':r['advanced_note']}
        if a.save:
            fd=os.open(a.save,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
            with os.fdopen(fd,'w') as stream: json.dump(result,stream,ensure_ascii=False,indent=2)
        return result
    if a.command=='dpf_live': return {'adapter_live':r['adapter_live'],'telemetry':{k:v for k,v in r['telemetry'].items() if k.startswith('experimental_')},'raw':r['experimental_profile'],'note':r['note']}
    return r
if __name__=='__main__':
    try: print(json.dumps(main(),ensure_ascii=False,indent=2))
    except Exception as e: print(json.dumps({'error':str(e)},ensure_ascii=False)); raise SystemExit(1)
