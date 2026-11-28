"""Host-only MQTT publisher. Never subscribes to commands or accesses CAN."""
import argparse,json,os,time
from vehicle_health import build
BASE="vehicle/t6/health"
AV=BASE+"/publisher/status"
def send(client,topic,payload):
    msg=client.publish(topic,payload,qos=1,retain=True)
    msg.wait_for_publish(timeout=10)
    if not msg.is_published():raise RuntimeError("MQTT publish not acknowledged")
def publish(client,h):
    device={"identifiers":["vw_t6_vehicle_health"],"name":"VW T6 Vehicle Health","manufacturer":"Volkswagen"}
    def entity(key,name,state,attrs,**extra):
        topic=BASE+"/"+key
        cfg={"name":name,"unique_id":"vw_t6_health_"+key,"state_topic":topic+"/state","json_attributes_topic":topic+"/attributes","availability_topic":AV,"device":device,**extra}
        send(client,"homeassistant/sensor/vw_t6_health/"+key+"/config",json.dumps(cfg))
        send(client,topic+"/attributes",json.dumps(attrs,separators=(",",":")))
        send(client,topic+"/state",str(state))
    for r in h["modules"]:
        attrs={k:v for k,v in r.items() if k!="history"}
        entity("ecu_"+r["address"],"ECU "+r["address"]+" "+r["label"],r["status"],attrs)
    for k,n in (("with_evidence","ECU with DTC evidence"),("no_matching_dtc","ECU without matching DTC"),("unknown","ECU unknown"),("stale_or_unchecked","ECU stale or unchecked")):
        entity(k,n,h[k],{"historical":True,"time_basis":h["time_basis"],"last_full":h["last_full"]})
    entity("changes","DTC change history",len(h["changes"]),{"changes":h["changes"][-20:],"historical":True})
    send(client,AV,"online")
def main():
    import paho.mqtt.client as mqtt
    p=argparse.ArgumentParser();p.add_argument("--folder",required=True);a=p.parse_args()
    c=mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,client_id="t6-health-publisher")
    user=os.environ.get("MQTT_USER")
    if user:c.username_pw_set(user,os.environ.get("MQTT_PASSWORD",""))
    c.will_set(AV,"offline",qos=1,retain=True)
    c.connect(os.environ.get("MQTT_HOST","192.168.0.10"),int(os.environ.get("MQTT_PORT","1883")),keepalive=20)
    c.loop_start()
    try:
        for i in range(100):
            if c.is_connected():break
            time.sleep(.1)
        if not c.is_connected():raise RuntimeError("MQTT connection unavailable")
        while True:
            publish(c,build(a.folder))
            time.sleep(60)
    finally:
        if c.is_connected():
            try:send(c,AV,"offline")
            finally:c.disconnect()
        c.loop_stop()
if __name__=="__main__":main()
