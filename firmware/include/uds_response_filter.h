#pragma once
#include <stdint.h>
#include <stddef.h>
// Check the echoed identifiers before accepting a response, including ISO-TP first frames.
inline bool udsMatches(const uint8_t* req,size_t rn,const uint8_t* p,size_t n){
 if(!req||!rn||!p||!n)return false;
 if(p[0]==0x7F)return n==3&&p[1]==req[0];
 if(p[0]!=uint8_t(req[0]+0x40))return false;
 switch(req[0]){
 case 0x22: return rn>=3&&n>=3&&p[1]==req[1]&&p[2]==req[2];
 case 0x02: return rn>=3&&n>=3&&p[1]==req[1]&&p[2]==req[2];
 case 0x01:case 0x09:case 0x10:case 0x19:case 0x3E:
 return rn>=2&&n>=2&&p[1]==req[1];
 default:return true;
 }
}
inline bool udsPending(const uint8_t* req,const uint8_t* p,size_t n){return n==3&&p[0]==0x7F&&p[1]==req[0]&&p[2]==0x78;}
