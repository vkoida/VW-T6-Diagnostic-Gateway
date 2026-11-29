#pragma once
#include <stdint.h>
#include <stddef.h>
// Research scheduling only; not OEM regeneration detection.
inline uint32_t dpfInterval(size_t i,bool hot){
 const uint32_t normal[]={60000,60000,120000,120000,120000,480000,60000,240000};
 const uint32_t heated[]={15000,15000,15000,120000,120000,240000,60000,240000};
 return i<8?(hot?heated[i]:normal[i]):120000;
}
inline uint32_t dpfExpiry(size_t i,uint32_t manual){
 uint32_t ms=dpfInterval(i,false);if(manual>ms)ms=manual;
 return ms*3;
}
struct DpfHeatHint{
 bool hot=false;uint8_t high=0,low=0;
 void reset(){hot=false;high=low=0;}
 void sample(float peak){
  if(peak>=500){low=0;if(high<2)++high;if(high>=2)hot=true;}
  else if(peak<450){high=0;if(low<2)++low;if(low>=2)hot=false;}
  else{high=low=0;}
 }
};
