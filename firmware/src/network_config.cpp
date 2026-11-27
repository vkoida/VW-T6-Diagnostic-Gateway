#include "network_config.h"
#include "config.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include <cstring>
#include <cstdlib>
NetworkConfig network = {};
static WebServer server(80);
static bool running=false, restartPending=false;
static uint32_t started=0, restartAt=0;
static String token;
static const uint32_t VERSION=1;
static String esc(const String& s){
 String o; for(size_t i=0;i<s.length();i++){char c=s[i];switch(c){case '&':o+="&amp;";break;case '<':o+="&lt;";break;case '>':o+="&gt;";break;case '"':o+="&quot;";break;case '\'':o+="&#39;";break;default:o+=c;}}return o;
}
bool loadNetwork(){
 Preferences p;if(!p.begin("t6net",true))return false;
 NetworkConfig n={}; bool ok=p.getBytesLength("settings")==sizeof(n)&&p.getBytes("settings",&n,sizeof(n))==sizeof(n);p.end();
 if(!ok||n.version!=VERSION||!n.port||!n.ssid[0]||!n.host[0])return false;
 if(n.ssid[32]||n.wifiPassword[64]||n.host[253]||n.user[128]||n.password[128])return false;
 network=n;return true;
}
static void reply(int code,const String& body){server.sendHeader("Cache-Control","no-store");server.sendHeader("X-Content-Type-Options","nosniff");server.send(code,"text/html; charset=utf-8",body);}
static void page(){
 String h=R"HTML(<!doctype html><html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>T6 Setup</title><style>body{font:16px system-ui;background:#eef2f6;color:#172335;margin:0}main{max-width:440px;margin:20px auto;background:white;padding:24px;border-radius:16px}label{display:block;margin:14px 0 5px}input,button{box-sizing:border-box;width:100%;padding:12px;border:1px solid #aab8c5;border-radius:8px;font:inherit}button{background:#145e89;color:white;margin-top:24px;border:0}small{color:#536477}</style><main><h1>VW T6 Gateway</h1><p>Настройка сети и MQTT</p><form method="post" action="/save">)HTML";
 h+="<input type='hidden' name='token' value='"+token+"'>";
 h+="<label>Wi-Fi SSID</label><input name='ssid' required maxlength='32' value='"+esc(network.ssid)+"'>";
 h+="<label>Пароль Wi-Fi</label><input type='password' name='wifi' maxlength='64' autocomplete='new-password'>";
 h+="<label>MQTT адрес (IP или hostname)</label><input name='host' required maxlength='253' value='"+esc(network.host)+"'>";
 h+="<label>MQTT порт</label><input type='number' name='port' min='1' max='65535' required value='"+String(network.port?network.port:1883)+"'>";
 h+="<label>MQTT логин</label><input name='user' maxlength='128' value='"+esc(network.user)+"'>";
 h+="<label>MQTT пароль</label><input type='password' name='pass' maxlength='128' autocomplete='new-password'>";
 h+="<p><small>Пустые поля паролей сохраняют старые пароли. Чтобы удалить старые пароли, отметьте нужные поля ниже.</small></p><label><input style='width:auto' type='checkbox' name='clearwifi'> Удалить пароль Wi-Fi</label><label><input style='width:auto' type='checkbox' name='clearmqtt'> Удалить пароль MQTT</label><button>Сохранить и перезагрузить</button></form></main></html>";
 reply(200,h);
}
static bool copyField(char* dst,size_t cap,const String& val){if(val.length()>=cap||strlen(val.c_str())!=val.length())return false;memset(dst,0,cap);memcpy(dst,val.c_str(),val.length());return true;}
static void save(){
 if(restartPending){reply(409,"Restart pending");return;}
 if(server.arg("token")!=token){reply(403,"Invalid token");return;}
 if(!server.hasArg("ssid")||!server.hasArg("host")||!server.hasArg("port")||!server.hasArg("user")){reply(400,"Missing fields");return;}
 NetworkConfig n=network;String ssid=server.arg("ssid"),host=server.arg("host"),port=server.arg("port");host.trim();
 char* end=nullptr;long v=strtol(port.c_str(),&end,10);
 if(!ssid.length()||!host.length()||!port.length()||*end||v<1||v>65535||host.indexOf('/')>=0||host.indexOf(' ')>=0||host.indexOf(':')>=0||!copyField(n.ssid,sizeof(n.ssid),ssid)||!copyField(n.host,sizeof(n.host),host)||!copyField(n.user,sizeof(n.user),server.arg("user"))){reply(400,"Invalid fields; return to form");return;}
 String wifi=server.arg("wifi"),pass=server.arg("pass");
 if(server.hasArg("clearwifi"))memset(n.wifiPassword,0,sizeof(n.wifiPassword));else if(wifi.length()&&!copyField(n.wifiPassword,sizeof(n.wifiPassword),wifi)){reply(400,"Invalid Wi-Fi password");return;}
 if(server.hasArg("clearmqtt"))memset(n.password,0,sizeof(n.password));else if(pass.length()&&!copyField(n.password,sizeof(n.password),pass)){reply(400,"Invalid MQTT password");return;}
 size_t w=strlen(n.wifiPassword);if(w&&w<8){reply(400,"Wi-Fi password must be at least 8 bytes");return;}
 n.port=(uint16_t)v;n.version=VERSION;Preferences p;
 if(!p.begin("t6net",false)){reply(500,"Cannot open NVS");return;}
 size_t written=p.putBytes("settings",&n,sizeof(n));p.end();if(written!=sizeof(n)){reply(500,"Cannot save NVS");return;}
 reply(200,"<meta charset='utf-8'><h2>Настройки сохранены. Плата перезагрузится.</h2>");restartPending=true;restartAt=millis();
}
bool startPortal(){
 if(running)return true;
 WiFi.setAutoReconnect(false);
 WiFi.disconnect(false,false);
 WiFi.mode(WIFI_OFF);
 delay(300);
 if(!WiFi.mode(WIFI_AP)){Serial.println("AP mode failed");return false;}
 delay(200);
 IPAddress ip(192,168,4,1), mask(255,255,255,0);
 if(!WiFi.softAPConfig(ip,ip,mask)){Serial.println("AP IP config failed");WiFi.mode(WIFI_OFF);return false;}
 String ssid="T6-Setup-"+String((uint32_t)(ESP.getEfuseMac()&0xffffff),HEX);
 if(!WiFi.softAP(ssid.c_str(),CONFIG_AP_PASSWORD,6,0,4)){Serial.println("AP failed; retrying");WiFi.mode(WIFI_OFF);return false;}
 token=String(esp_random(),HEX)+String(esp_random(),HEX);
 server.on("/",HTTP_GET,page);server.on("/save",HTTP_POST,save);server.onNotFound([](){server.sendHeader("Location","/");server.send(302,"text/plain","");});server.begin();running=true;started=millis();
 Serial.printf("Setup AP: %s, http://%s\n",ssid.c_str(),WiFi.softAPIP().toString().c_str());return true;
}
bool portalActive(){return running;}
void servicePortal(){server.handleClient();
 static uint32_t last=0;
 if(millis()-last>=5000){last=millis();Serial.printf("AP mode=%d IP=%s clients=%u heap=%u\n",(int)WiFi.getMode(),WiFi.softAPIP().toString().c_str(),(unsigned)WiFi.softAPgetStationNum(),(unsigned)ESP.getFreeHeap());}
if(restartPending&&millis()-restartAt>=1500)ESP.restart();}
bool configButtonPressed(){static uint32_t since=0;static bool down=false;if(digitalRead(CONFIG_BUTTON_PIN)==LOW){if(!down){down=true;since=millis();}return millis()-since>=3000;}down=false;return false;}
