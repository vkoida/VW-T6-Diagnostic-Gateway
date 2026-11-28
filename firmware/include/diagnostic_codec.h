#pragma once
#include <stddef.h>
#include <stdint.h>
namespace diagcodec {
inline bool dtcs(const uint8_t* p,size_t n,uint8_t service,uint8_t& count){
 count=0;if(n<2||p[0]!=service+0x40)return false;
 size_t end=2+2*(size_t)p[1];if(end>n)return false;
 for(size_t i=2;i<end;i+=2)if(!p[i]&&!p[i+1])return false;
 for(size_t i=end;i<n;i++)if(p[i])return false;
 count=p[1];return true;
}
inline void code(uint16_t v,char out[6]){
 const char* hex="0123456789ABCDEF";
 out[0]="PCBU"[v>>14];out[1]=hex[(v>>12)&3];out[2]=hex[(v>>8)&15];
 out[3]=hex[(v>>4)&15];out[4]=hex[v&15];out[5]=0;
}
inline bool value(const uint8_t* p,size_t n,uint8_t service,uint8_t pid,uint8_t bytes,uint32_t& raw){
 raw=0;size_t h=service==2?3:2;
 if(bytes<1||bytes>4||n!=h+bytes||p[0]!=service+0x40||p[1]!=pid||(service==2&&p[2]!=0))return false;
 for(size_t i=h;i<n;i++)raw=(raw<<8)|p[i];return true;
}
inline bool advertised(uint32_t bitmap,uint8_t base,uint8_t pid){
 if(pid<=base||pid-base>32)return false;
 return (bitmap>>(32-(pid-base)))&1u;
}
inline bool clearAccepted(const uint8_t* p,size_t n){return n==1&&p[0]==0x44;}
}
