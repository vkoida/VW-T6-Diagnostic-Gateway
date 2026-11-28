#include <cassert>
#include <cstring>
#include "diagnostic_codec.h"
int main(){
 uint8_t count=0;char text[6];uint32_t raw=0;
 const uint8_t stored[]={0x43,1,0x06,0x74};
 assert(diagcodec::dtcs(stored,sizeof(stored),3,count)&&count==1);
 diagcodec::code(0x0674,text);assert(!strcmp(text,"P0674"));
 diagcodec::code(0xC123,text);assert(!strcmp(text,"U0123"));
 const uint8_t empty[]={0x47,0};assert(diagcodec::dtcs(empty,sizeof(empty),7,count)&&!count);
 const uint8_t permanent[]={0x4A,2,0x06,0x74,0x04,0x20};
 assert(diagcodec::dtcs(permanent,sizeof(permanent),0x0A,count)&&count==2);
 const uint8_t shortList[]={0x43,2,0x06,0x74};assert(!diagcodec::dtcs(shortList,sizeof(shortList),3,count));
 const uint8_t zeroCode[]={0x43,1,0,0};assert(!diagcodec::dtcs(zeroCode,sizeof(zeroCode),3,count));
 const uint8_t negative[]={0x7F,3,0x11};assert(!diagcodec::dtcs(negative,sizeof(negative),3,count));
 const uint8_t freeze[]={0x42,0x0C,0,0x0C,0x80};assert(diagcodec::value(freeze,sizeof(freeze),2,0x0C,2,raw)&&raw==3200);
 const uint8_t wrongFrame[]={0x42,0x0C,1,0x0C,0x80};assert(!diagcodec::value(wrongFrame,sizeof(wrongFrame),2,0x0C,2,raw));
 const uint8_t noFrame[]={0x42,2,0,0,0};assert(diagcodec::value(noFrame,sizeof(noFrame),2,2,2,raw)&&raw==0);
 const uint8_t readiness[]={0x41,1,0x81,0x08,0x42,0x40};assert(diagcodec::value(readiness,sizeof(readiness),1,1,4,raw)&&raw==0x81084240u);
 assert(diagcodec::advertised(0x80000001u,0,1)&&diagcodec::advertised(0x80000001u,0,32));
 assert(!diagcodec::advertised(0x80000001u,0,2)&&!diagcodec::advertised(0x80000001u,0,33));
 const uint8_t clear[]={0x44};assert(diagcodec::clearAccepted(clear,sizeof(clear)));
 const uint8_t pending[]={0x7F,4,0x78};assert(!diagcodec::clearAccepted(pending,sizeof(pending)));
 assert(!diagcodec::clearAccepted(clear,0));
}
