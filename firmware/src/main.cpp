#include "dpf_value_codec.h"
#include <Arduino.h>
#include <math.h>
#include <WiFi.h>
#include <WebServer.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <esp_system.h>
#include <Update.h>
#include <Preferences.h>
#include "config.h"
#include "obd.h"
#include "egt_codec.h"
#include "dpf_schedule.h"
#include "pressure_codec.h"
#include "network_config.h"
#include "advanced_diagnostics.h"
#include "session_manager.h"
WiFiClient net; PubSubClient mqtt(net); WebServer web(80);
const char* base="vehicle/t6/";
bool active=false,canOK=false,paused=false,configured=false,setupRequested=false,webRunning=false;
uint32_t retry=0,lastPoll=0,lastStatus=0,sessionStart=0,armStart=0; bool armed=false;
constexpr uint32_t SESSION_MS=300000, ARM_MS=30000;
constexpr uint32_t IGNITION_SETTLE_MS=8000;
uint32_t bootAt=0;
size_t cursor=0; uint8_t scanPage=0, failures=0; bool scanning=false;
uint32_t masks[6]={}; bool supported[PARAM_COUNT]={}, valid[PARAM_COUNT]={}; float values[PARAM_COUNT]={}; uint32_t measured[PARAM_COUNT]={};
String reason="boot", token, otaPassword;
bool updating=false, otaOK=false, otaAuthorized=false, rebootPending=false, autoEnabled=false, autoAttempted=false;
uint32_t rebootAt=0;
// autoAttempted is a manual/fault latch; transient failures release it via backoff.
constexpr uint32_t PID_RETRY_MS=30000, ECU_SILENCE_MS=15000;
uint32_t retrySince=0,retryDelay=0,lastEcuReply=0;
uint32_t pidFailedAt[PARAM_COUNT]={},pidTimeouts[PARAM_COUNT]={}; bool pidCooling[PARAM_COUNT]={},everMeasured[PARAM_COUNT]={};
uint8_t lastFailedPid=0; bool hasFailedPid=false;

// Optional identity/DTC reads, isolated from normal PID failure counters.
String extValues[5]; bool extValid[5]={}; uint8_t extNext=0;
uint32_t extAt=0; bool extEnabled=false, boostValid=false;
float boost=0; uint32_t rawValues[PARAM_COUNT]={};
const char* labels[PARAM_COUNT]={"Engine RPM","Vehicle speed","Coolant temperature","Engine load","Intake absolute pressure","Mass air flow","Fuel level","ECU voltage","Engine oil temperature","Fuel rate","Intake air temperature","Barometric pressure","Ambient temperature","Engine runtime","Throttle position","Fuel rail pressure","Accelerator D","Accelerator E","Absolute engine load","Commanded EGR","EGR error","Actual torque percent","Requested torque percent","Reference torque","Distance with MIL on","Distance since DTC clear","Warmups since DTC clear","Catalyst temperature B1S1","Relative throttle","Check engine (0/1)","Confirmed emissions DTC count","OBD odometer"};
// Experimental CXHA-family profile. Exact DID mapping is not verified on this ECU.
struct Probe {const char* name;uint16_t did;uint8_t bytes;float scale,offset;const char* unit;};
const Probe probes[]={
 {"dpf_soot_calc",0x208B,2,0.01f,0,"g"},{"dpf_soot_measured",0x208C,2,0.01f,0,"g"},
 {"dpf_distance",0x208D,2,0.1f,0,"km"},{"dpf_time",0x2089,2,1,0,"min"},
 {"dpf_fuel",0x20D8,2,0.01f,0,"L"},{"dpf_ash",0x406C,2,0.01f,0,"g"},
 {"dpf_regen_duration",0x207D,2,1,0,"s"},{"ecu_odometer",0x295A,3,1,0,"km"},
 {"dpf_inlet_temp",0x11B2,2,0.1f,-273.1f,"°C"},{"dpf_outlet_temp",0x10F9,2,0.1f,-273.1f,"°C"},
 {"dsg_temp",0x2104,0,0,0,""},{"dpf_soot_calc_alt",0x114F,2,0.01f,0,"g"},{"dpf_soot_measured_alt",0x114E,2,0.01f,0,"g"}};
