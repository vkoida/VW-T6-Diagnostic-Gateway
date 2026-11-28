#pragma once
#include <stdint.h>
#include <stddef.h>
// SAE J1979 Mode 01 PID 78, bank 1. Sensor locations not inferred.
inline bool decodeEgt78(const uint8_t* p,size_t n,float (&v)[4],bool (&valid)[4]){
 for(size_t i=0;i<4;i++){v[i]=0;valid[i]=false;}
 if(!p||n!=11||p[0]!=0x41||p[1]!=0x78)return false;
 for(size_t i=0;i<4;i++){uint16_t raw=(uint16_t(p[3+2*i])<<8)|p[4+2*i];valid[i]=(p[2]&(1<<i))&&raw!=0xFFFF;if(valid[i])v[i]=raw/10.0f-40.0f;}
 return true;
}
