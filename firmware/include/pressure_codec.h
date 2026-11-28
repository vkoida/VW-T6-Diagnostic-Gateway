#pragma once
#include <stdint.h>
#include <stddef.h>
// SAE J1979 Mode 01: 73 exhaust pressure, 7A/7B DPF differential pressure.
inline bool decodePressure(uint8_t pid,const uint8_t* p,size_t n,float &hpa){
 hpa=0;
 if(!p||(pid!=0x73&&pid!=0x7A&&pid!=0x7B)||n!=(pid==0x73?7u:9u)||p[0]!=0x41||p[1]!=pid||!(p[2]&1))return false;
 uint16_t u=(uint16_t(p[3])<<8)|p[4];
 if(u==0xFFFF)return false; // conservative unavailable policy
 int32_t raw=u;
 if(pid!=0x73&&u>=0x8000)raw-=65536;
 hpa=raw/10.0f;return true;
}
