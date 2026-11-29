#include "dpf_schedule.h"
#include <cassert>
int main(){assert(dpfInterval(0,false)==60000);assert(dpfInterval(2,true)==15000);assert(dpfInterval(5,false)==480000);assert(dpfInterval(5,true)==240000);assert(dpfExpiry(5,5000)==1440000);DpfHeatHint h;h.sample(510);assert(!h.hot);h.sample(520);assert(h.hot);h.sample(449);assert(h.hot);h.sample(440);assert(!h.hot);h.sample(600);h.sample(600);h.reset();assert(!h.hot);}
