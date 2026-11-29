#pragma once
#include <stdint.h>
namespace dpfcodec {
inline bool decode(uint16_t did,uint32_t raw,uint8_t width,int64_t& value){
 if(width<1||width>4||(width<4&&raw>=(uint32_t(1)<<(8*width))))return false;
 if(did==0x208C){
  if(width!=2||raw==0xFFFF)return false; // Conservative: sentinel policy not verified.
  value=raw>=0x8000?int64_t(raw)-65536:int64_t(raw);
 }else{
  if((width==2&&raw==0xFFFF)||(width==3&&raw==0xFFFFFF))return false;
  value=raw;
 }
 return true;
}
inline const char* type(uint16_t did){return did==0x208C?"int16_be_candidate":"uint_be";}
}
