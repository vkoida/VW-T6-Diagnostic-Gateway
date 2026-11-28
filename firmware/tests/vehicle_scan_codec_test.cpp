#include "vehicle_scan_codec.h"
#include <cassert>
#include "uds_response_filter.h"
int main(){uint8_t req[]={0x22,0xF1,0x87},late[]={0x41,0x0D,0},pending[]={0x7F,0x22,0x78},wrong[]={0x62,0xF1,0x89,0};assert(!udsMatches(req,3,late,3));assert(udsMatches(req,3,pending,3)&&udsPending(req,pending,3));assert(!udsMatches(req,3,wrong,4));assert(!scanFaultEvidence(0x10,0x19));assert(scanFaultEvidence(0x09,0x99));assert(!scanFaultEvidence(4,0x19));assert(SCAN_TARGET_COUNT==16);assert(scanTargets[2].tx==0x710&&scanTargets[2].rx==0x77A);assert(scanTargets[0].rx==0x7E8);uint8_t a[]={0x59,2,0xFF,0x06,0x74,0,8};assert(scanDtcLayout(a,sizeof(a)));assert(!scanDtcLayout(a,6));uint8_t b[]={0x62,0xF1,0x87,0x41};assert(scanIdentityLayout(b,sizeof(b),0xF187));assert(!scanIdentityLayout(b,sizeof(b),0xF189));}
