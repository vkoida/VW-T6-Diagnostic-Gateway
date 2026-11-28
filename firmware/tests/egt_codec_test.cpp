#include "egt_codec.h"
#include <cassert>
#include <cmath>
int main(){uint8_t p[]={0x41,0x78,0x0F,0x04,0x7E,0x02,0x26,0x01,0xE7,0x01,0x8B};float v[4];bool ok[4];assert(decodeEgt78(p,sizeof(p),v,ok));float expected[]={75,15,8.7f,-.5f};for(int i=0;i<4;i++){assert(ok[i]);assert(std::fabs(v[i]-expected[i])<.001f);}p[2]=1;assert(decodeEgt78(p,sizeof(p),v,ok)&&ok[0]&&!ok[1]);p[3]=p[4]=255;assert(decodeEgt78(p,sizeof(p),v,ok)&&!ok[0]);assert(!decodeEgt78(p,10,v,ok));}
