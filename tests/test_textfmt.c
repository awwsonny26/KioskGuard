#include "../firmware/Platform/textfmt.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>
#define CHECK(fmt,...) do {char a[512],b[512];int x=snprintf(a,sizeof(a),fmt,__VA_ARGS__);int y=kg_format(b,sizeof(b),fmt,__VA_ARGS__);assert(x==y && strcmp(a,b)==0);}while(0)
int main(void) {
 CHECK("EVENT seq=%lu t=%lu type=%s metric=%ld adc=%u\r\n",4294967295UL,3600000UL,"BODY_SHOCK",-2147483647L-1,4095U);
 for(unsigned v=0;v<256;v++)CHECK("%02x",v);
 for(int v=-10000;v<=10000;v+=17)CHECK("%d/%u/%ld/%lu",v,(unsigned)(v*v),(long)v,(unsigned long)(v*v));
 for(unsigned size=0;size<35;size++) {char a[40],b[40];memset(a,0x55,sizeof(a));memset(b,0x55,sizeof(b));int x=snprintf(a,size,"%s %lu %02x","KioskGuard",4294967295UL,15U);int y=kg_format(b,size,"%s %lu %02x","KioskGuard",4294967295UL,15U);assert(x==y && memcmp(a,b,sizeof(a))==0);}
 assert(kg_format(NULL,0,"%lu",4294967295UL)==10);
 puts("PASS integer wire formatter: values, truncation, boundary sentinels");
}