constexpr size_t PROBE_COUNT=sizeof(probes)/sizeof(probes[0]);
String probeHex[PROBE_COUNT];float probeValues[PROBE_COUNT]={};bool probeValid[PROBE_COUNT]={},probeSeen[PROBE_COUNT]={};uint32_t probeAt[PROBE_COUNT]={};
struct ProbeSetting { bool enabled; uint32_t interval; uint8_t bytes; float scale, offset; };
ProbeSetting probeSettings[PROBE_COUNT];
constexpr uint32_t PROFILE_MIN_MS=5000, PROFILE_MAX_MS=120000;
void defaultProfileSettings(){for(size_t i=0;i<PROBE_COUNT;i++)probeSettings[i]={i<8,5000,probes[i].bytes,probes[i].scale,probes[i].offset};}
bool parseProfileSettings(const String& body, bool save){
 if(body.length()>6000)return false;
 DynamicJsonDocument d(8192);if(deserializeJson(d,body)||!d.is<JsonArray>()||d.size()!=PROBE_COUNT)return false;
 ProbeSetting next[PROBE_COUNT];bool seen[PROBE_COUNT]={};
 for(JsonObject row:d.as<JsonArray>()){
  const char* name=row["name"]|"";size_t i=0;while(i<PROBE_COUNT&&strcmp(name,probes[i].name))i++;
  if(i==PROBE_COUNT||seen[i]||!row["enabled"].is<bool>()||!row["interval_ms"].is<uint32_t>()||!row["bytes"].is<uint8_t>()||!row["scale"].is<float>()||!row["offset"].is<float>())return false;
  uint32_t ms=row["interval_ms"];uint8_t bytes=row["bytes"];float scale=row["scale"],offset=row["offset"];
  if(ms<PROFILE_MIN_MS||ms>PROFILE_MAX_MS||bytes>4||(!probes[i].bytes&&bytes!=0)||!isfinite(scale)||!isfinite(offset)||fabsf(scale)>10000||fabsf(offset)>1000000)return false;
  seen[i]=true;next[i]={row["enabled"].as<bool>(),ms,bytes,scale,offset};
 }
 if(save){Preferences pref;if(!pref.begin("t6profile",false))return false;size_t n=pref.putString("settings",body);pref.end();if(n!=body.length())return false;}
 memcpy(probeSettings,next,sizeof(next));return true;
}
void loadProfileSettings(){defaultProfileSettings();Preferences pref;if(pref.begin("t6profile",true)){String body=pref.getString("settings","");pref.end();if(body.length())parseProfileSettings(body,false);}}
String exportProfileSettings(){DynamicJsonDocument d(8192);auto a=d.to<JsonArray>();for(size_t i=0;i<PROBE_COUNT;i++){auto r=a.createNestedObject();r["name"]=probes[i].name;r["enabled"]=probeSettings[i].enabled;r["interval_ms"]=probeSettings[i].interval;r["bytes"]=probeSettings[i].bytes;r["raw_type"]=dpfcodec::type(probes[i].did);r["scale"]=probeSettings[i].scale;r["offset"]=probeSettings[i].offset;}String out;serializeJsonPretty(d,out);return out;}
bool profileEnabled=false,profileVerified=false;
// Volatile owner opt-in only; service stop, fault or reboot disarms it.
bool profileAutoArmed=false,autoDpfEnabled=true,autoDpfIdentityBlocked=false;
DpfHeatHint heatHint;
void loadAutoDpf(){Preferences p;if(p.begin("t6dpfauto",true)){autoDpfEnabled=p.getBool("enabled",true);p.end();}}
bool saveAutoDpf(bool enabled){Preferences p;if(!p.begin("t6dpfauto",false))return false;size_t n=p.putBool("enabled",enabled);p.end();if(n!=1)return false;autoDpfEnabled=enabled;autoDpfIdentityBlocked=false;return true;}
uint32_t probeExpiry(size_t i){return dpfExpiry(i,probeSettings[i].interval);}
uint32_t probeInterval(size_t i){return profileAutoArmed&&i<8?dpfInterval(i,heatHint.hot):probeSettings[i].interval;}uint8_t profileIdentityStep=0;size_t probeCursor=0;uint32_t profileAt=0;
// AUTO is opt-in at build time only, with verified switched power.
bool ready(){return millis()-bootAt>=IGNITION_SETTLE_MS&&!updating&&!rebootPending&&!active&&canOK&&mqtt.connected()&&WiFi.status()==WL_CONNECTED;}
void loadOtaPassword(){Preferences p;if(p.begin("t6ota",false)){otaPassword=p.getString("password", "");if(otaPassword.length()!=32){char b[33];snprintf(b,sizeof(b),"%08lx%08lx%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random());otaPassword=b;if(p.putString("password",otaPassword)!=32)otaPassword="";}p.end();}if(otaPassword.length())Serial.println("OTA user: admin; password: "+otaPassword);}
bool otaAuth(){return otaPassword.length()==32&&web.authenticate("admin",otaPassword.c_str());}
String topic(const char* tail){return String(base)+tail;}
String sensorTopic(size_t i){return topic((String("telemetry/")+params[i].name).c_str());}
String availTopic(size_t i){return topic((String("availability/")+params[i].name).c_str());}
bool publish(const String& t,const char* payload,bool retain=false){return mqtt.publish(t.c_str(),payload,retain);}
String probeTopic(size_t i,const char* prefix){return topic((String(prefix)+"/experimental_"+probes[i].name).c_str());}
void profileDiscovery(size_t i){
 const auto& p=probes[i];if(!probeSettings[i].bytes)return;StaticJsonDocument<768> d;
 d["name"]=String("Experimental ")+p.name;d["unique_id"]=String("vw_t6_experimental_")+p.name;
 d["state_topic"]=probeTopic(i,"telemetry");d["unit_of_measurement"]=p.unit;d["state_class"]="measurement";d["suggested_display_precision"]=2;d["expire_after"]=probeExpiry(i)/1000;d["availability_mode"]="all";
 auto a=d.createNestedArray("availability");a.createNestedObject()["topic"]=topic("status");a.createNestedObject()["topic"]=probeTopic(i,"availability");
 d["device"]["identifiers"][0]="vw_t6_lilygo";d["device"]["name"]="Volkswagen T6";
 char out[768];serializeJson(d,out,sizeof(out));publish(String("homeassistant/sensor/vw_t6/experimental_")+p.name+"/config",out,true);
}
void egtOffline();
void cancelSensorResearch();
void stopProfile(){cancelSensorResearch();profileAutoArmed=false;heatHint.reset();egtOffline();profileEnabled=false;profileVerified=false;profileIdentityStep=0;for(size_t i=0;i<PROBE_COUNT;i++){probeValid[i]=false;if(mqtt.connected())publish(probeTopic(i,"availability"),"offline",true);}}
void profileJson(JsonObject obj){obj["enabled"]=profileEnabled;obj["ecu_verified"]=profileVerified;obj["experimental"]=true;auto list=obj.createNestedObject("parameters");for(size_t i=0;i<PROBE_COUNT;i++){auto item=list.createNestedObject(probes[i].name);char did[5];snprintf(did,sizeof(did),"%04X",probes[i].did);item["did"]=did;item["raw_type"]=dpfcodec::type(probes[i].did);item["enabled"]=probeSettings[i].enabled;item["interval_ms"]=probeInterval(i);item["response_hex"]=probeHex[i];item["valid"]=probeValid[i];if(probeValid[i])item["candidate_value"]=probeValues[i];else item["candidate_value"]=nullptr;item["unit"]=probes[i].unit; if(probeSeen[i])item["age_s"]=(millis()-probeAt[i])/1000;}}
// Optional standard OBD evidence, one bounded request every 5 seconds.
// Only advertised PIDs, during an owner-started and identity-verified profile.
struct StandardDpfSample {String raw;uint32_t at=0;bool seen=false,positive=false;};
constexpr uint8_t standardDpfPids[]={0x78,0x79,0x7A,0x7B,0x7C,0x73};
constexpr size_t STANDARD_DPF_COUNT=sizeof(standardDpfPids)/sizeof(standardDpfPids[0]);
StandardDpfSample standardDpf[STANDARD_DPF_COUNT];
uint32_t standardDpfAt=0;size_t standardDpfCursor=0;
float egtValues[4]={};bool egtValid[4]={};uint32_t egtAt=0;bool egtSeen=false;
String egtName(size_t i){return String("egt_b1s")+String(i+1);}
void egtOffline(){egtSeen=false;for(size_t i=0;i<4;i++){egtValid[i]=false;if(mqtt.connected())publish(topic(("availability/"+egtName(i)).c_str()),"offline",true);}}
void egtDiscovery(size_t i){
 String name=egtName(i);StaticJsonDocument<768>d;
 d["name"]=String("EGT Bank 1 Sensor ")+String(i+1);d["unique_id"]=String("vw_t6_")+name;
 d["state_topic"]=topic(("telemetry/"+name).c_str());d["unit_of_measurement"]="°C";d["device_class"]="temperature";d["state_class"]="measurement";d["expire_after"]=90;d["availability_mode"]="all";
 auto a=d.createNestedArray("availability");a.createNestedObject()["topic"]=topic("status");a.createNestedObject()["topic"]=topic(("availability/"+name).c_str());
 d["device"]["identifiers"][0]="vw_t6_lilygo";d["device"]["name"]="Volkswagen T6";
 String json;serializeJson(d,json);publish("homeassistant/sensor/vw_t6/"+name+"/config",json.c_str(),true);
}
void egtUpdate(const uint8_t* p,size_t n){
 decodeEgt78(p,n,egtValues,egtValid);egtAt=millis();egtSeen=true;float peak=-1000;for(size_t i=0;i<4;i++)if(egtValid[i]&&egtValues[i]>peak)peak=egtValues[i];heatHint.sample(peak);
 for(size_t i=0;i<4;i++){
  String name=egtName(i);
  if(egtValid[i]){egtDiscovery(i);char b[24];snprintf(b,sizeof(b),"%.1f",egtValues[i]);publish(topic(("telemetry/"+name).c_str()),b);}
  publish(topic(("availability/"+name).c_str()),egtValid[i]?"online":"offline",true);
 }
}
void egtJson(JsonArray rows){
 for(size_t i=0;i<4;i++){auto r=rows.createNestedObject();r["name"]=egtName(i);r["unit"]="°C";r["standard_pid"]="78";r["physical_location_verified"]=false;
 bool good=active&&profileEnabled&&profileVerified&&egtSeen&&egtValid[i]&&millis()-egtAt<=90000;
 r["valid"]=good;if(good)r["value"]=egtValues[i];else r["value"]=nullptr;if(egtSeen)r["age_s"]=(millis()-egtAt)/1000;}
}
bool standardDpfSupported(uint8_t pid){
 if(scanning||!active||scanPage<3||(pid!=0x73&&(pid<0x78||pid>0x7C)))return false;
 return (masks[3]&(1UL<<(31-((pid-1)%32))))!=0;
}
void standardDpfReset(){egtOffline();for(auto& x:standardDpf){x.raw="";x.at=0;x.seen=false;x.positive=false;}standardDpfAt=millis();standardDpfCursor=0;}
bool standardDpfPoll(uint32_t now){
 if(!active||!profileEnabled||!profileVerified||!canOK||paused||!mqtt.connected()||WiFi.status()!=WL_CONNECTED||now-standardDpfAt<1000)return false;
 standardDpfAt=now;
 for(size_t j=0;j<STANDARD_DPF_COUNT;j++){
  size_t i=standardDpfCursor++%STANDARD_DPF_COUNT;uint8_t pid=standardDpfPids[i];
  if(!standardDpfSupported(pid))continue;
  uint32_t interval=pid==0x78?(profileAutoArmed?(heatHint.hot?5000UL:20000UL):5000UL):120000UL;
  if(standardDpf[i].seen&&now-standardDpf[i].at<interval)continue;
  uint8_t p[256]={};size_t n=0;bool got=readDpfStandardPid(pid,p,n);
  auto& x=standardDpf[i];x.raw="";const char* digits="0123456789ABCDEF";
  for(size_t k=0;k<n;k++){x.raw+=digits[p[k]>>4];x.raw+=digits[p[k]&15];}
  x.at=millis();x.seen=true;x.positive=got&&n==(pid==0x73?7:(pid==0x7A||pid==0x7B?9:11))&&p[0]==0x41&&p[1]==pid;
  if(x.positive)lastEcuReply=x.at;
  if(pid==0x78)egtUpdate(p,x.positive?n:0);
  StaticJsonDocument<768>d;char key[3];snprintf(key,sizeof(key),"%02X",pid);
  d["firmware"]="2.4.6";d["pid"]=String(key);d["service"]="01";d["raw_hex"]=x.raw;d["positive_expected_length"]=x.positive;d["uptime_ms"]=x.at;float pressure=0;bool pressureValid=x.positive&&decodePressure(pid,p,n,pressure);d["decoded"]=(pid==0x78&&x.positive)||pressureValid;if(pid==0x73||pid==0x7A||pid==0x7B){d["pressure_valid"]=pressureValid;d["pressure_unit"]="hPa";if(pressureValid)d["pressure_value"]=pressure;else d["pressure_value"]=nullptr;}d["ecu_part"]="04L906056KG";d["ecu_software"]="6168";
  String json;serializeJson(d,json);publish(topic("diagnostics/dpf_standard_raw"),json.c_str(),false);
  return true;
 }
 return false;
}
void standardDpfJson(JsonObject root){
 root["firmware"]="2.4.6";root["profile_active"]=profileEnabled&&profileVerified&&active;
 root["bitmap_60_known"]=active&&!scanning&&scanPage>=3;root["decoded"]=false;
 auto rows=root.createNestedArray("standard_pids");
 const char* labels[]={"EGT bank 1","EGT bank 2","DPF pressure bank 1","DPF pressure bank 2","DPF temperature","Exhaust pressure (not DPF delta)"};
 for(size_t i=0;i<STANDARD_DPF_COUNT;i++){
  uint8_t pid=standardDpfPids[i];char key[3];snprintf(key,sizeof(key),"%02X",pid);
  auto r=rows.createNestedObject();r["pid"]=String(key);r["label"]=labels[i];
  r["advertised"]=standardDpfSupported(pid);auto& x=standardDpf[i];
  if(active&&profileEnabled&&profileVerified&&x.seen&&millis()-x.at<=180000){
   r["raw_hex"]=x.raw;r["positive_expected_length"]=x.positive;r["age_s"]=(millis()-x.at)/1000;
  }else{r["raw_hex"]=nullptr;r["positive_expected_length"]=false;}
 }
}
// Read-only cached pressure evidence; no live query from HTTP.
bool cachedPressure(uint8_t pid,float& v){
 if(!active||!profileEnabled||!profileVerified)return false;
 for(size_t i=0;i<STANDARD_DPF_COUNT;i++){
  if(standardDpfPids[i]!=pid)continue;
  const auto& x=standardDpf[i];if(!x.seen||!x.positive||millis()-x.at>45000||x.raw.length()>22||x.raw.length()%2)return false;
  uint8_t p[11]={};for(size_t j=0;j<x.raw.length()/2;j++){char b[3]={x.raw[2*j],x.raw[2*j+1],0};p[j]=(uint8_t)strtoul(b,nullptr,16);}
  return decodePressure(pid,p,x.raw.length()/2,v);
 }return false;
}
void pressureEvidence(JsonObject root){
 root["firmware"]="2.4.6";root["profile_active"]=active&&profileEnabled&&profileVerified;
 root["bitmap_60_known"]=active&&!scanning&&scanPage>=3;
 root["ecu_part"]="04L906056KG";root["ecu_software"]="6168";
 root["sensor_location_verified"]=false;root["vag_pressure_did_verified"]=false;
 root["regeneration_active"]=nullptr;root["ash_adaptation_enabled"]=false;
 auto rows=root.createNestedArray("pressure_channels");
 const uint8_t ids[]={0x73,0x7A,0x7B};const char* names[]={"exhaust_pressure_b1","dpf_delta_b1","dpf_delta_b2"};
 for(size_t i=0;i<3;i++){float v;auto r=rows.createNestedObject();char key[3];snprintf(key,sizeof(key),"%02X",ids[i]);r["pid"]=String(key);r["name"]=names[i];r["advertised"]=standardDpfSupported(ids[i]);r["unit"]="hPa";bool ok=cachedPressure(ids[i],v);r["valid"]=ok;if(ok)r["value"]=v;else r["value"]=nullptr;}
 auto context=root.createNestedObject("operating_context");
 const size_t idx[]={0,1,2,5,11};const char* keys[]={"rpm","speed_kmh","coolant_c","maf_g_s","barometric_kpa"};
 for(size_t i=0;i<5;i++){size_t k=idx[i];auto r=context.createNestedObject(keys[i]);bool ok=active&&valid[k]&&millis()-measured[k]<=10000;r["valid"]=ok;if(ok){r["value"]=values[k];r["age_s"]=(millis()-measured[k])/1000;}else r["value"]=nullptr;}
 root["note"]="PID 73 is exhaust pressure, not DPF delta. Context samples are asynchronous.";
}
// One-shot, local admin, fixed read-only candidates. No session transition or writes.
struct SensorCandidate {uint16_t did;const char* label;const char* source;};
const SensorCandidate sensorCandidates[]={
 {0x14F5,"differential_pressure","both"},{0x10F1,"pressure_offset","dashboard"},
 {0x1AD4,"regen_status","dashboard"},{0x1ABF,"ash_limit","dashboard"},
 {0x115C,"service_regen_status","dashboard"},{0x1153,"ash_alternative","monitor"},
 {0x163B,"post_injection_2","monitor"},{0x167D,"post_injection_3","monitor"}};
constexpr size_t SENSOR_RESEARCH_COUNT=sizeof(sensorCandidates)/sizeof(sensorCandidates[0]);
DynamicJsonDocument sensorResearchReport(12288);
bool sensorResearchRunning=false;size_t sensorResearchCursor=0;uint32_t sensorResearchAt=0,sensorResearchStart=0;
void cancelSensorResearch(){if(sensorResearchRunning){sensorResearchRunning=false;sensorResearchReport["status"]="interrupted";}}
bool sensorResearchAllowed(){return active&&canOK&&profileEnabled&&profileVerified&&!scanning&&!paused&&!updating&&!rebootPending&&!sessionBusy()&&!advancedBusy()&&!extEnabled&&mqtt.connected()&&WiFi.status()==WL_CONNECTED;}
bool sensorResearchPoll(uint32_t now){
 if(!sensorResearchRunning)return false;
 if(!sensorResearchAllowed()||now-sensorResearchStart>30000){cancelSensorResearch();return false;}
 if(now-sensorResearchAt<1000)return false;
 sensorResearchAt=now;
 uint32_t rpm=0,speed=0;
 if(!requestPid(0x0C,2,rpm)||!requestPid(0x0D,1,speed)||speed!=0||rpm>4400){cancelSensorResearch();sensorResearchReport["status"]="stationary_or_idle_check_failed";return true;}
 const auto& c=sensorCandidates[sensorResearchCursor];uint8_t p[256]={};size_t n=0;
 bool got=readSensorResearch(c.did,p,n);bool positive=got&&n>=4&&p[0]==0x62&&p[1]==(c.did>>8)&&p[2]==(c.did&255);
 bool negative=got&&n==3&&p[0]==0x7F&&p[1]==0x22;
 if(positive||negative)lastEcuReply=millis();
 auto r=sensorResearchReport["observations"].as<JsonArray>().createNestedObject();
 char key[5];snprintf(key,sizeof(key),"%04X",c.did);r["did"]=String(key);r["candidate_label"]=c.label;r["source"]=c.source;
 r["rpm"]=rpm/4.0f;r["speed_kmh"]=speed;r["uptime_ms"]=millis();r["mapping_verified"]=false;
 String raw;const char* digits="0123456789ABCDEF";for(size_t i=0;i<n;i++){raw+=digits[p[i]>>4];raw+=digits[p[i]&15];}r["raw_hex"]=raw;
 r["status"]=positive?"positive":negative?"negative":got?"unexpected_response":"no_response";
 if(negative)r["nrc"]=p[2];
 if(positive){r["payload_bytes"]=n-3;if(n<=7){uint32_t v=0;for(size_t i=3;i<n;i++)v=(v<<8)|p[i];r["raw_unsigned"]=v;if(n==5)r["raw_signed16"]=(int32_t)(v>=32768?v-65536LL:v);}}
 if(sensorResearchReport.overflowed()){cancelSensorResearch();sensorResearchReport["status"]="buffer_limit";return true;}
 if(++sensorResearchCursor>=SENSOR_RESEARCH_COUNT){sensorResearchRunning=false;sensorResearchReport["status"]="finished";sensorResearchReport["finished_ms"]=millis();}
 return true;
}
void sensorResearchPage(){
 if(!otaAuth()){web.requestAuthentication();return;}web.sendHeader("Cache-Control","no-store");
 String h="<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><style>body{font:16px system-ui;max-width:900px;margin:20px auto;padding:16px}pre{white-space:pre-wrap;overflow-wrap:anywhere}button{padding:10px}</style><a href='/'>Home</a><h1>Extended UDS Sensor Research v2.4.6</h1><p>Park safely, engine off or stable idle in ventilation. Start existing profile first. Eight fixed read-only candidates from other VAG implementations. No verified physical units or session change.</p>";
 h+="<form method='post' action='/sensor-research/start'><input type='hidden' name='token' value='"+token+"'><button>Read eight candidates</button></form><form method='post' action='/sensor-research/stop'><input type='hidden' name='token' value='"+token+"'><button>Stop research</button></form><p><a href='/sensor-research/report.json'>Export JSON</a></p><pre>";
 String json;serializeJsonPretty(sensorResearchReport,json);h+=json+"</pre>";if(sensorResearchRunning)h+="<script>setTimeout(()=>location.reload(),1500)</script>";web.send(200,"text/html; charset=utf-8",h);
}
void startProfileCache(){
 profileEnabled=true;profileVerified=false;profileIdentityStep=0;profileAt=millis();probeCursor=0;standardDpfReset();memset(probeSeen,0,sizeof(probeSeen));
}
bool profileAutoEligible(uint32_t now){
 // Never start the CAN session, never override a stop. Require fresh normal RPM telemetry.
 return autoDpfEnabled&&!autoDpfIdentityBlocked&&CONFIRMED_IGNITION_SWITCHED_POWER&&active&&canOK&&!paused&&!scanning&&!updating&&!rebootPending&&!sessionBusy()&&!advancedBusy()&&!extEnabled&&mqtt.connected()&&WiFi.status()==WL_CONNECTED&&valid[0]&&now-measured[0]<=10000&&values[0]>0;
}
bool profilePoll(uint32_t now){
 if(!profileEnabled||now-profileAt<1000)return false;profileAt=now;
 if(!profileVerified){String id;bool ok=readExtended(profileIdentityStep?3:2,id);if(!ok||id!=(profileIdentityStep?"36313638":"30344C3930363035364B47")){if(profileAutoArmed)autoDpfIdentityBlocked=true;stopProfile();Serial.println("Profile identity mismatch or no reply");return true;}lastEcuReply=millis();if(++profileIdentityStep==2)profileVerified=true;return true;}
 size_t i=0;bool found=false;for(size_t j=0;j<PROBE_COUNT;j++){i=probeCursor++%PROBE_COUNT;if(probeSettings[i].enabled&&(!profileAutoArmed||i<8)&&(!probeSeen[i]||now-probeAt[i]>=probeInterval(i))){found=true;break;}}if(!found)return false;const auto& p=probes[i];const auto& cfg=probeSettings[i];uint32_t raw=0;uint8_t bytes=0;
 bool ok=readProfileDid(p.did,probeHex[i],raw,bytes);probeSeen[i]=true;probeAt[i]=millis();if(ok)lastEcuReply=probeAt[i];probeValid[i]=ok&&cfg.bytes&&bytes==cfg.bytes;
 int64_t decoded=0;if(probeValid[i]){probeValid[i]=dpfcodec::decode(p.did,raw,bytes,decoded);if(probeValid[i]){float v=(float)decoded*cfg.scale+cfg.offset;probeValues[i]=v;if(!isfinite(v))probeValid[i]=false;}}
 if(probeValid[i]){profileDiscovery(i);char b[32];snprintf(b,sizeof(b),"%.2f",probeValues[i]);publish(probeTopic(i,"telemetry"),b);publish(probeTopic(i,"availability"),"online",true);}else publish(probeTopic(i,"availability"),"offline",true);
 StaticJsonDocument<1024> d;d["name"]=p.name;d["experimental"]=true;d["firmware"]="2.4.6";d["ecu_part"]="04L906056KG";d["ecu_software"]="6168";d["uptime_ms"]=probeAt[i];char did[5];snprintf(did,sizeof(did),"%04X",p.did);d["did"]=String(did);d["scale"]=cfg.scale;d["offset"]=cfg.offset;d["payload_bytes"]=bytes;d["raw_type"]=dpfcodec::type(p.did);if(ok)d["raw_unsigned"]=raw;if(probeValid[i])d["raw_integer"]=decoded;d["response_hex"]=probeHex[i];d["valid"]=probeValid[i];if(probeValid[i])d["candidate_value"]=probeValues[i];else d["candidate_value"]=nullptr;d["unit"]=p.unit;String out;serializeJson(d,out);publish(topic("diagnostics/profile"),out.c_str(),false);return true;
}
// Read-only monitor: consumes existing profile cache, never sends CAN requests.
void dpfMonitorJson(JsonObject root){
 root["firmware"]="2.4.6";root["auto_profile_armed"]=profileAutoArmed;root["auto_dpf_enabled"]=autoDpfEnabled;root["regeneration_heat_hint"]=heatHint.hot;root["auto_dpf_identity_blocked"]=autoDpfIdentityBlocked;root["experimental"]=true;root["profile_enabled"]=profileEnabled;root["identity_verified"]=profileVerified;
 float delta; if(cachedPressure(0x7A,delta))root["differential_pressure"]=delta;else root["differential_pressure"]=nullptr;root["differential_pressure_unit"]="hPa";float ep;if(cachedPressure(0x73,ep))root["exhaust_pressure_b1_hpa"]=ep;else root["exhaust_pressure_b1_hpa"]=nullptr;egtJson(root.createNestedArray("exhaust_temperature"));root["regeneration_active"]=nullptr;
 auto rows=root.createNestedArray("parameters");
 for(size_t i=0;i<8;i++){
  auto r=rows.createNestedObject();r["name"]=probes[i].name;char did[5];snprintf(did,sizeof(did),"%04X",probes[i].did);r["did"]=String(did);
  bool fresh=active&&profileEnabled&&profileVerified&&probeValid[i]&&millis()-probeAt[i]<=probeExpiry(i);
  r["interval_ms"]=probeInterval(i);r["valid"]=fresh;r["unit"]=probes[i].unit;r["raw_hex"]=probeHex[i];r["scale"]=probeSettings[i].scale;r["offset"]=probeSettings[i].offset;
  if(fresh)r["candidate_value"]=probeValues[i];else r["candidate_value"]=nullptr;
  if(probeSeen[i])r["age_s"]=(millis()-probeAt[i])/1000;
 }
}
void dpfMonitorPage(){
 if(!otaAuth()){web.requestAuthentication();return;}web.sendHeader("Cache-Control","no-store");
 String h=R"HTML(<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><style>body{font:16px system-ui;max-width:900px;margin:20px auto;padding:12px;background:#eef2f6;color:#172335}article{background:white;border-radius:10px;padding:14px}main{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:10px}small{display:block;color:#526174}canvas{width:100%;height:220px;background:white}h2{font-size:24px}button{padding:10px}</style><a href="/">Home</a> | <a href="/dpf-service">Service report</a> | <a href="/api/dpf-monitor">JSON</a> | <a href="/api/dpf-standard">Standard OBD evidence</a> | <a href="/api/dpf-pressure">Pressure research JSON</a> | <a href="/sensor-research">Extended UDS research</a> | <a href="/sensor-session">Session comparison</a> | <a href="/vehicle-scan">Full vehicle scan</a><h1>DPF Monitoring Center v2.4.6</h1><p>Candidate values only; compare with VCDS. This page never starts polling or sends diagnostic requests. AUTO DPF is configured on the home page; temperature hint is not verified regeneration.</p><p id="state">Waiting for cache</p><main id="cards"></main><h2>Soot trend (this browser tab)</h2><canvas id="trend" width="800" height="220"></canvas><p>Orange: calculated; teal: measured. Gaps are missing readings. No factory limits or verified regeneration state.</p><h2>EGT Bank 1 — standard OBD</h2><main id="egtCards"></main><canvas id="egtTrend" width="800" height="220"></canvas><p>Sensor positions unverified. Pressure and regeneration state not mapped.</p><script>
const hist=[],seen=new Set(),egtHist=[];let busy=false,egtKey=null;
function drawEgt(rows){const box=document.getElementById('egtCards');box.replaceChildren();for(const p of rows){const a=document.createElement('article');a.textContent=p.name+' : '+(p.valid?Number(p.value).toFixed(1)+' °C':'Unavailable');box.append(a);}const key=rows.map(p=>[p.valid,p.value,p.age_s===undefined?'':Math.round(Date.now()/1000)-p.age_s].join(':')).join('|');if(key!==egtKey){egtKey=key;egtHist.push(rows.map(p=>p.valid?p.value:null));if(egtHist.length>120)egtHist.shift();}
const c=document.getElementById('egtTrend'),x=c.getContext('2d');x.clearRect(0,0,c.width,c.height);const vals=egtHist.flat().filter(Number.isFinite);if(!vals.length)return;const lo=Math.min(0,...vals),hi=Math.max(lo+1,...vals);x.fillStyle='#526174';x.fillText(hi.toFixed(0)+' °C',2,14);x.fillText(lo.toFixed(0)+' °C',2,205);for(let j=0;j<4;j++){x.strokeStyle=['#b45309','#0f766e','#2563eb','#9333ea'][j];x.beginPath();let prev=false;egtHist.forEach((p,i)=>{if(!Number.isFinite(p[j])){prev=false;return;}const a=48+i*740/Math.max(1,egtHist.length-1),b=200-180*(p[j]-lo)/(hi-lo);if(prev)x.lineTo(a,b);else x.moveTo(a,b);prev=true;});x.stroke();}}
function draw(){const c=document.getElementById('trend'),x=c.getContext('2d');x.clearRect(0,0,c.width,c.height);const vals=hist.flatMap(p=>p.slice(1)).filter(Number.isFinite);if(!vals.length)return;const min=Math.min(0,...vals),max=Math.max(min+1,1,...vals);for(let j=1;j<=2;j++){x.strokeStyle=j===1?'#b45309':'#0f766e';x.lineWidth=2;x.beginPath();let prev=false;hist.forEach((p,i)=>{const a=40+i*740/Math.max(1,hist.length-1),b=190-170*(p[j]-min)/(max-min);if(!Number.isFinite(p[j])){prev=false;return;}if(prev)x.lineTo(a,b);else x.moveTo(a,b);prev=true;});x.stroke();}x.fillStyle='#526174';x.fillText(max.toFixed(1)+' g',5,20);x.fillText(min.toFixed(1)+' g',5,190);}
async function refresh(){if(busy)return;busy=true;try{const r=await fetch('/api/dpf-monitor',{cache:'no-store'});if(!r.ok)throw Error('HTTP '+r.status);const d=await r.json();drawEgt(d.exhaust_temperature||[]);document.getElementById('state').textContent=d.profile_enabled?(d.identity_verified?'Profile active; identity matched; '+(d.regeneration_heat_hint?'hot exhaust hint':'normal schedule'):'Identity check pending'):'Profile stopped; no live samples';const box=document.getElementById('cards');box.replaceChildren();for(const p of d.parameters){const a=document.createElement('article'),n=document.createElement('small'),v=document.createElement('h2'),b=document.createElement('small');n.textContent=p.name+' / '+p.did;v.textContent=p.valid?Number(p.candidate_value).toFixed(2)+' '+p.unit:'Unavailable';b.textContent=(p.raw_hex||'')+' | age '+(p.age_s??'—')+' s';a.append(n,v,b);box.append(a);}const a=d.parameters[0],b=d.parameters[1];const key=[a.age_s===undefined?'':Math.round(Date.now()/1000)-a.age_s,b.age_s===undefined?'':Math.round(Date.now()/1000)-b.age_s,a.raw_hex,b.raw_hex,a.valid,b.valid].join('|');if(!seen.has(key)){seen.add(key);hist.push([Date.now(),a.valid?a.candidate_value:null,b.valid?b.candidate_value:null]);if(hist.length>120)hist.shift();if(seen.size>500)seen.clear();draw();}}catch(e){document.getElementById('state').textContent='Cache unavailable: '+e.message;document.getElementById('cards').replaceChildren();document.getElementById('egtCards').replaceChildren();egtHist.push([null,null,null,null]);if(egtHist.length>120)egtHist.shift();egtKey=null;hist.push([Date.now(),null,null]);if(hist.length>120)hist.shift();draw();}finally{busy=false;}}
refresh();setInterval(refresh,5000);
</script>)HTML";
 web.send(200,"text/html; charset=utf-8",h);
}
void boostDiscovery(){
 StaticJsonDocument<768> d;d["name"]="Boost gauge pressure";d["unique_id"]="vw_t6_boost";d["state_topic"]=topic("telemetry/boost");d["unit_of_measurement"]="kPa";d["state_class"]="measurement";d["suggested_display_precision"]=0;d["expire_after"]=30;d["availability_mode"]="all";auto a=d.createNestedArray("availability");a.createNestedObject()["topic"]=topic("status");a.createNestedObject()["topic"]=topic("availability/boost");d["device"]["identifiers"][0]="vw_t6_lilygo";d["device"]["name"]="Volkswagen T6";char out[768];serializeJson(d,out,sizeof(out));publish("homeassistant/sensor/vw_t6/boost/config",out,true);publish(topic("availability/boost"),"offline",true);
}
void discovery(){
 for(size_t i=0;i<paramCount;i++){
  auto& p=params[i];if(i>=10&&!supported[i])continue;StaticJsonDocument<1024> d;
  d["name"]=labels[i];d["unique_id"]=String("vw_t6_")+p.name;d["state_topic"]=sensorTopic(i);
  d["availability_mode"]="all";auto a=d.createNestedArray("availability");a.createNestedObject()["topic"]=topic("status");a.createNestedObject()["topic"]=availTopic(i);
  if(p.unit[0])d["unit_of_measurement"]=p.unit;d["suggested_display_precision"]=p.precision;d["expire_after"]=max(30UL,(unsigned long)(p.interval/1000*3));d["state_class"]="measurement";
  auto dev=d.createNestedObject("device");dev["identifiers"][0]="vw_t6_lilygo";dev["name"]="Volkswagen T6";dev["manufacturer"]="LILYGO";dev["sw_version"]="2.4.6";
  char out[1024];serializeJson(d,out,sizeof(out));publish(String("homeassistant/sensor/vw_t6/")+p.name+"/config",out,true);
  publish(availTopic(i),valid[i]?"online":"offline",true);
  if(valid[i]){char v[32];snprintf(v,sizeof(v),"%.*f",(int)p.precision,values[i]);publish(sensorTopic(i),v);}
 }
}
void invalidate(){boostValid=false;if(mqtt.connected())publish(topic("availability/boost"),"offline",true);for(size_t i=0;i<paramCount;i++){valid[i]=false;if(mqtt.connected())publish(availTopic(i),"offline",true);}}
void stopSession(const char* why){
 sessionCancel();
 advancedCancel();
 stopProfile();active=false;scanning=false;armed=false;extEnabled=false;reason=why;sampleCan();stopCan();canOK=startCan(false);invalidate();
}
void retrySession(const char* why){
 twai_status_info_t state={};
 if(active&&(twai_get_status_info(&state)!=ESP_OK||state.state!=TWAI_STATE_RUNNING||state.tx_error_counter>=32||state.rx_error_counter>=32||state.bus_error_count>0)){
  autoAttempted=true;stopSession("CAN fault; local restart required");return;
 }
 stopSession(why);
 if(autoEnabled&&canOK&&!paused){autoAttempted=false;retrySince=millis();retryDelay=retryDelay?min(120000UL,(unsigned long)retryDelay*2):30000UL;}
}
void startSession(){
 sessionCancel();
 advancedCancel();
 stopProfile(); armed=false;stopCan();canOK=startCan(true);active=canOK;paused=false;sessionStart=millis();lastPoll=sessionStart;cursor=0;scanPage=0;failures=0;scanning=active;reason=active?"PID discovery":"CAN start failed";
 extNext=0;extAt=millis();memset(extValid,0,sizeof(extValid));lastEcuReply=millis();memset(pidCooling,0,sizeof(pidCooling));memset(masks,0,sizeof(masks));memset(supported,0,sizeof(supported));invalidate();if(!canOK){canOK=startCan(false);autoAttempted=true;reason="CAN start failed; local restart required";}
}
void status(JsonDocument& d){
 d["firmware"]="2.4.6";d["auto_profile_armed"]=profileAutoArmed;d["auto_dpf_enabled"]=autoDpfEnabled;d["regeneration_heat_hint"]=heatHint.hot;d["power_mode"]="ignition_switched";d["startup_wait_s"]=millis()-bootAt<IGNITION_SETTLE_MS?(IGNITION_SETTLE_MS-(millis()-bootAt)+999)/1000:0;d["uptime_s"]=millis()/1000;d["reset_reason"]=(int)esp_reset_reason();d["free_heap"]=ESP.getFreeHeap();d["active"]=active;d["mode"]=autoEnabled?"AUTO":"MANUAL";d["updating"]=updating;d["armed"]=armed;d["can_ok"]=canOK;d["paused"]=paused;d["rssi"]=WiFi.RSSI();d["reason"]=reason;d["rx"]=stats.rx;d["tx_queued"]=stats.tx;d["responses"]=stats.responses;d["timeouts"]=stats.timeouts;d["tx_rejected"]=stats.txRejected;d["tx_errors"]=stats.txErrors;d["rx_errors"]=stats.rxErrors;d["bus_errors"]=stats.busErrors;d["rx_missed"]=stats.missed;d["scanning"]=scanning;d["advanced_busy"]=advancedBusy();d["service_session"]=sessionBusy();d["last_failed_pid"]=hasFailedPid?(int)lastFailedPid:-1;
 d["retry_in_s"]=(!active&&autoEnabled&&!autoAttempted&&retryDelay>millis()-retrySince)?(retryDelay-(millis()-retrySince)+999)/1000:0;
 d["remaining_s"]=active&&!autoEnabled?(SESSION_MS-min(SESSION_MS,(uint32_t)(millis()-sessionStart)))/1000:0;
}
void callback(char* t,byte* payload,unsigned int len){
 if(String(t)=="homeassistant/status"){discovery();return;}
 if(String(t)!=topic("adapter/command")||len>512)return;
 StaticJsonDocument<512>d;if(deserializeJson(d,payload,len))return;
 const char* cmd=d["command"]|"";const char* id=d["request_id"]|"";
 StaticJsonDocument<1024> r;r["request_id"]=id;r["ok"]=true;
 if(!strcmp(cmd,"pause")||!strcmp(cmd,"stop")){if(!updating&&!rebootPending)stopSession("MQTT stop");paused=true;autoAttempted=true;}
 else if(strcmp(cmd,"get_status")){r["ok"]=false;r["error"]="Start locally with short BOOT; MQTT stop/status only";}
 status(r);char out[1024];serializeJson(r,out,sizeof(out));publish(topic("adapter/response"),out);
}
void page(){
 String h=R"HTML(<!doctype html><html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>T6 v2.4.6</title><style>body{font:16px system-ui;max-width:720px;margin:20px auto;padding:16px;background:#eef2f6;color:#172335}button{padding:12px;margin:8px 0}table{width:100%;border-collapse:collapse}td{padding:8px;border-bottom:1px solid #ccc}</style><h1>VW T6 Gateway v2.4.6</h1>)HTML";
 h+="<p>CAN: "+String(canOK?"OK":"OFF")+" | MQTT: "+String(mqtt.connected()?"online":"offline")+" | Mode: "+String(active?"ACTIVE":"LISTEN ONLY")+"</p><p>"+reason+"</p>";
 h+="<p>RX: "+String(stats.rx)+" | TX queued: "+String(stats.tx)+" | ECU replies: "+String(stats.responses)+" | Timeouts: "+String(stats.timeouts)+"</p>";
 h+="<p>AUTO: опрос после подключения Wi-Fi и MQTT, без таймера. Питание только при включённом зажигании. BOOT коротко — остановить/возобновить; 3 секунды — настройки Wi-Fi. После потери ответов ECU повтор через 30–120 секунд; после ошибки CAN требуется локальный перезапуск. Проблемный PID пропускается на 30 секунд.</p>";
 h+="<form method='post' action='/stop'><input type='hidden' name='token' value='"+token+"'><button>Stop</button></form><p><a href='/'>Обновить</a> | <a href='/api/status'>JSON status</a> | <a href='/ota'>OTA update</a> | <a href='/diagnostics'>Advanced diagnostics</a> | <a href='/service-session'>Service session</a> | <a href='/dpf-monitor'>DPF monitoring</a> | <a href='/adaptation-research'>Adaptation research</a> | <a href='/diagnostic-evidence'>Diagnostic evidence</a> | <a href='/dpf-service'>DPF service</a></p><table>";
 for(size_t i=0;i<paramCount;i++){h+="<tr><td>"+String(params[i].name)+"</td><td>"+(valid[i]?String(values[i],(unsigned int)params[i].precision)+" "+params[i].unit:(scanning?String("checking"):supported[i]?String("no data"):String("not confirmed")))+"</td></tr>";}h+="</table><h2>Diagnostics</h2><p>Boost: "+(boostValid?String(boost,0U)+" kPa":String("no data"))+"</p>";
 h+="<form method='post' action='/extended'><input type='hidden' name='token' value='"+token+"'><button>"+String(extEnabled?"Disable extended reads":"Read DTC / ECU identity")+"</button></form><p>Stationary vehicle only. Optional read-only test.</p><table>";
 const char* names[]={"VIN OBD","Stored DTC","ECU part (hex)","ECU software (hex)","VIN UDS"};for(int i=0;i<5;i++)h+="<tr><td>"+String(names[i])+"</td><td>"+(extValid[i]?extValues[i]:String("not confirmed"))+"</td></tr>";
 h+="</table><h2>Vehicle diagnostics</h2><p><a href=\'/vehicle-scan\'>Full Vehicle Scan (admin)</a></p><h2>Experimental CXHA profile</h2><p><a href='/profile-config'>JSON profile settings (admin)</a></p><p>Unverified formulas; compare with VCDS. DSG raw only.</p><p>AUTO DPF setting persists across reboot; starts only inside existing active session with fresh nonzero RPM. Temperature hint is not verified regeneration status.</p><form method=\'post\' action=\'/profile-auto\'><input type=\'hidden\' name=\'token\' value=\'"+token+"\'><button>"+String(autoDpfEnabled?"AUTO DPF: ON (disable)":"AUTO DPF: OFF (enable)")+"</button></form><form method='post' action='/profile'><input type='hidden' name='token' value='"+token+"'><button>"+String(profileEnabled?"Stop profile and disable AUTO DPF":"Start manual profile (stationary)")+"</button></form><table>";for(size_t i=0;i<PROBE_COUNT;i++){h+="<tr><td>"+String(probes[i].name)+"</td><td>"+(probeValid[i]?String(probeValues[i],2U)+" "+probes[i].unit:String("unverified / no data"))+"</td><td>"+probeHex[i]+"</td></tr>";}h+="</table><script>setTimeout(()=>location.reload(),5000)</script></html>";
 web.sendHeader("Cache-Control","no-store");web.send(200,"text/html; charset=utf-8",h);
}
void redirect(){web.sendHeader("Location","/");web.send(303,"text/plain","");}
void startWeb(){if(webRunning)return;static bool routes=false;if(routes){web.begin();webRunning=true;return;}routes=true;token=String(esp_random(),HEX)+String(esp_random(),HEX);
 advancedRoutes();
 sessionRoutes();
 web.on("/dpf-monitor",HTTP_GET,dpfMonitorPage);
 web.on("/api/dpf-monitor",HTTP_GET,[](){if(!otaAuth()){web.requestAuthentication();return;}DynamicJsonDocument d(8192);dpfMonitorJson(d.to<JsonObject>());String out;serializeJson(d,out);web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",out);});
 web.on("/",HTTP_GET,page);web.on("/api/status",HTTP_GET,[](){DynamicJsonDocument d(24576);status(d);profileJson(d.createNestedObject("cxha_profile"));auto a=d.createNestedObject("values");for(size_t i=0;i<paramCount;i++){if(valid[i])a[params[i].name]=values[i];else a[params[i].name]=nullptr;}
 auto info=d.createNestedObject("pid_status");for(size_t i=0;i<paramCount;i++){auto item=info.createNestedObject(params[i].name);item["supported"]=supported[i];item["valid"]=valid[i];item["timeouts"]=pidTimeouts[i];item["cooldown_s"]=pidCooling[i]&&millis()-pidFailedAt[i]<PID_RETRY_MS?(PID_RETRY_MS-(millis()-pidFailedAt[i])+999)/1000:0;if(everMeasured[i]){item["last_value"]=values[i];item["raw"]=rawValues[i];if(params[i].pid==0x21)item["at_limit"]=rawValues[i]==65535;item["age_s"]=(millis()-measured[i])/1000;}else item["last_value"]=nullptr;}auto diag=d.createNestedObject("diagnostics");const char* keys[]={"vin_obd","stored_dtc","ecu_part_hex","ecu_software_hex","vin_uds"};for(int i=0;i<5;i++){if(extValid[i])diag[keys[i]]=extValues[i];else diag[keys[i]]=nullptr;}diag["enabled"]=extEnabled;if(boostValid)a["boost"]=boost;else a["boost"]=nullptr;String o;serializeJson(d,o);web.sendHeader("Cache-Control","no-store");web.send(200,"application/json",o);});
 web.on("/profile-config",HTTP_GET,[](){if(!otaAuth()){web.requestAuthentication();return;}web.sendHeader("Cache-Control","no-store");String h="<h2>Experimental profile settings</h2><p>Stop diagnostics before saving. Fixed read-only DID allowlist. Changes do not validate formulas.</p><form method='POST' action='/profile-config'><input type='hidden' name='token' value='"+token+"'><textarea name='profile' rows='30' cols='70'>"+exportProfileSettings()+"</textarea><br><button>Save profile</button></form><a href='/'>Back</a>";web.send(200,"text/html; charset=utf-8",h);});
 web.on("/profile-config",HTTP_POST,[](){if(!otaAuth()||web.arg("token")!=token||active||updating||rebootPending){web.send(403,"text/plain","Admin and stopped diagnostics required");return;}if(!parseProfileSettings(web.arg("profile"),true)){web.send(400,"text/plain","Invalid profile or NVS write failed");return;}stopProfile();redirect();});
 web.on("/sensor-research",HTTP_GET,sensorResearchPage);
 web.on("/sensor-research/report.json",HTTP_GET,[](){if(!otaAuth()){web.requestAuthentication();return;}web.sendHeader("Cache-Control","no-store");web.sendHeader("Content-Disposition","attachment; filename=t6-sensor-research.json");String json;serializeJsonPretty(sensorResearchReport,json);web.send(200,"application/json",json);});
 web.on("/sensor-research/start",HTTP_POST,[](){if(!otaAuth()||web.arg("token")!=token){web.send(403,"text/plain","Admin required");return;}if(sensorResearchRunning||!sensorResearchAllowed()){web.send(409,"text/plain","Active verified profile required");return;}uint32_t rpm=0,speed=0;if(!requestPid(0x0C,2,rpm)||!requestPid(0x0D,1,speed)||speed!=0||rpm>4400){web.send(409,"text/plain","Stationary engine off or idle required");return;}sensorResearchReport.clear();sensorResearchReport["schema"]="t6_sensor_research_v1";sensorResearchReport["firmware"]="2.4.6";sensorResearchReport["ecu_part"]="04L906056KG";sensorResearchReport["ecu_software"]="6168";sensorResearchReport["status"]="running";sensorResearchReport["mapping_verified"]=false;sensorResearchReport["session_transition_requested"]=false;sensorResearchReport["ash_adaptation_enabled"]=false;sensorResearchReport["report_id"]=String(esp_random(),HEX)+"-"+String(esp_random(),HEX);sensorResearchReport["started_ms"]=millis();sensorResearchReport.createNestedArray("observations");sensorResearchCursor=0;sensorResearchStart=millis();sensorResearchAt=sensorResearchStart;sensorResearchRunning=true;web.sendHeader("Location","/sensor-research");web.send(303);});
 web.on("/sensor-research/stop",HTTP_POST,[](){if(!otaAuth()||web.arg("token")!=token){web.send(403,"text/plain","Admin required");return;}cancelSensorResearch();web.sendHeader("Location","/sensor-research");web.send(303);});
 web.on("/api/dpf-pressure",HTTP_GET,[](){if(!otaAuth()){web.requestAuthentication();return;}web.sendHeader("Cache-Control","no-store");DynamicJsonDocument d(4096);pressureEvidence(d.to<JsonObject>());String json;serializeJsonPretty(d,json);web.send(200,"application/json",json);});
 web.on("/api/dpf-standard",HTTP_GET,[](){if(!otaAuth()){web.requestAuthentication();return;}web.sendHeader("Cache-Control","no-store");DynamicJsonDocument d(4096);standardDpfJson(d.to<JsonObject>());String json;serializeJsonPretty(d,json);web.send(200,"application/json",json);});
 web.on("/profile-auto",HTTP_POST,[](){if(!otaAuth()||web.arg("token")!=token){web.send(403,"text/plain","Admin required");return;}if(updating||rebootPending||sessionBusy()||advancedBusy()){web.send(409,"text/plain","Diagnostic job busy");return;}if(!saveAutoDpf(!autoDpfEnabled)){web.send(500,"text/plain","NVS save failed");return;}stopProfile();redirect();});
 web.on("/profile",HTTP_POST,[](){if(sessionBusy()||advancedBusy()||web.arg("token")!=token||!active||updating||scanning||!otaAuth()){web.send(403,"text/plain","Active session and admin login required");return;}if(profileEnabled){if(!saveAutoDpf(false)){web.send(500,"text/plain","NVS save failed");return;}stopProfile();}else{uint32_t rpm=0,speed=0;if(!requestPid(0x0C,2,rpm)||!requestPid(0x0D,1,speed)||speed!=0){web.send(409,"text/plain","Stationary check failed");return;}startProfileCache();}redirect();});
 web.on("/extended",HTTP_POST,[](){if(sessionBusy()||advancedBusy()||web.arg("token")!=token||!active||updating||scanning||!otaAuth()){web.send(403,"text/plain","Active session and admin login required; visit /ota to authenticate");return;}extEnabled=!extEnabled;extNext=0;extAt=millis();memset(extValid,0,sizeof(extValid));redirect();});
 web.on("/start",HTTP_POST,[](){web.send(403,"text/plain","Use short BOOT press to start locally");});
 web.on("/ota",HTTP_GET,[](){if(!otaAuth()){web.requestAuthentication();return;}web.sendHeader("Cache-Control","no-store");web.send(200,"text/html", "<h2>T6 OTA</h2><p>Stop vehicle. Use stable power. Select firmware.bin only.</p><form method='POST' enctype='multipart/form-data' action='/ota?token="+token+"'><input type='file' name='firmware' required><button>Update</button></form>");});
 web.on("/ota",HTTP_POST,[](){if(!otaAuth()||!otaAuthorized||web.arg("token")!=token){web.send(403,"text/plain","Unauthorized");return;}if(!otaOK){updating=false;web.send(500,"text/plain","Update failed; reboot if needed");return;}web.send(200,"text/plain","Update written; restarting");rebootPending=true;rebootAt=millis();},[](){HTTPUpload& u=web.upload();if(u.status==UPLOAD_FILE_START){otaOK=false;otaAuthorized=otaAuth()&&web.arg("token")==token&&!updating&&!rebootPending;if(!otaAuthorized)return;updating=true;autoAttempted=true;stopSession("OTA");stopCan();canOK=false;otaOK=Update.begin(UPDATE_SIZE_UNKNOWN,U_FLASH);}else if(u.status==UPLOAD_FILE_WRITE){if(otaAuthorized&&otaOK&&Update.write(u.buf,u.currentSize)!=u.currentSize){otaOK=false;Update.abort();}}else if(u.status==UPLOAD_FILE_END){if(otaAuthorized&&otaOK){otaOK=Update.end(true);if(!otaOK)Update.abort();else{rebootPending=true;rebootAt=millis();}}if(otaAuthorized&&!otaOK){updating=false;canOK=startCan(false);}}else if(u.status==UPLOAD_FILE_ABORTED){if(otaAuthorized){Update.abort();updating=false;otaOK=false;canOK=startCan(false);}otaAuthorized=false;}});

 web.on("/stop",HTTP_POST,[](){if(updating||rebootPending||web.arg("token")!=token){web.send(403,"text/plain","Invalid token");return;}stopSession("web stop");autoAttempted=true;redirect();});web.begin();webRunning=true;
}
void enterSetup(){if(webRunning){web.stop();webRunning=false;}if(active)stopSession("setup");if(mqtt.connected()){publish(topic("status"),"offline",true);mqtt.disconnect();}stopCan();canOK=false;active=false;armed=false;setupRequested=true;startPortal();}
void button(){static bool down=false,wasActive=false;static uint32_t since=0;bool pressed=digitalRead(CONFIG_BUTTON_PIN)==LOW;
 if(pressed&&!down){down=true;since=millis();wasActive=active;if(active){stopSession("BOOT stop");autoAttempted=true;}}
 if(pressed&&down&&millis()-since>=3000){down=false;enterSetup();return;}
 if(!pressed&&down){down=false;if(!wasActive&&millis()-since>=50){if(ready()){autoAttempted=true;retryDelay=0;startSession();Serial.println("Local OBD start");}else Serial.println("BOOT start refused: CAN/WiFi/MQTT not ready");}}
}
void setup(){bootAt=millis();Serial.begin(115200);pinMode(CONFIG_BUTTON_PIN,INPUT_PULLUP);delay(3000);Serial.println("VW T6 Diagnostic Gateway v2.4.6");Serial.printf("Reset reason: %d\n",(int)esp_reset_reason());loadOtaPassword();loadProfileSettings();loadAutoDpf();autoEnabled=CONFIRMED_IGNITION_SWITCHED_POWER;WiFi.persistent(false);configured=loadNetwork();if(!configured){enterSetup();return;}
 WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(true);WiFi.begin(network.ssid,network.wifiPassword);mqtt.setServer(network.host,network.port);mqtt.setBufferSize(2048);mqtt.setSocketTimeout(2);mqtt.setKeepAlive(10);mqtt.setCallback(callback);canOK=startCan(false);}
void poll(uint32_t now){if(!active||now-lastPoll<400)return;lastPoll=now;
 if(scanning){uint32_t raw=0;
  if(!requestPid(scanPage*32,4,raw)){
   if(++failures<3)return;
   if(scanPage==0){retrySession("No PID bitmap from ECU");return;}
   scanPage--; // retain only previously confirmed pages
  }else{
   failures=0;lastEcuReply=millis();masks[scanPage]=raw;
   if(scanPage<5&&(raw&1)){scanPage++;return;}
  }
  scanning=false;reason="Polling supported PIDs";bool any=false;for(size_t i=0;i<paramCount;i++){uint8_t p=params[i].pid;uint8_t page=(p-1)/32;uint8_t bit=31-((p-1)%32);supported[i]=page<=scanPage&&((masks[page]>>bit)&1);any|=supported[i];params[i].last=0;}if(!any)retrySession("No supported configured PIDs");else {discovery();if(supported[4]&&supported[11])boostDiscovery();}return;}
 if(!sessionBusy()&&millis()-lastEcuReply>=ECU_SILENCE_MS){retrySession("ECU silent; retry scheduled");return;}
 if(sessionPoll(now))return;
 if(advancedPoll(now))return;
 if(extEnabled&&extNext<5&&now-extAt>=3000){extAt=now;uint8_t i=extNext++;extValid[i]=readExtended(i,extValues[i]);if(extValid[i])lastEcuReply=millis();DynamicJsonDocument d(2048);const char* keys[]={"vin_obd","stored_dtc","ecu_part_hex","ecu_software_hex","vin_uds"};for(int j=0;j<5;j++){if(extValid[j])d[keys[j]]=extValues[j];else d[keys[j]]=nullptr;}String out;serializeJson(d,out);publish(topic("diagnostics/identity"),out.c_str(),false);if(extNext==5)extEnabled=false;return;}
 if(profileAutoArmed&&!profileAutoEligible(now))stopProfile();
 if(!profileEnabled&&profileAutoEligible(now)){startProfileCache();profileAutoArmed=true;}
 if(egtSeen&&now-egtAt>90000)heatHint.reset();
 // Give normal RPM telemetry priority before the auto freshness deadline.
 bool rpmPriority=autoDpfEnabled&&supported[0]&&(!valid[0]||now-measured[0]>=5000)&&(!pidCooling[0]||now-pidFailedAt[0]>=PID_RETRY_MS);
 if(rpmPriority)cursor=0;
 else {if(standardDpfPoll(now))return;if(profilePoll(now))return;}
 if(sensorResearchPoll(now))return;
 for(size_t j=0;j<paramCount;j++){
  size_t i=cursor++%paramCount;auto& p=params[i];
  if(!supported[i]||(p.last&&now-p.last<p.interval))continue;
  if(pidCooling[i]&&now-pidFailedAt[i]<PID_RETRY_MS)continue;
  pidCooling[i]=false;p.last=now;float v;
  if(readPid(p,v,&rawValues[i])){
   lastEcuReply=millis();retryDelay=0;values[i]=v;valid[i]=true;everMeasured[i]=true;measured[i]=lastEcuReply;
   char out[32];snprintf(out,sizeof(out),"%.*f",(int)p.precision,v);publish(sensorTopic(i),out);publish(availTopic(i),"online",true);
  }else{
   valid[i]=false;pidCooling[i]=true;pidFailedAt[i]=millis();pidTimeouts[i]++;lastFailedPid=p.pid;hasFailedPid=true;
   publish(availTopic(i),"offline",true);
   Serial.printf("PID 0x%02X (%s) no reply; retry in 30s\n",p.pid,p.name);
  }break;
 }

}
void loop(){if(rebootPending){if(millis()-rebootAt>=1500)ESP.restart();delay(10);return;}if(updating){if(webRunning)web.handleClient();delay(5);return;}if(portalActive()){servicePortal();delay(5);return;}button();if(portalActive())return;if(setupRequested||!configured){static uint32_t lastTry=0;if(millis()-lastTry>=5000){lastTry=millis();startPortal();}delay(20);return;}
 uint32_t now=millis();if(armed&&now-armStart>=ARM_MS)armed=false;
 if(active&&(!autoEnabled&&now-sessionStart>=SESSION_MS))stopSession("manual timeout");else if(active&&(WiFi.status()!=WL_CONNECTED||!mqtt.connected()))retrySession("network lost");
 static uint32_t lastWifiRetry=0;
 if(WiFi.status()!=WL_CONNECTED){if(webRunning){web.stop();webRunning=false;}if(now-lastWifiRetry>=30000){lastWifiRetry=now;WiFi.reconnect();}}else{startWeb();}
 if(webRunning)web.handleClient();if(updating||rebootPending)return;
 if(!mqtt.connected()&&WiFi.status()==WL_CONNECTED&&(now-retry>=5000||retry==0)){if(active)retrySession("MQTT reconnect");retry=now;if(mqtt.connect("vw_t6_lilygo",network.user[0]?network.user:nullptr,network.user[0]?network.password:nullptr,topic("status").c_str(),1,true,"offline")){mqtt.subscribe(topic("adapter/command").c_str(),1);mqtt.subscribe("homeassistant/status");publish(topic("status"),"offline",true);invalidate();stopProfile();discovery();publish(topic("status"),"online",true);}}
 mqtt.loop();now=millis();if(active&&(!autoEnabled&&now-sessionStart>=SESSION_MS))stopSession("manual timeout");else if(active&&(!mqtt.connected()||WiFi.status()!=WL_CONNECTED))retrySession("network lost");
 if(canOK){sampleCan();twai_status_info_t s={};if(twai_get_status_info(&s)!=ESP_OK||s.state!=TWAI_STATE_RUNNING||s.tx_error_counter>=32||s.rx_error_counter>=32||(active&&s.bus_error_count>0)){if(active){autoAttempted=true;stopSession("CAN fault; local restart required");}else{stopCan();canOK=false;reason="CAN fault; reboot to retry";}}}
 now=millis();if(autoEnabled&&!autoAttempted&&!paused&&ready()&&(!retryDelay||now-retrySince>=retryDelay)){autoAttempted=true;startSession();}
 now=millis();if(canOK){drainCan();if(active)poll(now);}
 for(size_t i=0;i<paramCount;i++){if(valid[i]&&millis()-measured[i]>=max(30000UL,(unsigned long)(params[i].interval*3))){valid[i]=false;if(mqtt.connected())publish(availTopic(i),"offline",true);}}
 for(size_t i=0;i<PROBE_COUNT;i++){if(probeValid[i]&&millis()-probeAt[i]>probeExpiry(i)){probeValid[i]=false;if(mqtt.connected())publish(probeTopic(i,"availability"),"offline",true);}}
 if(egtSeen&&millis()-egtAt>90000){heatHint.reset();egtOffline();}
 now=millis();static uint32_t lastBoost=0;if(now-lastBoost>=5000){lastBoost=now;bool good=active&&valid[4]&&valid[11]&&now-measured[4]<15000&&now-measured[11]<60000;if(good){boost=values[4]-values[11];char b[32];snprintf(b,sizeof(b),"%.0f",boost);publish(topic("telemetry/boost"),b);publish(topic("availability/boost"),"online",true);}else if(boostValid)publish(topic("availability/boost"),"offline",true);boostValid=good;}
 if(mqtt.connected()&&now-lastStatus>=5000){lastStatus=now;StaticJsonDocument<1024>d;status(d);char out[1024];serializeJson(d,out,sizeof(out));publish(topic("adapter/status"),out);Serial.printf("%s IP=%s %s\n",active?"ACTIVE":"PASSIVE",WiFi.localIP().toString().c_str(),out);}
 delay(5);
}
