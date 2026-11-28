#include "obd.h"
#include "vehicle_scan_codec.h"
#include "uds_response_filter.h"
#include "config.h"
Parameter params[PARAM_COUNT] = {
 {"rpm",0x0C,"rpm",2,0.25,0,1000,0,0},
 {"speed",0x0D,"km/h",1,1,0,1000,0,0},
 {"coolant",0x05,"°C",1,1,-40,5000,0,0},
 {"load",0x04,"%",1,0.392156862745,0,2000,0,1},
 {"intake_pressure",0x0B,"kPa",1,1,0,2000,0,0},
 {"maf",0x10,"g/s",2,0.01,0,2000,0,2},
 {"fuel_level",0x2F,"%",1,0.392156862745,0,30000,0,1},
 {"ecu_voltage",0x42,"V",2,0.001,0,10000,0,2},
 {"oil_temperature",0x5C,"°C",1,1,-40,5000,0,0},
 {"fuel_rate",0x5E,"L/h",2,0.05,0,5000,0,2},
 {"intake_temperature",0x0F,"°C",1,1,-40,10000,0,0},
 {"barometric_pressure",0x33,"kPa",1,1,0,30000,0,0},
 {"ambient_temperature",0x46,"°C",1,1,-40,30000,0,0},
 {"engine_runtime",0x1F,"s",2,1,0,10000,0,0},
 {"throttle_position",0x11,"%",1,0.392156862745,0,5000,0,1},
 {"fuel_rail_pressure",0x23,"kPa",2,10,0,5000,0,0},
 {"accelerator_d",0x49,"%",1,0.392156862745,0,5000,0,1},
 {"accelerator_e",0x4A,"%",1,0.392156862745,0,5000,0,1},
 {"absolute_load",0x43,"%",2,0.392156862745,0,5000,0,1},
 {"egr_commanded",0x2C,"%",1,0.392156862745,0,5000,0,1},
 {"egr_error",0x2D,"%",1,0.78125,-100,5000,0,1},
 {"actual_torque_percent",0x62,"%",1,1,-125,5000,0,0},
 {"requested_torque_percent",0x61,"%",1,1,-125,5000,0,0},
 {"reference_torque",0x63,"N·m",2,1,0,30000,0,0},
 {"mil_distance",0x21,"km",2,1,0,60000,0,0},
 {"distance_since_clear",0x31,"km",2,1,0,60000,0,0},
 {"warmups_since_clear",0x30,"",1,1,0,60000,0,0},
 {"catalyst_temperature_b1s1",0x3C,"°C",2,0.1,-40,10000,0,1},
 {"relative_throttle",0x45,"%",1,0.392156862745,0,5000,0,1},
 {"mil",0x01,"",4,1,0,10000,0,0},
 {"dtc_count",0x01,"",4,1,0,10000,0,0},
 {"odometer",0xA6,"km",4,0.1,0,60000,0,1}
};
const size_t paramCount=sizeof(params)/sizeof(params[0]);
static bool running=false, transmitting=false;
CanStats stats={};
static bool receive(twai_message_t& m, TickType_t wait){if(twai_receive(&m,wait)!=ESP_OK)return false;stats.rx++;return true;}
void drainCan(){twai_message_t m;for(int i=0;i<64&&receive(m,0);i++){} }
void sampleCan(){twai_status_info_t s={};if(running&&twai_get_status_info(&s)==ESP_OK){stats.txErrors=s.tx_error_counter;stats.rxErrors=s.rx_error_counter;stats.busErrors=s.bus_error_count;stats.missed=s.rx_missed_count;}}
bool startCan(bool active){
 if(running) return false;
 twai_general_config_t g=TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)CAN_TX,(gpio_num_t)CAN_RX,active?TWAI_MODE_NORMAL:TWAI_MODE_LISTEN_ONLY);
 g.tx_queue_len=0; g.rx_queue_len=32;
 twai_timing_config_t t=TWAI_TIMING_CONFIG_500KBITS(); twai_filter_config_t f=TWAI_FILTER_CONFIG_ACCEPT_ALL();
 if(twai_driver_install(&g,&t,&f)!=ESP_OK) return false;
 if(twai_start()!=ESP_OK){twai_driver_uninstall();return false;}
 running=true; transmitting=active; return true;
}
void stopCan(){if(running){twai_stop();twai_driver_uninstall();} running=false;transmitting=false;}
bool requestPid(uint8_t pid,uint8_t bytes,uint32_t& raw){
 if(!running||!transmitting||bytes<1||bytes>4)return false;
 twai_status_info_t s={};if(twai_get_status_info(&s)!=ESP_OK||s.state!=TWAI_STATE_RUNNING||s.tx_error_counter>=32||s.rx_error_counter>=32)return false;
 drainCan();twai_message_t m={};m.identifier=0x7DF;m.data_length_code=8;m.ss=1;m.data[0]=2;m.data[1]=1;m.data[2]=pid;
 if(twai_transmit(&m,pdMS_TO_TICKS(20))!=ESP_OK){stats.txRejected++;return false;}stats.tx++;
 uint32_t start=millis();while(millis()-start<180){
  if(!receive(m,pdMS_TO_TICKS(10)))continue;
  if(m.extd||m.rtr||m.identifier!=0x7E8||m.data_length_code<3+bytes||m.data[0]!=(2+bytes)||m.data[1]!=0x41||m.data[2]!=pid)continue;
  raw=0;for(uint8_t j=0;j<bytes;j++)raw=(raw<<8)|m.data[3+j];stats.responses++;return true;
 }stats.timeouts++;return false;
}
bool readPid(const Parameter& p,float& value,uint32_t* rawOut){uint32_t raw;if(!requestPid(p.pid,p.bytes,raw))return false;if(rawOut)*rawOut=raw;if(p.pid==1)value=!strcmp(p.name,"mil")?((raw>>31)&1):((raw>>24)&127);else value=raw*p.scale+p.offset;return true;}
// Bounded ISO-TP receiver, classic CAN, normal 11-bit addressing.
// Fixed allowlisted services only; service 04 is isolated behind the local service UI.
static bool sendDiag(const uint8_t* data, uint8_t n, uint16_t tx=0x7E0){
 twai_status_info_t s={}; if(!running||!transmitting||n>8||twai_get_status_info(&s)!=ESP_OK||s.state!=TWAI_STATE_RUNNING||s.tx_error_counter>=32||s.rx_error_counter>=32||s.bus_error_count)return false;
 twai_message_t m={};m.identifier=tx;m.data_length_code=8;m.ss=1;memcpy(m.data,data,n);
 if(twai_transmit(&m,pdMS_TO_TICKS(20))!=ESP_OK){stats.txRejected++;return false;}stats.tx++;return true;
}
static bool exchange(const uint8_t* req,uint8_t n,uint8_t* out,size_t& len,uint16_t tx=0x7E0,uint16_t rx=0,ScanTransportInfo* info=nullptr){
 len=0;if(!rx)rx=tx+8;if(info)*info=ScanTransportInfo{};
 if(!n||n>7)return false;
 drainCan();uint8_t frame[8]={};frame[0]=n;memcpy(frame+1,req,n);if(!sendDiag(frame,8,tx))return false;
 size_t total=0,used=0;uint8_t seq=1;uint32_t start=millis(),deadlineStart=start,waitMs=650;twai_message_t m;
 // Longer pending wait only for owner-triggered vehicle scan; legacy service timing unchanged.
 const uint32_t hardLimit=info?6500:650;
 while(millis()-start<hardLimit&&millis()-deadlineStart<waitMs){
  if(!receive(m,pdMS_TO_TICKS(10)))continue;
  if(m.extd||m.rtr||m.identifier!=rx||m.data_length_code<2||m.data_length_code>8)continue;
  uint8_t type=m.data[0]>>4;
  if(!total&&type==0){
   size_t k=m.data[0]&15;if(k<1||k>7||k>m.data_length_code-1)continue;
   if(!udsMatches(req,n,m.data+1,k)){if(info)info->ignored++;continue;}
   if(info&&udsPending(req,m.data+1,k)){
    info->pending++;deadlineStart=millis();waitMs=5000;continue;
   }
   memcpy(out,m.data+1,k);len=k;return true;
  }
  if(!total&&type==1){
   if(m.data_length_code!=8)continue;
   if(!udsMatches(req,n,m.data+2,6)||m.data[2]==0x7F){if(info)info->ignored++;continue;}
   total=((m.data[0]&15)<<8)|m.data[1];
   if(total<8||total>256){if(info)info->oversize=total>256;return false;}
   memcpy(out,m.data+2,6);used=6;seq=1;uint8_t fc[8]={0x30,0,10};
   if(!sendDiag(fc,8,tx))return false;
   if(info){deadlineStart=millis();waitMs=650;}continue;
  }
  if(total&&type==2){
   if((m.data[0]&15)!=seq)return false;
   seq=(seq+1)&15;size_t k=total-used;if(k>m.data_length_code-1)k=m.data_length_code-1;
   memcpy(out+used,m.data+1,k);used+=k;
   if(info){deadlineStart=millis();waitMs=650;}
   if(used==total){len=used;return true;}
  }
 }
 if(info)info->pending_timeout=info->pending>0;
 stats.timeouts++;return false;
}
bool readExtended(uint8_t kind,String& result){
 const uint8_t requests[][3]={{9,2,0},{3,0,0},{0x22,0xF1,0x87},{0x22,0xF1,0x89},{0x22,0xF1,0x90}};
 const uint8_t sizes[]={2,1,3,3,3};if(kind>=5)return false;
 uint8_t data[256]={};size_t n=0;result="";
 if(!exchange(requests[kind],sizes[kind],data,n)||n<1||data[0]!=requests[kind][0]+0x40)return false;
 if(kind==0||kind==4){size_t off=3;if(n!=20||data[1]!=requests[kind][1]||data[2]!=(kind==0?1:0x90))return false;for(size_t i=off;i<n;i++){char c=data[i];if(!((c>='0'&&c<='9')||(c>='A'&&c<='Z'&&c!='I'&&c!='O'&&c!='Q')))return false;result+=c;}}
 else if(kind==1){if(n<2||n<2+2*(size_t)data[1])return false;for(size_t i=0;i<data[1];i++){uint8_t a=data[2+2*i],b=data[3+2*i];char code[6];snprintf(code,sizeof(code),"%c%01X%01X%02X","PCBU"[a>>6],(a>>4)&3,a&15,b);if(i)result+=",";result+=code;}if(!data[1])result="none";}
 else {if(n<4||data[1]!=0xF1||data[2]!=requests[kind][2])return false;for(size_t i=3;i<n;i++){char b[3];snprintf(b,sizeof(b),"%02X",data[i]);result+=b;}}
 stats.responses++;return true;
}

