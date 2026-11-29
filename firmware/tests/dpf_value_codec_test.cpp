#include "dpf_value_codec.h"
#include <cassert>
int main(){int64_t v=0;
assert(dpfcodec::decode(0x208C,0,2,v)&&v==0);
assert(dpfcodec::decode(0x208C,0x013A,2,v)&&v==314);
assert(dpfcodec::decode(0x208C,0xFF04,2,v)&&v==-252);
assert(dpfcodec::decode(0x208C,0x8000,2,v)&&v==-32768);
assert(!dpfcodec::decode(0x208C,0xFFFF,2,v));
assert(!dpfcodec::decode(0x208C,0xFF,1,v));
assert(dpfcodec::decode(0x208B,0xFF04,2,v)&&v==65284);
assert(!dpfcodec::decode(0x406C,0xFFFF,2,v));
assert(dpfcodec::decode(0x295A,0x02D2BA,3,v)&&v==185018);
}
