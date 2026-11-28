#include <Arduino.h>
#include <WebServer.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include "obd.h"
#include "advanced_diagnostics.h"
#include "session_manager.h"
#include "diagnostic_codec.h"
extern WebServer web;
extern PubSubClient mqtt;
extern String token;
extern bool active,canOK,scanning,updating,rebootPending,paused,extEnabled;
extern uint32_t lastEcuReply;
extern bool otaAuth();
extern void stopProfile();
extern void invalidate();
extern void stopSession(const char*);
extern bool autoAttempted;
namespace {
bool running=false;
uint32_t started=0;
String result="Not tested";
bool allowed(){return active&&canOK&&!scanning&&!updating&&!rebootPending&&!paused&&mqtt.connected()&&WiFi.status()==WL_CONNECTED;}
bool stopped(){
 uint8_t p[256];size_t n=0;uint32_t v=0;
 return allowed()&&readAdvancedObd(1,0x0C,p,n)&&diagcodec::value(p,n,1,0x0C,2,v)&&v==0
 &&readAdvancedObd(1,0x0D,p,n)&&diagcodec::value(p,n,1,0x0D,1,v)&&v==0;
}
bool session(uint8_t sub){
 uint8_t p[256];size_t n=0;
 bool ok=serviceSessionRequest(sub,p,n);
 if(ok&&n>=2&&p[0]==0x50&&p[1]==sub){lastEcuReply=millis();return true;}
 if(ok&&n>=3&&p[0]==0x7F&&p[1]==0x10)result+=" NRC 0x"+String(p[2],HEX);
 else result+=" no confirmed response";
 return false;
}
void closeSession(){
 running=false;
 if(allowed()&&session(1)){result+="; default session confirmed";return;}
 result+="; default unconfirmed, polling stopped";
 autoAttempted=true;stopSession("Service session return unconfirmed");
}
bool auth(){if(otaAuth())return true;web.requestAuthentication();return false;}
}
bool sessionBusy(){return running;}
void sessionCancel(){if(running){running=false;result+="; interrupted, ECU session state unknown";autoAttempted=true;}}
bool sessionPoll(uint32_t now){
 if(!running)return false;
 if(!allowed()||now-started>=3000){closeSession();return true;}
 return true;
}
void sessionRoutes(){
 web.on("/service-session",HTTP_GET,[](){
  if(!auth())return;web.sendHeader("Cache-Control","no-store");
  String h="<meta charset='utf-8'><h1>v2.2 Diagnostic Session Manager</h1><p>Engine only. Park, engine off, ignition on. Extended session test returns to default after 3 seconds. No key requests, no adaptation or coding.</p><p>"+result+"</p><form method='post' action='/service-session/test'><input type='hidden' name='token' value='"+token+"'><button>Test extended session</button></form><p>Security Access: locked / not configured. ECU-specific authorized procedure required.</p><a href='/'>Back</a>";
  web.send(200,"text/html; charset=utf-8",h);
 });
 web.on("/service-session/test",HTTP_POST,[](){
  if(!auth())return;
  if(web.arg("token")!=token||running||advancedBusy()||!stopped()){web.send(403,"text/plain","Stopped engine and active diagnostic connection required");return;}
  stopProfile();extEnabled=false;invalidate();result="Extended session";
  if(session(3)){running=true;started=millis();result+=" accepted";}
  else closeSession();
  web.sendHeader("Location","/service-session");web.send(303,"text/plain","");
 });
}