// Fixed allowlist; default session only, no write or routine services.
bool readProfileDid(uint16_t did, String& hex, uint32_t& raw, uint8_t& bytes){
 uint16_t tx=0x7E0;
 switch(did){case 0x208B:case 0x208C:case 0x208D:case 0x2089:case 0x20D8:case 0x406C:case 0x207D:case 0x295A:case 0x11B2:case 0x10F9:case 0x114F:case 0x114E:break;case 0x2104:tx=0x7E1;break;default:return false;}
 uint8_t req[]={0x22,(uint8_t)(did>>8),(uint8_t)did};uint8_t data[256]={};size_t n=0;
 hex="";raw=0;bytes=0;
 if(!exchange(req,3,data,n,tx))return false;
 for(size_t i=0;i<n;i++){char b[3];snprintf(b,sizeof(b),"%02X",data[i]);hex+=b;}
 if(n<4||n>7||data[0]!=0x62||data[1]!=req[1]||data[2]!=req[2])return false;
 bytes=n-3;for(size_t i=3;i<n;i++)raw=(raw<<8)|data[i];stats.responses++;return true;
}

bool readAdvancedObd(uint8_t service,uint8_t pid,uint8_t* out,size_t& len){
 len=0;uint8_t req[3]={service,pid,0};uint8_t n=1;
 switch(service){
  case 0x03:case 0x07:case 0x0A:if(pid)return false;break;
  case 0x01:if(pid!=0x01&&pid!=0x0C&&pid!=0x0D&&pid!=0x42)return false;n=2;break;
  case 0x02:
   switch(pid){case 0x00:case 0x02:case 0x04:case 0x05:case 0x0B:case 0x0C:case 0x0D:case 0x0F:case 0x10:case 0x11:case 0x1F:case 0x20:case 0x33:case 0x40:case 0x42:case 0x46:case 0x5C:break;default:return false;}
   n=3;break;
  default:return false;
 }
 bool ok=exchange(req,n,out,len);
 if(ok&&len&&out[0]==service+0x40)stats.responses++;
 return ok;
}
bool clearEngineDtc(uint8_t* out,size_t& len){
 len=0;if(!ENABLE_ENGINE_DTC_CLEAR)return false;
 const uint8_t req[]={0x04};bool ok=exchange(req,1,out,len);
 if(ok&&len==1&&out[0]==0x44)stats.responses++;
 return ok;
}

