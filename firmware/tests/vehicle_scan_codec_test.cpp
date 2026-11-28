#include "vehicle_scan_codec.h"
#include <cassert>
int main(){assert(SCAN_TARGET_COUNT==16);assert(scanTargets[2].tx==0x710&&scanTargets[2].rx==0x77A);assert(scanTargets[0].rx==0x7E8);uint8_t a[]={0x59,2,0xFF,0x06,0x74,0,8};assert(scanDtcLayout(a,sizeof(a)));assert(!scanDtcLayout(a,6));uint8_t b[]={0x62,0xF1,0x87,0x41};assert(scanIdentityLayout(b,sizeof(b),0xF187));assert(!scanIdentityLayout(b,sizeof(b),0xF189));}
