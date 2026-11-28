#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebServer.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <esp_system.h>
#include "config.h"
#include "obd.h"
#include "advanced_diagnostics.h"
#include "diagnostic_codec.h"
#include "session_manager.h"

extern WebServer web;
extern PubSubClient mqtt;
extern String token;
extern bool active,canOK,scanning,updating,rebootPending,paused,extEnabled,extValid[5];
extern uint32_t lastEcuReply;
extern bool otaAuth();
extern void stopProfile();
extern void invalidate();

namespace {
constexpr uint32_t REPORT_LIFETIME_MS=120000, JOB_LIMIT_MS=60000;
DynamicJsonDocument report(16384);
String reportId;
bool busy=false,verifying=false,backupIssued=false,clearConsumed=true,sessionValid=false;
uint8_t step=0;
uint32_t jobStarted=0,completedAt=0,bitmap[3]={};
bool mapKnown[3]={},frameKnown=false,hasFrame=false,freezeComplete=false;
struct FreezePid {uint8_t pid,bytes;const char* name;const char* unit;float scale,offset;};
constexpr FreezePid freezePids[]={
 {0x04,1,"load","%",100.0f/255,0},{0x05,1,"coolant","C",1,-40},
 {0x0B,1,"intake_pressure","kPa",1,0},{0x0C,2,"rpm","rpm",0.25f,0},
 {0x0D,1,"speed","km/h",1,0},{0x0F,1,"intake_temperature","C",1,-40},
 {0x10,2,"maf","g/s",0.01f,0},{0x11,1,"throttle","%",100.0f/255,0},
 {0x1F,2,"engine_runtime","s",1,0},{0x33,1,"barometric_pressure","kPa",1,0},
 {0x42,2,"ecu_voltage","V",0.001f,0},{0x46,1,"ambient_temperature","C",1,-40},
 {0x5C,1,"oil_temperature","C",1,-40}};
constexpr size_t FREEZE_COUNT=sizeof(freezePids)/sizeof(freezePids[0]);
const char* mapNames[]={"freeze_map_00","freeze_map_20","freeze_map_40"};
bool allowed(){
 return !sessionBusy()&&active&&canOK&&!scanning&&!updating&&!rebootPending&&!paused&&mqtt.connected()&&WiFi.status()==WL_CONNECTED;
}
bool authenticated(){
 if(otaAuth())return true;web.requestAuthentication();return false;
}
bool postAuth(){
 if(!authenticated())return false;
 if(web.arg("token")!=token){web.send(403,"text/plain","Invalid request token");return false;}
 return true;
}
void noCache(){web.sendHeader("Cache-Control","no-store");web.sendHeader("X-Content-Type-Options","nosniff");}
void redirectDiag(){web.sendHeader("Location","/diagnostics");web.send(303,"text/plain","");}
String hex(const uint8_t* p,size_t n){
 String h;h.reserve(n*2);const char* digits="0123456789ABCDEF";
 for(size_t i=0;i<n;i++){h+=digits[p[i]>>4];h+=digits[p[i]&15];}return h;
}
String escaped(const String& s){
 String o;for(size_t i=0;i<s.length();i++){char c=s[i];if(c=='&')o+="&amp;";else if(c=='<')o+="&lt;";else if(c=='>')o+="&gt;";else o+=c;}return o;
}
const char* phase(){return verifying?"after":"before";}
JsonObject phaseRoot(){return report[phase()].as<JsonObject>();}
const char* topicFor(const char* section){
 if(!strcmp(section,"stored"))return "dtc/stored";
 if(!strcmp(section,"pending"))return "dtc/pending";
 if(!strcmp(section,"permanent"))return "dtc/permanent";
 if(!strncmp(section,"freeze_",7))return "freeze_frame";
 if(!strcmp(section,"readiness"))return "readiness";
 if(!strcmp(section,"clear_result"))return "clear_result";
 return "report_state";
}
void emit(const char* section,const char* stage,JsonObjectConst row){
 if(!mqtt.connected())return;
 DynamicJsonDocument d(4096);
 d["firmware"]="2.3.14";d["report_id"]=reportId;d["phase"]=String(stage);d["section"]=String(section);d["uptime_ms"]=millis();d["data"].set(row);
 if(d.overflowed()||measureJson(d)>1880){
  d["data"].clear();d["data"]["status"]="web_export_required";
 }
 String payload;serializeJson(d,payload);
 String topic=String("vehicle/t6/diagnostics/")+topicFor(section);
 if(!mqtt.publish(topic.c_str(),payload.c_str(),false))Serial.println("Advanced diagnostic MQTT event not delivered");
}
void stateEvent(const char* state){
 StaticJsonDocument<256> d;d["status"]=state;d["freeze_complete"]=freezeComplete;d["scope"]="engine_obd";
 emit("report_state",phase(),d.as<JsonObjectConst>());
}
bool request(uint8_t service,uint8_t pid,uint8_t* p,size_t& n){
 if(!allowed())return false;
 bool ok=readAdvancedObd(service,pid,p,n);
 if(ok&&n&&(p[0]==service+0x40||(n>=3&&p[0]==0x7F&&p[1]==service)))lastEcuReply=millis();
 return ok;
}
bool live(uint8_t pid,uint8_t bytes,uint32_t& v){
 uint8_t p[256];size_t n=0;
 return request(1,pid,p,n)&&diagcodec::value(p,n,1,pid,bytes,v);
}
// Direct, fresh engine ECU responses; no cached telemetry is accepted for a write.
bool stationary(bool checkVoltage){
 uint32_t rpm=0,speed=0,voltage=0;
 if(!live(0x0C,2,rpm)||rpm!=0||!live(0x0D,1,speed)||speed!=0)return false;
 return !checkVoltage||(live(0x42,2,voltage)&&voltage>=11800&&voltage<=15500);
}
bool reply(JsonObject row,uint8_t service,uint8_t pid,uint8_t* p,size_t& n){
 if(!request(service,pid,p,n)){row["status"]="no_response";return false;}
 row["raw_hex"]=hex(p,n);
 if(n>=3&&p[0]==0x7F&&p[1]==service){row["status"]="negative_response";row["nrc"]=p[2];row["nrc_text"]=p[2]==0x11?"Service not supported":p[2]==0x12?"Subfunction not supported":p[2]==0x22?"Conditions not correct":p[2]==0x31?"Request out of range":p[2]==0x33?"Security access denied":p[2]==0x78?"Response pending":"Other negative response";return false;}
 if(!n||p[0]!=service+0x40){row["status"]="unexpected_response";return false;}
 row["status"]="ok";return true;
}
void readCodes(const char* name,uint8_t service){
 JsonObject row=phaseRoot().createNestedObject(name);uint8_t p[256],count=0;size_t n=0;
 if(reply(row,service,0,p,n)){
  if(!diagcodec::dtcs(p,n,service,count))row["status"]="malformed_response";
  else{auto a=row.createNestedArray("codes");row["count"]=count;
   for(size_t i=0;i<count;i++){char code[6];diagcodec::code((uint16_t(p[2+i*2])<<8)|p[3+i*2],code);a.add(String(code));}}
 }
 emit(name,phase(),row);
}
void monitor(JsonArray a,const char* name,bool available,bool incomplete){
 auto m=a.createNestedObject();m["name"]=String(name);m["supported"]=available;
 if(available)m["complete"]=!incomplete;else m["complete"]=nullptr;
}
void readReadiness(){
 auto row=phaseRoot().createNestedObject("readiness");uint8_t p[256];size_t n=0;uint32_t raw=0;
 if(reply(row,1,1,p,n)){
  if(!diagcodec::value(p,n,1,1,4,raw))row["status"]="malformed_response";
  else{
   uint8_t a=p[2],b=p[3],c=p[4],d=p[5];bool diesel=b&8;
   row["mil"]=bool(a&128);row["dtc_count"]=a&127;row["ignition_type"]=diesel?"compression":"spark";
   JsonArray m=row.createNestedArray("monitors");
   const char* common[]={"misfire","fuel_system","components"};
   for(uint8_t i=0;i<3;i++)monitor(m,common[i],b&(1u<<i),b&(1u<<(i+4)));
   const char* dieselNames[]={"nmhc_catalyst","nox_scr",nullptr,"boost_pressure",nullptr,"exhaust_gas_sensor","pm_filter","egr_vvt"};
   const char* sparkNames[]={"catalyst","heated_catalyst","evap","secondary_air","ac_refrigerant","oxygen_sensor","oxygen_sensor_heater","egr_vvt"};
   for(uint8_t i=0;i<8;i++){const char* name=diesel?dieselNames[i]:sparkNames[i];if(name)monitor(m,name,c&(1u<<i),d&(1u<<i));}
  }
 }
 emit("readiness",phase(),row);
}
void readTrigger(){
 auto row=phaseRoot().createNestedObject("freeze_trigger");row["frame"]=0;
 uint8_t p[256];size_t n=0;uint32_t raw=0;
 if(reply(row,2,2,p,n)){
  if(!diagcodec::value(p,n,2,2,2,raw))row["status"]="malformed_response";
  else{row["has_frame"]=raw!=0;if(raw){char c[6];diagcodec::code(raw,c);row["dtc"]=String(c);}else row["dtc"]=nullptr;
   if(!verifying){frameKnown=true;hasFrame=raw!=0;freezeComplete=true;}}
 }
 emit("freeze_trigger",phase(),row);
}
void readBitmap(uint8_t page){
 auto row=phaseRoot().createNestedObject(mapNames[page]);uint8_t base=page*32;
 row["pid"]=base;row["frame"]=0;
 if(!frameKnown)row["status"]="frame_unknown";
 else if(!hasFrame)row["status"]="no_frame";
 else if(page&&mapKnown[page-1]&&!(bitmap[page-1]&1)){row["status"]="not_advertised";mapKnown[page]=true;bitmap[page]=0;}
 else if(page&&!mapKnown[page-1]){row["status"]="support_unknown";freezeComplete=false;}
 else{
  uint8_t p[256];size_t n=0;uint32_t raw=0;
  if(reply(row,2,base,p,n)&&diagcodec::value(p,n,2,base,4,raw)){row["bitmap"]=raw;bitmap[page]=raw;mapKnown[page]=true;}
  else{if(!strcmp(row["status"]|"","ok"))row["status"]="malformed_response";freezeComplete=false;}
 }
 emit(mapNames[page],phase(),row);
}
void readFreeze(const FreezePid& f){
 String section=String("freeze_")+f.name;auto row=phaseRoot().createNestedObject(section);
 row["pid"]=f.pid;row["frame"]=0;row["unit"]=f.unit;
 uint8_t page=(f.pid-1)/32;
 if(!frameKnown)row["status"]="frame_unknown";
 else if(!hasFrame)row["status"]="no_frame";
 else if(!mapKnown[page]){row["status"]="support_unknown";freezeComplete=false;}
 else if(!diagcodec::advertised(bitmap[page],page*32,f.pid))row["status"]="not_advertised";
 else{
  uint8_t p[256];size_t n=0;uint32_t raw=0;
  if(reply(row,2,f.pid,p,n)&&diagcodec::value(p,n,2,f.pid,f.bytes,raw)){row["value"]=raw*f.scale+f.offset;}
  else{if(!strcmp(row["status"]|"","ok"))row["status"]="malformed_response";freezeComplete=false;}
 }
 emit(section.c_str(),phase(),row);
}
bool good(JsonObjectConst root,const char* name){return !strcmp(root[name]["status"]|"","ok");}
bool backupReady(){
 JsonObjectConst root=report["before"].as<JsonObjectConst>();
 return !busy&&sessionValid&&!clearConsumed&&!report.overflowed()&&
  !strcmp(report["state"]|"","complete")&&millis()-completedAt<REPORT_LIFETIME_MS&&
  good(root,"stored")&&good(root,"readiness")&&frameKnown&&freezeComplete;
}
void finish(){
 if(verifying){
  JsonObjectConst after=report["after"].as<JsonObjectConst>();
  auto c=report["clear"].as<JsonObject>();
  c["verification"]=!report.overflowed()&&good(after,"stored")&&good(after,"readiness")?"complete_core":"incomplete";
  if(good(after,"stored"))c["stored_remaining"]=after["stored"]["count"].as<unsigned>();
  if(good(after,"pending"))c["pending_remaining"]=after["pending"]["count"].as<unsigned>();
  if(good(after,"permanent"))c["permanent_remaining"]=after["permanent"]["count"].as<unsigned>();
  emit("clear_result","after",c);stateEvent("complete");
 }else{
  completedAt=millis();report["completed_uptime_ms"]=completedAt;
  report["freeze_selected_pids_complete"]=freezeComplete;
  report["state"]=report.overflowed()?"overflow":"complete";
  stateEvent(report.overflowed()?"overflow":"complete");
 }
 busy=false;verifying=false;
}
bool stillSameStored(){
 uint8_t p[256],count=0;size_t n=0;
 if(!request(3,0,p,n)||!diagcodec::dtcs(p,n,3,count))return false;
 const char* previous=report["before"]["stored"]["raw_hex"]|"";
 return hex(p,n)==previous;
}
String csvQuote(String s){s.replace("\"","\"\"");return String("\"")+s+"\"";}
String csv(){
 String out="report_id,phase,section,payload_json\r\n";
 for(const char* stage: {"before","after"}){
  for(JsonPairConst item:report[stage].as<JsonObjectConst>()){
   String p;serializeJson(item.value(),p);out+=csvQuote(reportId)+","+csvQuote(stage)+","+csvQuote(item.key().c_str())+","+csvQuote(p)+"\r\n";
  }
 }
 if(!report["clear"].isNull()){String p;serializeJson(report["clear"],p);out+=csvQuote(reportId)+",clear,clear_result,"+csvQuote(p)+"\r\n";}
 return out;
}
String summaryHtml(){
 String h;
 for(const char* stage: {"before","after"}){
  JsonObjectConst root=report[stage].as<JsonObjectConst>();if(root.isNull())continue;
  h+="<h2>"+String(stage)+"</h2><table border='1' cellpadding='6'><tr><th>Section</th><th>Status</th><th>Result</th></tr>";
  for(JsonPairConst item:root){
   String name=item.key().c_str();JsonObjectConst r=item.value().as<JsonObjectConst>();
   if(name.startsWith("freeze_map"))continue;
   String value;
   if(r["codes"].is<JsonArrayConst>()){for(JsonVariantConst code:r["codes"].as<JsonArrayConst>()){String c=code.as<String>();if(value.length())value+=", ";value+=c;if(c=="P0674")value+=" (Cylinder 4 glow plug circuit)";}if(!value.length())value="No codes";}
   else if(!r["value"].isNull())value=String(r["value"].as<float>(),3)+" "+String(r["unit"]|"");
   else if(!r["dtc"].isNull())value=r["dtc"].as<String>();
   else if(!r["nrc_text"].isNull())value=r["nrc_text"].as<String>();
   else if(name=="readiness"&&r["monitors"].is<JsonArrayConst>()){unsigned supported=0,complete=0;for(JsonObjectConst mon:r["monitors"].as<JsonArrayConst>()){if(mon["supported"].as<bool>()){supported++;if(mon["complete"].as<bool>())complete++;}}value=String(complete)+"/"+String(supported)+" supported complete; MIL "+String(r["mil"].as<bool>()?"ON":"OFF");}
   else value="Not available / see raw data";
   h+="<tr><td>"+escaped(name)+"</td><td>"+escaped(String(r["status"]|"unknown"))+"</td><td>"+escaped(value)+"</td></tr>";
  }
  h+="</table>";
 }
 return h;
}
void page(){
 if(!authenticated())return;noCache();
 String h=R"HTML(<!doctype html><html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>T6 Diagnostics 2.3.14</title><style>body{font:16px system-ui;max-width:860px;margin:20px auto;padding:16px;background:#eef2f6;color:#172335}button,input{padding:10px;margin:6px 0}pre{white-space:pre-wrap;overflow-wrap:anywhere;background:white;padding:12px}fieldset{margin-top:16px}button:disabled{opacity:.5}</style><h1>VW T6 Advanced Diagnostics v2.3.14</h1><p><a href="/">Назад к телеметрии</a></p><p>Engine OBD-II, CAN 7E0 / 7E8. Стоянка, двигатель выключен, зажигание включено, стояночный тормоз. Неподтвержденные данные не считаются нулем.</p>)HTML";
 h+="<form method='post' action='/diagnostics/read'><input type='hidden' name='token' value='"+token+"'><button "+String((busy||!allowed())?"disabled":"")+">Read DTC / Freeze Frame / Readiness</button></form>";
 if(reportId.length()){
  h+="<p><a href='/diagnostics/report.json'>Download JSON</a> | <a href='/diagnostics/report.csv'>Download CSV</a></p>";
  String json;serializeJsonPretty(report,json);h+=summaryHtml();h+="<details><summary>Raw JSON</summary><pre>"+escaped(json)+"</pre></details>";
 }
 if(ENABLE_ENGINE_DTC_CLEAR){
  h+="<fieldset><legend>Clear engine DTC — destructive service 04</legend><p>Удаляет сохраненные данные, стоп-кадры и сбрасывает Readiness. Не устраняет неисправность. Permanent DTC могут остаться. Сначала сохраните JSON. Только после ремонта.</p>";
  h+="<form method='post' action='/diagnostics/clear'><input type='hidden' name='token' value='"+token+"'><input type='hidden' name='report_id' value='"+reportId+"'><label><input type='checkbox' name='ack' value='yes' required> Отчет сохранен, автомобиль неподвижен, двигатель выключен, ремонт выполнен.</label><br><label>Введите CLEAR ENGINE DTC: <input name='confirm' autocomplete='off' required></label><br><button "+String((!backupReady()||!backupIssued||!allowed())?"disabled":"")+">Clear engine DTC</button></form></fieldset>";
 }else h+="<p>Clear DTC disabled in this build.</p>";
 if(busy)h+="<script>setTimeout(()=>location.reload(),2000)</script>";
 h+="</html>";web.send(200,"text/html; charset=utf-8",h);
}
} // namespace