bool serviceSessionRequest(uint8_t sub,uint8_t* out,size_t& len){
 len=0;if(sub!=1&&sub!=3)return false;
 const uint8_t req[]={0x10,sub};
 return exchange(req,2,out,len);
}

bool serviceTesterPresent(uint8_t* out,size_t& len){
 len=0;const uint8_t req[]={0x3E,0x00};return exchange(req,2,out,len);
}
bool serviceDpfRead(uint16_t did,uint8_t* out,size_t& len){
 len=0;
 switch(did){case 0x406C:case 0x208B:case 0x208C:case 0x208D:case 0x2089:case 0x20D8:case 0x207D:case 0x295A:break;default:return false;}
 const uint8_t req[]={0x22,(uint8_t)(did>>8),(uint8_t)did};return exchange(req,3,out,len);
}

bool serviceIdentityRead(uint16_t did,uint8_t* out,size_t& len){
 len=0;
 switch(did){case 0xF180:case 0xF181:case 0xF182:case 0xF187:case 0xF188:case 0xF189:case 0xF191:case 0xF192:case 0xF193:case 0xF194:case 0xF195:case 0xF19E:break;default:return false;}
 const uint8_t req[]={0x22,(uint8_t)(did>>8),(uint8_t)did};
 return exchange(req,3,out,len);
}

