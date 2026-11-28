#include "identity_ascii.h"
#include <cassert>
#include <cstring>
int main(){
 char out[64];
 const char dataset[]="EV_ECM20TDI03004L906056KG";
 assert(identityAscii(reinterpret_cast<const uint8_t*>(dataset),sizeof(dataset),out,sizeof(out)));
 assert(!strcmp(out,dataset));
 const char hw[]="04L907445  ";
 assert(identityAscii(reinterpret_cast<const uint8_t*>(hw),sizeof(hw),out,sizeof(out)));
 assert(!strcmp(out,"04L907445"));
 const uint8_t bad[]={65,0,66};assert(!identityAscii(bad,sizeof(bad),out,sizeof(out)));
 const uint8_t binary[]={255,192};assert(!identityAscii(binary,sizeof(binary),out,sizeof(out)));
 assert(!identityAscii(reinterpret_cast<const uint8_t*>(dataset),sizeof(dataset),out,4));
}
