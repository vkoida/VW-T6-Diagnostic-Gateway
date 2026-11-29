#include "dpf_value_codec.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebServer.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <esp_system.h>
#include "identity_ascii.h"
#include "obd.h"
#include "advanced_diagnostics.h"
#include "session_manager.h"
#include "vehicle_scan_codec.h"
#include "diagnostic_codec.h"
extern WebServer web;
extern PubSubClient mqtt;
extern String token;
extern bool active,canOK,scanning,updating,rebootPending,paused,extEnabled,autoAttempted;
extern uint32_t lastEcuReply;
extern bool otaAuth();
extern void stopProfile();
extern void invalidate();
extern void stopSession(const char*);
namespace {
constexpr uint32_t LIMIT_MS=18000, KEEPALIVE_MS=1200;
struct Probe {uint16_t did; const char* label; uint8_t width; float scale; const char* unit;};
constexpr Probe probes[]={
 {0x406C,"ash_candidate",2,0.01f,"g"},
 {0x208B,"soot_calculated_candidate",2,0.01f,"g"},
 {0x208C,"soot_measured_candidate",2,0.01f,"g"},
 {0x208D,"distance_since_regen_candidate",2,0.1f,"km"},
 {0x2089,"time_since_regen_candidate",2,1.0f,"min"},
 {0x20D8,"fuel_since_regen_candidate",2,0.01f,"L"},
 {0x207D,"regen_duration_candidate",2,1.0f,"s"},
 {0x295A,"odometer_candidate",3,1.0f,"km"}};
constexpr size_t COUNT=sizeof(probes)/sizeof(probes[0]);
DynamicJsonDocument dpfReport(16384), sessionReport(8192), researchReport(24576);
bool research=false, sensorCompare=false, vehicleScan=false;
DynamicJsonDocument scanReport(49152);
String scanResult="Not tested";
size_t scanCursor=0;uint8_t scanKind=0;
int scanSelected=-1;
size_t scanLimit(){return scanSelected<0?SCAN_TARGET_COUNT:1;}
constexpr size_t knownScanTargets[]={0,1,3,5,6,7,9,10,14,18};
uint32_t scanNext=0;
DynamicJsonDocument compareReport(16384);
String compareResult="Not tested";
size_t compareCursor=0;uint8_t comparePhase=0;
constexpr uint16_t compareDids[]={0x14F5,0x10F1,0x1AD4,0x1ABF,0x115C,0x1153,0x163B,0x167D};
constexpr size_t COMPARE_COUNT=sizeof(compareDids)/sizeof(compareDids[0]);
uint32_t compareNext=0;
size_t researchCursor=0;
String researchResult="Not tested";
constexpr uint16_t identityDids[]={0xF19E,0xF191,0xF195,0xF187,0xF189,0xF193,0xF194,0xF192};
bool running=false,dpf=false;
DynamicJsonDocument& current(){return vehicleScan?scanReport:sensorCompare?compareReport:(research?researchReport:(dpf?dpfReport:sessionReport));}
#define report current()
uint32_t started=0,lastKeep=0;
size_t dpfProbeIndex=0;
String dpfResult="Not tested", sessionResult="Not tested";
String& currentResult(){return vehicleScan?scanResult:sensorCompare?compareResult:(research?researchResult:(dpf?dpfResult:sessionResult));}
#define result currentResult()
bool allowed(){return active&&canOK&&!scanning&&!updating&&!rebootPending&&!paused&&mqtt.connected()&&WiFi.status()==WL_CONNECTED;}
bool stopped();
String hex(const uint8_t* p,size_t n){String h;const char* d="0123456789ABCDEF";for(size_t i=0;i<n;i++){h+=d[p[i]>>4];h+=d[p[i]&15];}return h;}
String esc(const String& s){String h=s;h.replace("&","&amp;");h.replace("<","&lt;");h.replace(">","&gt;");return h;}
void event(const char* type,JsonObjectConst row){
 if(!mqtt.connected())return;
 DynamicJsonDocument msg(2048);msg["type"]=type;msg["firmware"]="2.4.6";msg["started_uptime_ms"]=started;msg["report_id"]=report["report_id"];msg["data"].set(row);
 if(msg.overflowed()||measureJson(msg)>1750)return;
 String payload;serializeJson(msg,payload);mqtt.publish("vehicle/t6/diagnostics/dpf_service",payload.c_str(),false);
}
void log(const char* request,bool got,const uint8_t* p,size_t n){
 if(report["journal"].size()>=64){report["journal_truncated"]=true;return;}
 auto row=report["journal"].createNestedObject();row["request"]=String(request);row["uptime_ms"]=millis();row["raw_hex"]=hex(p,n);
 row["received"]=got;
 if(got&&n>=3&&p[0]==0x7F){row["nrc"]=p[2];row["nrc_text"]=p[2]==0x31?"Request out of range":p[2]==0x11?"Service not supported":p[2]==0x22?"Conditions not correct":p[2]==0x33?"Security access denied":p[2]==0x78?"Response pending":"Other negative response";}
}
bool stopped(){
 if(!allowed())return false;
 bool all=true;
 for(uint8_t pid: {uint8_t(0x0C),uint8_t(0x0D)}){
  uint8_t p[256]={};size_t n=0;uint32_t v=0;
  bool got=readAdvancedObd(1,pid,p,n);
  size_t journalBefore=report["journal"].size();log(pid==0x0C?"010C":"010D",got,p,n);
  bool valid=got&&diagcodec::value(p,n,1,pid,pid==0x0C?2:1,v);
  auto row=report["journal"][report["journal"].size()-1].as<JsonObject>();
  if(valid)lastEcuReply=millis();
  if(report["journal"].size()>journalBefore){if(valid)row["decoded_raw"]=v;row["stationary_ok"]=valid&&v==0;}
  if(!valid||v!=0)all=false;
 }
 return all;
}
bool session(uint8_t sub){
 uint8_t p[256]={};size_t n=0;bool got=serviceSessionRequest(sub,p,n);
 log(sub==1?"1001":"1003",got,p,n);
 if(got&&n>=2&&p[0]==0x50&&p[1]==sub){lastEcuReply=millis();if(n>=6){report["p2_server_max_ms"]=(uint16_t(p[2])<<8)|p[3];report["p2_star_server_max_ms"]=10UL*((uint16_t(p[4])<<8)|p[5]);}return true;}
 return false;
}
bool keep(){
 uint8_t p[256]={};size_t n=0;bool got=serviceTesterPresent(p,n);log("3E00",got,p,n);
 if(got&&n==2&&p[0]==0x7E&&p[1]==0){lastEcuReply=millis();lastKeep=millis();return true;}return false;
}
void closeSession(const char* why){
 running=false;result=why;
 bool ok=allowed()&&session(1);
 report["default_confirmed"]=ok;report["completed_uptime_ms"]=millis();
 report["status"]=ok?why:"default_unconfirmed";
 result+=ok?"; default session confirmed":"; default unconfirmed, polling stopped";
 if(dpf&&!research){StaticJsonDocument<512> end;end["report_id"]=report["report_id"];end["status"]=report["status"];end["default_confirmed"]=ok;end["parameters_count"]=report["parameters"].size();event("finished",end.as<JsonObjectConst>());}
 if(!ok){autoAttempted=true;stopSession("DPF service return unconfirmed");}
}
bool auth(){if(otaAuth())return true;web.requestAuthentication();return false;}
bool postAuth(){if(!auth())return false;if(web.arg("token")!=token){web.send(403,"text/plain","Invalid token");return false;}return true;}
void redirect(const char* path){web.sendHeader("Location",path);web.send(303,"text/plain","");}
bool identity(){
 String part,sw;
 bool a=readExtended(2,part),b=readExtended(3,sw);
 report["ecu_part_hex"]=part;report["ecu_software_hex"]=sw;
 bool ok=a&&b&&part=="30344C3930363035364B47"&&sw=="36313638";
 report["identity_matches"]=ok;return ok;
}
void readProbe(const Probe& p){
 uint8_t bytes[256]={};size_t n=0;bool got=serviceDpfRead(p.did,bytes,n);
 char did[5];snprintf(did,sizeof(did),"%04X",p.did);
 String req=String("22")+did;log(req.c_str(),got,bytes,n);
 auto row=report["parameters"].createNestedObject(p.label);
 row["did"]=String(did);row["raw_hex"]=hex(bytes,n);row["experimental"]=true;row["candidate_value"]=nullptr;row["unit"]=p.unit;
 if(!got)row["status"]="no_response";
 else if(n>=3&&bytes[0]==0x7F&&bytes[1]==0x22){row["status"]="negative_response";row["nrc"]=bytes[2];}
 else if(n<3||bytes[0]!=0x62||bytes[1]!=(p.did>>8)||bytes[2]!=(p.did&255))row["status"]="unexpected_response";
 else{
  lastEcuReply=millis();row["payload_bytes"]=n-3;
  if(n!=3+p.width)row["status"]="unverified_width";
  else{uint32_t raw=0;for(size_t i=3;i<n;i++)raw=(raw<<8)|bytes[i];row["raw_unsigned"]=raw;row["raw_type"]=dpfcodec::type(p.did);int64_t decoded=0;
   if(!dpfcodec::decode(p.did,raw,p.width,decoded))row["status"]="sentinel_or_limit";
   else{row["raw_integer"]=decoded;row["status"]="candidate_only";row["candidate_value"]=decoded*p.scale;}}
 }
 if(!research)event(p.label,row);
}
void begin(bool isDpf){
 stopProfile();extEnabled=false;invalidate();
 vehicleScan=false;sensorCompare=false;research=false;dpf=isDpf;report.clear();dpfProbeIndex=0;started=millis();lastKeep=started;
 report["firmware"]="2.4.6";report["scope"]=isDpf?"engine_dpf_read_only":"engine_session_test";report["report_id"]=String(esp_random(),HEX)+"-"+String(esp_random(),HEX);report["requested_mode"]=isDpf?"default":"extended_test";report["started_uptime_ms"]=started;
 report["adaptation_enabled"]=false;report["security_access"]="not_configured";report.createNestedArray("journal");report.createNestedObject("parameters");
 if(isDpf&&!identity()){result="ECU identity mismatch or missing";report["status"]="identity_failed";return;}
 if(!stopped()){result="Fresh stationary check failed";report["status"]="conditions_failed";return;}
 if(!session(isDpf?1:3)){closeSession("requested session not confirmed");return;}
 if(isDpf)report["default_confirmed"]=true;
 started=millis();lastKeep=started;running=true;result=isDpf?"Default session accepted; reading DPF":"Extended session accepted";report["status"]="running";
}
void researchRead(uint16_t did){
 uint8_t p[256]={};size_t n=0;bool got=serviceIdentityRead(did,p,n);
 char key[5],request[7];snprintf(key,sizeof(key),"%04X",did);snprintf(request,sizeof(request),"22%04X",did);
 log(request,got,p,n);
 auto r=report["identification"].createNestedObject(String(key));r["did"]=String(key);r["raw_hex"]=hex(p,n);
 if(!got){r["status"]="no_response";return;}
 if(n>=3&&p[0]==0x7F&&p[1]==0x22){r["status"]="negative_response";r["nrc"]=p[2];return;}
 if(n<4||p[0]!=0x62||p[1]!=(did>>8)||p[2]!=(did&255)){r["status"]="unexpected_response";return;}
 lastEcuReply=millis();r["status"]="positive";r["payload_hex"]=hex(p+3,n-3);
 char ascii[254]={};
 if(identityAscii(p+3,n-3,ascii,sizeof(ascii))){r["ascii"]=String(ascii);}
 if(did==0xF19E){report["asam_dataset_reported"]=r["ascii"];report["asam_dataset_verified"]=r["ascii"].is<const char*>()&&!strcmp(ascii,"EV_ECM20TDI03004L906056KG");}
 if(did==0xF191)report["hardware_matches"]=!strcmp(ascii,"04L907445");
 if(did==0xF195)report["supplier_software_matches"]=!strcmp(ascii,"B0E02");
}
void beginResearch(){
 stopProfile();extEnabled=false;invalidate();
 vehicleScan=false;sensorCompare=false;research=true;dpf=false;report.clear();researchCursor=0;started=millis();
 report["firmware"]="2.4.6";report["scope"]="engine_adaptation_research";report["report_id"]=String(esp_random(),HEX)+"-"+String(esp_random(),HEX);
 report["started_uptime_ms"]=started;report["requested_mode"]="default";report["security_access"]="not_configured";report["adaptation_enabled"]=false;
 report["hardware_matches"]=false;report["supplier_software_matches"]=false;report["dataset_version_verified"]=false;report["write_channel_verified"]=false;report["ash_units_verified"]=false;report["asam_dataset_candidate"]="EV_ECM20TDI03004L906056KG";report["asam_dataset_verified"]=false;
 report.createNestedArray("journal");report.createNestedObject("identification");report.createNestedObject("parameters");
 if(!stopped()){result="Stationary check failed";report["status"]="conditions_failed";return;}
 if(!session(1)){closeSession("Default session not confirmed");return;}
 if(!identity()){closeSession("ECU identity mismatch or missing");return;}
 running=true;result="Reading identity and DPF baseline";report["status"]="running";
}
// Compare default and extended using the existing fixed read-only allowlist.
void compareRead(uint16_t did){
 uint8_t p[256]={};size_t n=0;bool got=readSensorResearch(did,p,n);
 char key[5],req[7];snprintf(key,sizeof(key),"%04X",did);snprintf(req,sizeof(req),"22%04X",did);log(req,got,p,n);
 auto r=report[comparePhase==0?"default_reads":"extended_reads"].createNestedObject(String(key));
 r["did"]=String(key);r["raw_hex"]=hex(p,n);r["mapping_verified"]=false;
 bool pos=got&&n>=4&&p[0]==0x62&&p[1]==(did>>8)&&p[2]==(did&255);
 bool neg=got&&n==3&&p[0]==0x7F&&p[1]==0x22;
 r["status"]=pos?"positive":neg?"negative":got?"unexpected_response":"no_response";
 if(neg)r["nrc"]=p[2];
 if(pos){r["payload_bytes"]=n-3;lastEcuReply=millis();}
}
void beginCompare(){
 stopProfile();extEnabled=false;invalidate();
 vehicleScan=false;sensorCompare=true;research=false;dpf=false;report.clear();
 compareCursor=0;comparePhase=0;started=millis();lastKeep=started;compareNext=started;
 report["firmware"]="2.4.6";report["scope"]="engine_sensor_session_comparison";report["report_id"]=String(esp_random(),HEX)+"-"+String(esp_random(),HEX);
 report["status"]="starting";report["default_confirmed"]=false;report["extended_confirmed"]=false;report["mapping_verified"]=false;report["adaptation_enabled"]=false;report["security_access"]="not_configured";report["stationary_rechecked_in_extended"]=false;
 report["started_uptime_ms"]=started;report.createNestedArray("journal");report.createNestedObject("default_reads");report.createNestedObject("extended_reads");
 if(!stopped()){report["status"]="conditions_failed";return;}
 if(!session(1)){closeSession("initial default unconfirmed");return;}
 if(!identity()){closeSession("identity failed");return;}
 running=true;report["status"]="running";result="Reading default session candidates";
}
bool comparePoll(uint32_t now){
 if(!allowed()||now-started>=30000){closeSession("comparison interrupted or timeout");return true;}
 if(comparePhase==1&&now-lastKeep>=KEEPALIVE_MS){if(!keep())closeSession("Tester Present failed");return true;}
 if(now-compareNext<400)return true;compareNext=now;
 if(comparePhase==0&&compareCursor>=COMPARE_COUNT){
  if(!stopped()){closeSession("stationary check before extended failed");return true;}
  if(!session(3)){closeSession("extended session rejected");return true;}
  report["extended_confirmed"]=true;comparePhase=1;compareCursor=0;lastKeep=millis();result="Reading extended session candidates";return true;
 }
 if(comparePhase==1&&compareCursor>=COMPARE_COUNT){closeSession("comparison_finished");return true;}
 if(comparePhase==0&&!stopped()){closeSession("stationary check failed");return true;}
 compareRead(compareDids[compareCursor++]);
 if(report.overflowed())closeSession("comparison buffer limit");
 return true;
}
void comparePage(){
 if(!auth())return;web.sendHeader("Cache-Control","no-store");
 String h="<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><style>body{font:16px system-ui;max-width:900px;margin:20px auto;padding:16px}pre{white-space:pre-wrap;overflow-wrap:anywhere}button{padding:10px}</style><a href='/'>Home</a><h1>UDS Session Comparison v2.4.6</h1><p>Park, parking brake applied, ignition on, engine OFF throughout. Eight fixed read candidates; no writes or security access. Standard OBD stationary check immediately before extended session; no OBD checks during extended. Do not start engine during test.</p>";
 h+="<form method='post' action='/sensor-session/start'><input type='hidden' name='token' value='"+token+"'><label><input type='checkbox' name='confirm' value='yes' required> Engine will remain OFF</label><p><button>Compare default and extended</button></p></form><form method='post' action='/sensor-session/stop'><input type='hidden' name='token' value='"+token+"'><button>Return to default</button></form><p><a href='/sensor-session/report.json' download='t6-sensor-session.json'>Download JSON</a> <button type='button' id='copyReport'>Copy JSON</button></p><p id='copyStatus'></p><pre id='sessionJson'>";
 String json;serializeJsonPretty(compareReport,json);h+=esc(json)+R"HTML(</pre><script>
document.getElementById('copyReport').onclick=async()=>{const p=document.getElementById('sessionJson'),s=document.getElementById('copyStatus');try{if(navigator.clipboard&&window.isSecureContext){await navigator.clipboard.writeText(p.textContent);}else{const t=document.createElement('textarea');t.value=p.textContent;document.body.append(t);t.select();const ok=document.execCommand('copy');t.remove();if(!ok)throw Error('copy denied');}s.textContent='Copied JSON';}catch(e){const r=document.createRange();r.selectNodeContents(p);const sel=window.getSelection();sel.removeAllRanges();sel.addRange(r);s.textContent='Report selected; use Ctrl+C / Cmd+C.';}};
</script>)HTML";if(running&&sensorCompare)h+="<script>setTimeout(()=>location.reload(),1500)</script>";web.send(200,"text/html; charset=utf-8",h);
}
// Read-only scan, no session transition. One target transaction per scheduler tick.
void finishVehicleScan(const char* status){
 running=false;report["status"]=status;report["completed_uptime_ms"]=millis();report["targets_completed"]=scanCursor;result=status;
 if(mqtt.connected()){
  StaticJsonDocument<512> d;d["firmware"]="2.4.6";d["report_id"]=report["report_id"];d["status"]=status;d["targets_completed"]=scanCursor;d["targets_total"]=scanLimit();d["responded"]=report["responded"];String j;serializeJson(d,j);mqtt.publish("vehicle/t6/diagnostics/vehicle_scan",j.c_str(),false);
 }
}
void beginVehicleScan(int selected=-1){
 scanSelected=selected;
 stopProfile();extEnabled=false;invalidate();
 vehicleScan=true;sensorCompare=false;research=false;dpf=false;report.clear();
 scanCursor=0;scanKind=0;started=millis();scanNext=started;
 report["schema"]="t6_vehicle_scan_v1";report["firmware"]="2.4.6";report["scope"]=scanSelected<0?"candidate_module_scan":"individual_module_scan";
 report["report_id"]=String(esp_random(),HEX)+"-"+String(esp_random(),HEX);
 report["started_uptime_ms"]=started;report["status"]="starting";report["responded"]=0;
 report["installation_list_verified"]=false;report["gateway_installation_list_status"]="not_implemented";report["session_transition_requested"]=false;report["write_enabled"]=false;
 report["targets_total"]=scanLimit();report["scan_status_mask"]=0x2F;report["initial_wait_ms"]=650;report["pending_wait_ms"]=5000;report["transaction_limit_ms"]=6500;report.createNestedArray("journal");report.createNestedArray("modules");
 if(!stopped()){finishVehicleScan("conditions_failed");return;}
 if(!identity()){finishVehicleScan("engine_identity_failed");return;}
 running=true;report["status"]="running";result="Scanning candidate modules";
}
bool vehicleScanPoll(uint32_t now){
 if(!allowed()||now-started>=150000){finishVehicleScan("interrupted_or_timeout");return true;}
 if(now-scanNext<400)return true;scanNext=now;
 if(scanCursor>=scanLimit()){finishVehicleScan("finished");return true;}
 // Fresh engine-off / zero speed check before every module transaction.
 // Avoid growing the legacy session journal for each check; log per transaction instead.
 if(!scanPhysicalStationary()){finishVehicleScan("stationary_check_failed");return true;}
 lastEcuReply=millis();
 size_t target=scanSelected<0?scanCursor:(size_t)scanSelected;
 const auto& t=scanTargets[target];
 JsonObject module;
 if(scanKind==0){
  module=report["modules"].createNestedObject();module["address"]=t.address;module["candidate_label"]=t.label;
  module["tx"]=t.tx;module["rx"]=t.rx;module["responded"]=false;module["identity_verified"]=false;module.createNestedObject("reads");
 }else module=report["modules"][scanCursor].as<JsonObject>();
 const char* keys[]={"F187","F189","19022F","F19E","F191","F18A"};
 const uint16_t dids[]={0xF187,0xF189,0,0xF19E,0xF191,0xF18A};
 uint8_t p[256]={};size_t n=0;ScanTransportInfo transport;uint32_t txStarted=millis();bool got=readVehicleScan(target,scanKind,p,n,transport);
 auto r=module["reads"].createNestedObject(keys[scanKind]);r["raw_hex"]=hex(p,n);r["uptime_ms"]=millis();r["stationary_ok"]=true;r["elapsed_ms"]=millis()-txStarted;r["pending_count"]=transport.pending;r["ignored_frames"]=transport.ignored;
 bool positive=got&&(scanKind==2?scanDtcLayout(p,n):scanIdentityLayout(p,n,dids[scanKind]));
 bool negative=got&&n==3&&p[0]==0x7F&&p[1]==(scanKind==2?0x19:0x22);
 r["status"]=positive?"positive":negative?"negative":transport.pending_timeout?"pending_timeout":transport.oversize?"response_too_large":got?"unexpected_response":"no_response";
 if(negative)r["nrc"]=p[2];
 if(positive||negative||transport.pending){if(!module["responded"].as<bool>()){module["responded"]=true;report["responded"]=report["responded"].as<unsigned>()+1;}}
 if(positive&&scanKind!=2){char ascii[254]={};if(identityAscii(p+3,n-3,ascii,sizeof(ascii)))r["ascii"]=String(ascii);}
 if(positive&&scanKind==2){
  r["status_availability_mask"]=p[2];r["requested_status_mask"]=0x2F;r["dtc_count"]=(n-3)/4;auto dtcs=r.createNestedArray("dtcs");unsigned evidence=0;
  for(size_t i=3;i<n;i+=4){auto d=dtcs.createNestedObject();uint8_t st=scanSupportedStatus(p[i+3],p[2]);d["dtc_hex"]=hex(p+i,3);d["status_byte"]=p[i+3];d["supported_status_bits"]=st;d["fault_evidence"]=scanFaultEvidence(p[i+3],p[2]);if(p[2]&8)d["confirmed"]=(st&8)!=0;else d["confirmed"]=nullptr;if(p[2]&4)d["pending"]=(st&4)!=0;else d["pending"]=nullptr;if(scanFaultEvidence(p[i+3],p[2]))evidence++;}r["fault_evidence_count"]=evidence;
 }
 if(report.overflowed()){finishVehicleScan("buffer_limit");return true;}
 if(transport.pending_timeout||++scanKind>=(scanSelected<0?4:6)){scanKind=0;scanCursor++;report["targets_completed"]=scanCursor;}
 return true;
}
void vehicleScanPage(){
 if(!auth())return;web.sendHeader("Cache-Control","no-store");
 String h="<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><style>body{font:16px system-ui;max-width:900px;margin:20px auto;padding:16px}pre{white-space:pre-wrap;overflow-wrap:anywhere}button{padding:10px}table{width:100%;border-collapse:collapse}td,th{padding:7px;text-align:left;border-bottom:1px solid #ddd}</style><a href='/'>Home</a><h1>Full Vehicle Scan v2.4.6</h1><p>25 candidate CAN links. Park, parking brake, ignition on, engine OFF. No session change, no clearing, no coding. No response is not proof of absence.</p>";
 h+="<form method='post' action='/vehicle-scan/start'><input type='hidden' name='token' value='"+token+"'><label><input type='checkbox' name='confirm' value='yes' required> Engine will remain OFF</label><p><select name=\'target\'><option value=\'all\'>All 25 candidate links</option><option value=\'01\'>01 Engine</option><option value=\'02\'>02 DSG</option><option value=\'03\'>03 ABS</option><option value=\'08\'>08 HVAC</option><option value=\'10\'>10 Parking aid</option><option value=\'13\'>13 ACC</option><option value=\'15\'>15 Airbag</option><option value=\'17\'>17 Instruments</option><option value=\'18\'>18 Heater</option><option value=\'55\'>55 Headlights</option></select> <button>Start vehicle scan</button></p></form><form method='post' action='/vehicle-scan/stop'><input type='hidden' name='token' value='"+token+"'><button>Stop scan</button></form><p><a href='/vehicle-scan/report.json' download='t6-vehicle-scan.json'>Download JSON</a></p>";
 h+="<p>Status: "+esc(scanResult)+"</p><table><tr><th>Address</th><th>Candidate module</th><th>Response</th><th>Fault evidence count</th></tr>";
 for(JsonObjectConst v:scanReport["modules"].as<JsonArrayConst>()){
  h+="<tr><td>"+esc(String(v["address"]|""))+"</td><td>"+esc(String(v["candidate_label"]|""))+"</td><td>"+String(v["responded"].as<bool>()?"received":"not yet / no response")+"</td><td>";
  auto count=v["reads"]["19022F"]["fault_evidence_count"];h+=count.isNull()?String("unknown"):String(count.as<unsigned>());h+="</td></tr>";
 }
 h+="</table><details><summary>RAW report</summary><pre id='scanJson'>";
 String json;serializeJsonPretty(scanReport,json);h+=esc(json)+R"HTML(</pre></details><button id="copyScan">Copy JSON</button><p id="copyStatus"></p><script>document.getElementById('copyScan').onclick=async()=>{const p=document.getElementById('scanJson'),s=document.getElementById('copyStatus');try{if(navigator.clipboard&&window.isSecureContext)await navigator.clipboard.writeText(p.textContent);else{const t=document.createElement('textarea');t.value=p.textContent;document.body.append(t);t.select();const ok=document.execCommand('copy');t.remove();if(!ok)throw Error('copy denied');}s.textContent='Copied JSON';}catch(e){p.parentElement.open=true;const r=document.createRange();r.selectNodeContents(p);const sel=window.getSelection();sel.removeAllRanges();sel.addRange(r);s.textContent='Selected; use Ctrl+C / Cmd+C.';}};</script>)HTML";
 if(running&&vehicleScan)h+="<script>setTimeout(()=>location.reload(),1500)</script>";web.send(200,"text/html; charset=utf-8",h);
}
// Client-local maintenance worksheet; no POST, no ECU operation, no flash storage.
void serviceWorksheet(){
 if(!auth())return;web.sendHeader("Cache-Control","no-store");
 web.send(200,"text/html; charset=utf-8",R"HTML(<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>DPF service worksheet</title><style>body{font:16px system-ui;max-width:900px;margin:20px auto;padding:16px;background:#eef2f6;color:#172335}section{background:white;padding:16px;border-radius:8px;margin:12px 0}label{display:block;margin:10px 0}input,textarea,select,button{font:inherit;padding:8px;max-width:100%;box-sizing:border-box}input[type=number]{width:160px}textarea{width:100%}pre{white-space:pre-wrap;overflow-wrap:anywhere}table{width:100%;border-collapse:collapse}td,th{text-align:left;padding:6px;border-bottom:1px solid #ddd}</style>
<a href="/">Home</a> | <a href="/adaptation-research">Adaptation research</a><h1>DPF Service Worksheet v2.4.6</h1>
<p>Offline maintenance record. Nothing on this page is transmitted to the vehicle. Enter actual measurements only. No value is recommended or authorized.</p>
<section><h2>Physical service</h2><label>Service date <input id="date" type="date"></label><label>Service type <select id="type"><option value="">Not specified</option><option value="cleaned">Removed and cleaned</option><option value="replaced">Replaced</option><option value="other">Other</option></select></label>
<label>Pressure before cleaning (mbar) <input id="beforePressure" type="number" step="any"></label><label>Pressure after cleaning (mbar) <input id="afterPressure" type="number" step="any"></label><label>Bench test flow and conditions <textarea id="conditions" maxlength="1000"></textarea></label>
<label>Engine off pressure (mbar) <input id="offPressure" type="number" step="any"></label><label>Warm idle pressure (mbar) <input id="idlePressure" type="number" step="any"></label><label>2500 RPM pressure (mbar) <input id="rpmPressure" type="number" step="any"></label>
<label>Measured residual ash (g), if available <input id="residual" type="number" min="0" step="any"></label><label>Proposed service ash (g), planning only <input id="target" type="number" min="0" step="any"></label><label>Measurement method / workshop evidence <textarea id="evidence" maxlength="2000"></textarea></label></section>
<section><h2>Diagnostic snapshots</h2><p>Select two exported research JSON files from this vehicle. Files stay in this browser. Matching ECU model is not proof of same physical vehicle.</p><label>Before / reference <input id="first" type="file" accept=".json,application/json"></label><label>After / follow-up <input id="second" type="file" accept=".json,application/json"></label><button id="compare">Compare local files</button><pre id="comparison">No comparison yet.</pre></section>
<section><h2>Adaptation readiness</h2><p>Dataset revision, channel, encoding, residual ash units and OEM authorization procedure not verified. ECU authorization and writing are unavailable.</p><button disabled>Authorize ECU</button> <button disabled>Write Ash Mass</button><p><button id="export">Export service worksheet JSON</button></p><pre id="message"></pre><p>Export before closing this page. No browser or ECU persistence is used.</p></section>
<script>
const el=id=>document.getElementById(id);
let comparison=null;
const keys=['ash_candidate','soot_calculated_candidate','soot_measured_candidate','distance_since_regen_candidate','time_since_regen_candidate','fuel_since_regen_candidate','regen_duration_candidate','odometer_candidate'];
function validate(d){
 if(!d||d.scope!=='engine_adaptation_research'||d.status!=='Research read finished'||d.default_confirmed!==true||d.identity_matches!==true||d.asam_dataset_verified!==true||d.hardware_matches!==true||d.supplier_software_matches!==true||d.asam_dataset_reported!=='EV_ECM20TDI03004L906056KG'||d.ecu_part_hex!=='30344C3930363035364B47'||d.ecu_software_hex!=='36313638'||d.journal_truncated||!d.parameters||typeof d.report_id!=='string')throw Error('Incomplete or incompatible research report');
 return d;
}
async function load(id){const file=el(id).files[0];if(!file||file.size>262144)throw Error('Select JSON file under 256 KiB');return validate(JSON.parse(await file.text()));}
function snapshot(d){return {report_id:d.report_id,firmware:d.firmware,parameters:d.parameters};}
function comparable(a,b){return a&&b&&a.status==='candidate_only'&&b.status==='candidate_only'&&a.did===b.did&&a.unit===b.unit&&a.payload_bytes===b.payload_bytes&&(a.did!=='208C'||(a.raw_type==='int16_be_candidate'&&b.raw_type===a.raw_type))&&Number.isFinite(a.candidate_value)&&Number.isFinite(b.candidate_value);}
for(const id of ['first','second'])el(id).onchange=()=>{comparison=null;el('comparison').textContent='Files changed; run comparison again.';};
el('compare').onclick=async()=>{comparison=null;try{const a=await load('first'),b=await load('second');if(a.report_id===b.report_id)throw Error('Select different reports');const rows=keys.map(k=>{const x=a.parameters[k],y=b.parameters[k];return {parameter:k,before:x||null,after:y||null,delta:comparable(x,y)?y.candidate_value-x.candidate_value:null};});comparison={before:snapshot(a),after:snapshot(b),rows,experimental:true,same_vehicle_user_responsibility:true};el('comparison').textContent=rows.map(r=>r.parameter+': '+(r.before?.candidate_value??'unavailable')+' -> '+(r.after?.candidate_value??'unavailable')+'; delta '+(r.delta===null?'not comparable':r.delta.toFixed(3))).join('\n');}catch(e){el('comparison').textContent=e.message;}};
function number(id){const s=el(id).value;if(s==='')return null;const n=Number(s);if(!Number.isFinite(n)||!el(id).checkValidity())throw Error('Invalid measurement: '+id);return n;}
el('export').onclick=()=>{try{const d={schema:'t6_dpf_service_worksheet_v1',firmware:'2.4.6',exported_at_utc:new Date().toISOString(),service_date:el('date').value||null,service_type:el('type').value||null,measurements_user_supplied:{bench_before_mbar:number('beforePressure'),bench_after_mbar:number('afterPressure'),bench_conditions:el('conditions').value,engine_off_mbar:number('offPressure'),warm_idle_mbar:number('idlePressure'),rpm_2500_mbar:number('rpmPressure'),residual_ash_g:number('residual'),proposed_ash_g:number('target'),evidence:el('evidence').value},comparison,adaptation_performed:false,authorization_configured:false,write_channel_verified:false};const url=URL.createObjectURL(new Blob([JSON.stringify(d,null,2)],{type:'application/json'}));const a=document.createElement('a');a.href=url;a.download='t6-dpf-service-worksheet.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);el('message').textContent='Worksheet export requested. No ECU action.';}catch(e){el('message').textContent=e.message;}};
</script>)HTML");
}
// Read-only evidence manifest for an offline diagnostic database.
void evidenceJson(){
 if(!auth())return;
 web.sendHeader("Cache-Control","no-store");
 DynamicJsonDocument d(8192);
 d["schema"]="t6_diagnostic_evidence_v1";d["firmware"]="2.4.6";
 d["source"]="cached research report; no live query";
 d["report_id"]=researchReport["report_id"];d["report_status"]=researchReport["status"];
 d["default_confirmed"]=researchReport["default_confirmed"];
 d["identity_matches"]=researchReport["identity_matches"];
 d["asam_dataset_verified"]=researchReport["asam_dataset_verified"];
 d["hardware_matches"]=researchReport["hardware_matches"];
 d["supplier_software_matches"]=researchReport["supplier_software_matches"];
 d["dataset_revision_verified"]=false;d["adaptation_enabled"]=false;
 d["write_channel_verified"]=false;d["authorization_configured"]=false;
 d["identification"].set(researchReport["identification"]);
 auto entries=d.createNestedArray("read_candidates");
 for(const auto& p:probes){
  auto r=entries.createNestedObject();char did[5];snprintf(did,sizeof(did),"%04X",p.did);
  r["did"]=String(did);r["label"]=p.label;r["expected_width"]=p.width;r["candidate_scale"]=p.scale;r["candidate_unit"]=p.unit;
  r["mapping_verified"]=false;r["write_verified"]=false;
  r["observation"].set(researchReport["parameters"][p.label]);
 }
 if(d.overflowed()){web.send(500,"text/plain","Evidence exceeds buffer");return;}
 web.sendHeader("Content-Disposition","attachment; filename=t6-diagnostic-evidence.json");
 String json;serializeJsonPretty(d,json);web.send(200,"application/json",json);
}
void evidencePage(){
 if(!auth())return;web.sendHeader("Cache-Control","no-store");
 String h="<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><style>body{font:16px system-ui;max-width:900px;margin:20px auto;padding:16px;background:#eef2f6;color:#172335}section{background:white;padding:16px;border-radius:8px;margin:12px 0}table{width:100%;border-collapse:collapse}td,th{padding:8px;text-align:left;border-bottom:1px solid #ddd}</style><a href='/'>Home</a> | <a href='/adaptation-research'>Research</a><h1>Diagnostic Evidence v2.4.6</h1>";
 h+="<section><p>Cached report: "+esc(String(researchReport["report_id"]|"None"))+"; status: "+esc(String(researchReport["status"]|"Not tested"))+"</p><p>ASAM: "+esc(String(researchReport["asam_dataset_reported"]|"Unavailable"))+"</p><p>Read-only evidence. No database or authorization is loaded into ECU. No new CAN request.</p><a href='/diagnostic-evidence/report.json'>Export diagnostic evidence JSON</a></section>";
 h+="<section><h2>Read candidates</h2><table><tr><th>DID</th><th>Label</th><th>Raw observation</th></tr>";
 for(const auto& p:probes){char did[5];snprintf(did,sizeof(did),"%04X",p.did);h+="<tr><td>"+String(did)+"</td><td>"+esc(String(p.label))+"</td><td>"+esc(String(researchReport["parameters"][p.label]["raw_hex"]|"Not observed"))+"</td></tr>";}
 h+="</table><p>All mappings are experimental. Dataset revision, adaptation channel, encoding and authorization remain unverified.</p></section>";
 web.send(200,"text/html; charset=utf-8",h);
}
void researchPage(){
 if(!auth())return;web.sendHeader("Cache-Control","no-store");
 String h="<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><style>body{font:16px system-ui;max-width:900px;margin:20px auto;padding:16px;background:#eef2f6;color:#172335}section{background:white;padding:16px;border-radius:8px;margin:12px 0}button{padding:10px}pre{white-space:pre-wrap;overflow-wrap:anywhere}</style><a href='/'>Home</a> | <a href='/dpf-service'>DPF service</a> | <a href='/dpf-worksheet'>Service worksheet</a><h1>Adaptation Research v2.4.6</h1>";
 h+="<section><b>"+esc(researchResult)+"</b><p>Park, parking brake, ignition on, engine off. Read-only research. No security access request or write.</p><form method='post' action='/adaptation-research/read'><input type='hidden' name='token' value='"+token+"'><button "+String(running?"disabled":"")+">Read ECU identity and DPF baseline</button></form></section>";
 h+="<section><h2>Authorization and adaptation</h2><p>Security Access: not configured (actual ECU lock state unknown).</p><p>IDE07903: address, encoding, conditions and authorization not verified.</p><button disabled>Authorize</button> <button disabled>Write Ash Mass</button><p>406C is a read candidate only. No reset or regeneration.</p></section>";
 h+="<section><h2>ECU identity verification</h2><p>ASAM: "+esc(String(researchReport["asam_dataset_reported"]|"Unavailable"))+"; match: "+String(researchReport["asam_dataset_verified"].as<bool>()?"yes":"no")+"; hardware: "+String(researchReport["hardware_matches"].as<bool>()?"match":"unverified")+"; supplier software: "+String(researchReport["supplier_software_matches"].as<bool>()?"match":"unverified")+"</p><p>Dataset revision and service procedure not verified.</p></section><section><h2>Original Ash candidate</h2>";
 auto ash=researchReport["parameters"]["ash_candidate"].as<JsonObjectConst>();
 if(ash.isNull())h+="Not available";
 else h+="Raw: "+esc(String(ash["raw_hex"]|""))+"; candidate: "+(ash["candidate_value"].isNull()?String("Unavailable"):String(ash["candidate_value"].as<float>(),3)+" g");
 h+="<p><a href='/adaptation-research/report.json'>Export research JSON</a></p></section><section><h2>DPF baseline</h2><table><tr><th>Parameter</th><th>Raw</th><th>Candidate</th></tr>";
 for(JsonPairConst item:researchReport["parameters"].as<JsonObjectConst>()){auto r=item.value().as<JsonObjectConst>();h+="<tr><td>"+esc(String(item.key().c_str()))+"</td><td>"+esc(String(r["raw_hex"]|""))+"</td><td>"+(r["candidate_value"].isNull()?String("Unavailable"):String(r["candidate_value"].as<float>(),3)+" "+esc(String(r["unit"]|"")))+"</td></tr>";}h+="</table></section>";
 String json;serializeJsonPretty(researchReport,json);h+="<details><summary>Identification and diagnostic journal</summary><pre>"+esc(json)+"</pre></details>";
 if(running)h+="<script>setTimeout(()=>location.reload(),1500)</script>";
 web.send(200,"text/html; charset=utf-8",h);
}
void page(bool isDpf){
 if(!auth())return;web.sendHeader("Cache-Control","no-store");
 String h=R"HTML(<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><style>body{font:16px system-ui;max-width:860px;margin:20px auto;padding:16px;background:#eef2f6;color:#172335}section,table{background:white;padding:12px;border-radius:8px}td,th{padding:8px;text-align:left;border-bottom:1px solid #ddd}button{padding:12px;margin:5px}pre{white-space:pre-wrap;overflow-wrap:anywhere}table{width:100%;border-collapse:collapse}.warning{color:#925000}</style><a href="/">Back</a> | <a href="/service-session">Session</a> | <a href="/dpf-service">DPF</a>)HTML";
 h+=isDpf?"<h1>DPF Service Manager v2.4.6</h1>":"<h1>Diagnostic Session Manager v2.4.6</h1>";
 DynamicJsonDocument& view=isDpf?dpfReport:sessionReport;
 String viewResult=isDpf?dpfResult:sessionResult;
 h+="<section><b>"+esc(viewResult)+"</b><p>Engine only. Park, parking brake, ignition on, engine off. Security Access not configured. No adaptation writes.</p>";
 if(running)h+="<p>Elapsed: "+String((millis()-started)/1000)+" s</p>";
 String base=isDpf?"/dpf-service":"/service-session";
 h+="<form method='post' action='"+base+"/test'><input type='hidden' name='token' value='"+token+"'><button "+String(running?"disabled":"")+">"+String(isDpf?"Read DPF — Default Session":"Test extended session")+"</button></form>";
 if(running)h+="<form method='post' action='/dpf-service/stop'><input type='hidden' name='token' value='"+token+"'><button>Return to default</button></form>";
 h+="</section>";
 if(isDpf){
  h+="<p class='warning'>DID labels, widths and formulas are experimental. 406C is not a verified adaptation channel. No ash reset or write.</p><table><tr><th>Parameter</th><th>Raw</th><th>Candidate</th><th>Status</th></tr>";
  for(JsonPairConst item:view["parameters"].as<JsonObjectConst>()){
   auto r=item.value().as<JsonObjectConst>();String val=r["candidate_value"].isNull()?"Unavailable":String(r["candidate_value"].as<float>(),3)+" "+String(r["unit"]|"");
   h+="<tr><td>"+esc(String(item.key().c_str()))+"</td><td>"+esc(String(r["raw_hex"]|""))+"</td><td>"+esc(val)+"</td><td>"+esc(String(r["status"]|""))+"</td></tr>";
  }
  h+="</table><p><a href='/dpf-service/report.json'>Export JSON / raw backup</a></p>";
 }
 if(!isDpf)h+="<p><a href='/service-session/report.json'>Export session JSON</a></p>";
 String json;serializeJsonPretty(view,json);h+="<details><summary>Diagnostic journal</summary><pre>"+esc(json)+"</pre></details>";
 if(running)h+="<script>setTimeout(()=>location.reload(),1500)</script>";
 h+="<p><a href='/dpf-monitor'>DPF monitoring</a></p>";
 web.send(200,"text/html; charset=utf-8",h);
}
}
bool sessionBusy(){return running;}
void sessionCancel(){
 if(running&&vehicleScan){finishVehicleScan("interrupted");return;}
 if(running){running=false;report["status"]="interrupted";report["default_confirmed"]=false;result="Interrupted; ECU session state unknown";autoAttempted=true;}
}
bool sessionPoll(uint32_t now){
 if(!running)return false;
 if(vehicleScan)return vehicleScanPoll(now);
 if(sensorCompare)return comparePoll(now);
 if(!allowed()||now-started>=LIMIT_MS){closeSession("session timeout or connection loss");return true;}
 if(!dpf&&!research&&now-started>=3000){closeSession("Extended session accepted");return true;}
 if(!dpf&&!research&&now-lastKeep>=KEEPALIVE_MS){if(!keep())closeSession("Tester Present failed");return true;}
 if(research){
  constexpr size_t N=sizeof(identityDids)/sizeof(identityDids[0]);
  if(researchCursor>=N+COUNT){closeSession("Research read finished");return true;}
  if(!stopped()){closeSession("Stationary check failed");return true;}
  if(researchCursor==3&&(!report["asam_dataset_verified"].as<bool>()||!report["hardware_matches"].as<bool>()||!report["supplier_software_matches"].as<bool>())){closeSession("Extended identity mismatch or incomplete");return true;}
  if(researchCursor<N)researchRead(identityDids[researchCursor]);else readProbe(probes[researchCursor-N]);
  researchCursor++;return true;
 }
 if(dpf){
  if(dpfProbeIndex>=COUNT){closeSession("DPF read finished");return true;}
  if(!stopped()){closeSession("Stationary check failed");return true;}
  readProbe(probes[dpfProbeIndex++]);
 }
 return true;
}
void sessionRoutes(){
 web.on("/vehicle-scan",HTTP_GET,vehicleScanPage);
 web.on("/vehicle-scan/start",HTTP_POST,[](){if(!postAuth())return;if(web.arg("confirm")!="yes"||running||advancedBusy()||!allowed()){web.send(409,"text/plain","Active stationary ECU required");return;}int selected=-1;String target=web.arg("target");if(target.length()&&target!="all"){for(size_t i:knownScanTargets){if(target==scanTargets[i].address)selected=i;}if(selected<0){web.send(400,"text/plain","Unknown target");return;}}beginVehicleScan(selected);redirect("/vehicle-scan");});
 web.on("/vehicle-scan/stop",HTTP_POST,[](){if(!postAuth())return;if(running&&vehicleScan)finishVehicleScan("manual_stop");redirect("/vehicle-scan");});
 web.on("/vehicle-scan/report.json",HTTP_GET,[](){if(!auth())return;web.sendHeader("Cache-Control","no-store");web.sendHeader("Content-Disposition","attachment; filename=t6-vehicle-scan.json");String json;serializeJsonPretty(scanReport,json);web.send(200,"application/json",json);});
 web.on("/sensor-session",HTTP_GET,comparePage);
 web.on("/sensor-session/start",HTTP_POST,[](){if(!postAuth())return;if(web.arg("confirm")!="yes"||running||advancedBusy()||!allowed()){web.send(409,"text/plain","Stationary active ECU and engine-off confirmation required");return;}beginCompare();redirect("/sensor-session");});
 web.on("/sensor-session/stop",HTTP_POST,[](){if(!postAuth())return;if(running&&sensorCompare)closeSession("manual stop");redirect("/sensor-session");});
 web.on("/sensor-session/report.json",HTTP_GET,[](){if(!auth())return;web.sendHeader("Cache-Control","no-store");web.sendHeader("Content-Disposition","attachment; filename=t6-sensor-session.json");String json;serializeJsonPretty(compareReport,json);web.send(200,"application/json",json);});
 web.on("/diagnostic-evidence",HTTP_GET,evidencePage);
 web.on("/diagnostic-evidence/report.json",HTTP_GET,evidenceJson);
 web.on("/dpf-worksheet",HTTP_GET,serviceWorksheet);
 web.on("/adaptation-research",HTTP_GET,researchPage);
 web.on("/adaptation-research/read",HTTP_POST,[](){if(!postAuth())return;if(running||advancedBusy()||!allowed()){String why="Unavailable:";if(running)why+=" service busy;";if(advancedBusy())why+=" advanced busy;";if(!active)why+=" diagnostics inactive;";if(!canOK)why+=" CAN unavailable;";if(scanning)why+=" PID discovery;";if(updating||rebootPending)why+=" update/reboot;";if(paused)why+=" paused;";if(!mqtt.connected())why+=" MQTT disconnected;";if(WiFi.status()!=WL_CONNECTED)why+=" WiFi disconnected;";web.send(409,"text/plain",why);return;}beginResearch();redirect("/adaptation-research");});
 web.on("/adaptation-research/report.json",HTTP_GET,[](){if(!auth())return;web.sendHeader("Cache-Control","no-store");web.sendHeader("Content-Disposition","attachment; filename=t6-adaptation-research.json");String json;serializeJsonPretty(researchReport,json);web.send(200,"application/json",json);});
 web.on("/service-session",HTTP_GET,[](){page(false);});
 web.on("/dpf-service",HTTP_GET,[](){page(true);});
 web.on("/dpf-service/report.json",HTTP_GET,[](){if(!auth())return;web.sendHeader("Cache-Control","no-store");web.sendHeader("Content-Disposition","attachment; filename=t6-dpf-service.json");String json;serializeJsonPretty(dpfReport,json);web.send(200,"application/json",json);});
 web.on("/service-session/report.json",HTTP_GET,[](){if(!auth())return;web.sendHeader("Cache-Control","no-store");web.sendHeader("Content-Disposition","attachment; filename=t6-session.json");String json;serializeJsonPretty(sessionReport,json);web.send(200,"application/json",json);});
 web.on("/service-session/test",HTTP_POST,[](){if(!postAuth())return;if(running||advancedBusy()||!allowed()){web.send(409,"text/plain","Stationary active ECU required");return;}begin(false);redirect("/service-session");});
 web.on("/dpf-service/test",HTTP_POST,[](){if(!postAuth())return;if(running||advancedBusy()||!allowed()){web.send(409,"text/plain","Stationary active ECU required");return;}begin(true);redirect("/dpf-service");});
 web.on("/dpf-service/stop",HTTP_POST,[](){if(!postAuth())return;if(running){if(vehicleScan)finishVehicleScan("manual_stop");else closeSession("Manual stop");}redirect("/dpf-service");});
}