bool advancedBusy(){return busy;}
void advancedCancel(){
 if(busy){
  if(verifying){report["clear"]["verification"]="aborted";emit("clear_result","after",report["clear"].as<JsonObjectConst>());}
  else report["state"]="aborted";
  stateEvent("aborted");
 }
 busy=false;verifying=false;backupIssued=false;clearConsumed=true;sessionValid=false;
}
bool advancedPoll(uint32_t now){
 if(!busy)return false;
 if(!allowed()||now-jobStarted>JOB_LIMIT_MS||((step%4)==0&&!stationary(false))){advancedCancel();return true;}
 if(step==0)readCodes("stored",0x03);
 else if(step==1)readCodes("pending",0x07);
 else if(step==2)readCodes("permanent",0x0A);
 else if(step==3)readReadiness();
 else if(step==4)readTrigger();
 else if(!verifying&&step<8)readBitmap(step-5);
 else if(!verifying&&step<8+FREEZE_COUNT)readFreeze(freezePids[step-8]);
 step++;
 if(report.overflowed()){advancedCancel();report["state"]="overflow";}
 else if(step>=(verifying?5:8+FREEZE_COUNT))finish();
 return true;
}
void advancedRoutes(){
 web.on("/diagnostics",HTTP_GET,page);
 web.on("/diagnostics/read",HTTP_POST,[](){
  if(!postAuth())return;
  if(busy||!allowed()||!stationary(false)){web.send(409,"text/plain","Active ECU, ignition on, engine off and zero vehicle speed required");return;}
  stopProfile();extEnabled=false;invalidate();
  report.clear();reportId=String(esp_random(),HEX)+"-"+String(esp_random(),HEX);
  report["report_id"]=reportId;report["firmware"]="2.3.14";report["scope"]="engine_obd_only";
  report["request_can_id"]="7E0";report["response_can_id"]="7E8";report["state"]="reading";report["started_uptime_ms"]=millis();
  report.createNestedObject("before");
  verifying=false;busy=true;step=0;jobStarted=millis();sessionValid=true;clearConsumed=false;backupIssued=false;
  memset(bitmap,0,sizeof(bitmap));memset(mapKnown,0,sizeof(mapKnown));frameKnown=false;hasFrame=false;freezeComplete=false;
  stateEvent("reading");redirectDiag();
 });
 web.on("/diagnostics/report.json",HTTP_GET,[](){
  if(!authenticated())return;noCache();
  if(!reportId.length()){web.send(404,"text/plain","No report");return;}
  String json;serializeJsonPretty(report,json);
  web.sendHeader("Content-Disposition","attachment; filename=t6-diagnostics-"+reportId+".json");
  bool mark=backupReady();web.send(200,"application/json",json);if(mark)backupIssued=true;
 });
 web.on("/diagnostics/report.csv",HTTP_GET,[](){
  if(!authenticated())return;noCache();
  if(!reportId.length()){web.send(404,"text/plain","No report");return;}
  web.sendHeader("Content-Disposition","attachment; filename=t6-diagnostics-"+reportId+".csv");
  web.send(200,"text/csv; charset=utf-8",csv());
 });
 web.on("/diagnostics/clear",HTTP_POST,[](){
  if(!postAuth())return;
  if(!ENABLE_ENGINE_DTC_CLEAR||!allowed()||!backupIssued||!backupReady()||web.arg("report_id")!=reportId||web.arg("ack")!="yes"||web.arg("confirm")!="CLEAR ENGINE DTC"){
   web.send(403,"text/plain","Clear denied: fresh complete report, JSON export and explicit confirmation required");return;
  }
  // Recheck stored codes and stopped engine immediately before the single request.
  if(!stillSameStored()||!stationary(true)||!allowed()){backupIssued=false;clearConsumed=true;web.send(409,"text/plain","DTC changed or fresh RPM/speed/voltage check failed. No clear sent. Read a new report.");return;}
  stopProfile();extEnabled=false;memset(extValid,0,sizeof(extValid));invalidate();
  clearConsumed=true;backupIssued=false;
  auto c=report.createNestedObject("clear");c["requested_uptime_ms"]=millis();c["verification"]="pending";
  uint8_t p[256];size_t n=0;
  bool got=clearEngineDtc(p,n);
  if(got){c["raw_hex"]=hex(p,n);
   if(diagcodec::clearAccepted(p,n)){c["status"]="accepted";lastEcuReply=millis();}
   else if(n>=3&&p[0]==0x7F&&p[1]==4&&p[2]!=0x78){c["status"]="rejected";c["nrc"]=p[2];lastEcuReply=millis();}
   else{c["status"]="unknown";if(n>=3&&p[0]==0x7F&&p[1]==4)c["nrc"]=p[2];}}
  else c["status"]="unknown";
  // Never retry service 04 automatically. Verification is read-only even on unknown outcome.
  report.createNestedObject("after");verifying=true;busy=true;step=0;jobStarted=millis();
  emit("clear_result","after",c);stateEvent("verifying");redirectDiag();
 });
}
