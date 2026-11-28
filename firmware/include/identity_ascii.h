#pragma once
#include <stddef.h>
#include <stdint.h>
// Accept printable ASCII with trailing NUL/space padding only. Reject embedded NUL.
inline bool identityAscii(const uint8_t* src,size_t len,char* out,size_t cap){
 if(!out||!cap)return false;out[0]=0;if(!src)return false;
 while(len&&(src[len-1]==0||src[len-1]==32))--len;
 if(!len||len>=cap)return false;
 for(size_t i=0;i<len;i++)if(src[i]<32||src[i]>126)return false;
 for(size_t i=0;i<len;i++)out[i]=static_cast<char>(src[i]);
 out[len]=0;return true;
}
