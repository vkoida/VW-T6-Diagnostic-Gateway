#pragma once
#include <stdint.h>
#include <stddef.h>
// Candidate VAG logical links. Not an installation list.
struct ScanTarget {const char* address;const char* label;uint16_t tx,rx;};
constexpr ScanTarget scanTargets[]={
 {"01","Engine",0x7E0,0x7E8},{"02","Transmission",0x7E1,0x7E9},
 {"19","Gateway",0x710,0x77A},{"03","ABS",0x713,0x77D},
 {"09","Central electrics",0x70E,0x778},{"17","Instruments",0x714,0x77E},
 {"08","HVAC",0x746,0x7B0},{"15","Airbag",0x715,0x77F},
 {"16","Steering column",0x70C,0x776},{"10","Parking aid",0x70A,0x774},
 {"18","Auxiliary heater",0x76A,0x7D4},{"56","Radio",0x718,0x782},
 {"5F","Information electronics",0x773,0x7DD},{"69","Trailer",0x747,0x7B1},
 {"13","ACC",0x757,0x7C1},{"22","All wheel drive",0x70F,0x779},
 {"22-alt","All wheel drive alternative",0x71D,0x787},
 {"44","Steering assist",0x712,0x77C},{"55","Headlight regulation",0x754,0x7BE},
 {"65","Tire pressure",0x70B,0x775},{"6C","Rear camera",0x769,0x7D3},
 {"42","Driver door",0x74A,0x7B4},{"52","Passenger door",0x74B,0x7B5},
 {"0D","Left sliding door candidate",0x733,0x79D},{"78","Right sliding door candidate",0x734,0x79E}};
constexpr size_t SCAN_TARGET_COUNT=sizeof(scanTargets)/sizeof(scanTargets[0]);
inline bool scanDtcLayout(const uint8_t* p,size_t n){return p&&n>=3&&p[0]==0x59&&p[1]==2&&(n-3)%4==0;}
inline bool scanIdentityLayout(const uint8_t* p,size_t n,uint16_t did){return p&&n>=4&&p[0]==0x62&&p[1]==(did>>8)&&p[2]==(did&255);}

inline uint8_t scanSupportedStatus(uint8_t status,uint8_t availability){return status&availability;}
inline bool scanFaultEvidence(uint8_t status,uint8_t availability){return (scanSupportedStatus(status,availability)&0x2F)!=0;}