bool readDpfStandardPid(uint8_t pid,uint8_t* out,size_t& len){
 len=0;if(pid!=0x73&&(pid<0x78||pid>0x7C))return false;
 const uint8_t req[]={1,pid};
 return exchange(req,2,out,len);
}

bool readSensorResearch(uint16_t did,uint8_t* out,size_t& len){
 len=0;switch(did){case 0x14F5:case 0x10F1:case 0x1AD4:case 0x1ABF:case 0x115C:case 0x1153:case 0x163B:case 0x167D:break;default:return false;}
 const uint8_t req[]={0x22,(uint8_t)(did>>8),(uint8_t)did};return exchange(req,3,out,len);
}

bool readVehicleScan(size_t target,uint8_t kind,uint8_t* out,size_t& len,ScanTransportInfo& info){
 len=0;if(target>=SCAN_TARGET_COUNT||kind>5)return false;
 const uint8_t requests[][3]={{0x22,0xF1,0x87},{0x22,0xF1,0x89},{0x19,0x02,0x2F},{0x22,0xF1,0x9E},{0x22,0xF1,0x91},{0x22,0xF1,0x8A}};
 return exchange(requests[kind],3,out,len,scanTargets[target].tx,scanTargets[target].rx,&info);
}
bool scanPhysicalStationary(){
 for(uint8_t pid: {uint8_t(0x0C),uint8_t(0x0D)}){
  uint8_t req[]={1,pid},p[256]={};size_t n=0;
  if(!exchange(req,2,p,n)||n!=(pid==0x0C?4:3)||p[2]||(n==4&&p[3]))return false;
 }
 return true;
}
