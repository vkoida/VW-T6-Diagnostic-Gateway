#include "pressure_codec.h"
#include <cassert>
#include <cmath>
int main(){float v;uint8_t e[]={0x41,0x73,1,0x27,0x10,0,0};assert(decodePressure(0x73,e,sizeof(e),v)&&v==1000);uint8_t d[]={0x41,0x7A,1,0,123,0,0,0,0};assert(decodePressure(0x7A,d,sizeof(d),v)&&std::fabs(v-12.3f)<.001f);d[3]=0xFF;d[4]=0x9C;assert(decodePressure(0x7A,d,sizeof(d),v)&&v==-10);d[1]=0x7B;assert(decodePressure(0x7B,d,sizeof(d),v)&&v==-10);d[2]=0;assert(!decodePressure(0x7B,d,sizeof(d),v));assert(!decodePressure(0x73,e,6,v));}
