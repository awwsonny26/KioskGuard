#include "textfmt.h"
#include <stdint.h>
#include <limits.h>
/* Only the integer/string conversions used by the wire protocol. No allocation.
 * Return required length and always terminate when size>0, as snprintf does. */
static void append(char *out,size_t size,size_t *n,char c)
{
    if(*n+1<size)out[*n]=c;
    ++*n;
}
int kg_vformat(char *out,size_t size,const char *format,va_list args)
{
    size_t n=0;
    while(*format) {
        if(*format!='%'){append(out,size,&n,*format++);continue;}
        ++format;
        if(*format=='%'){append(out,size,&n,*format++);continue;}
        char pad=' ';unsigned width=0;
        if(*format=='0'){pad='0';++format;}
        while(*format>='0' && *format<='9')width=width*10U+(unsigned)(*format++-'0');
        unsigned lng=*format=='l';if(lng)++format;
        char type=*format++;
        if(type=='s') {
            const char *s=va_arg(args,const char *);
            if(!s)s="(null)";
            while(*s)append(out,size,&n,*s++);
        } else if(type=='u' || type=='x' || type=='d') {
            uint32_t value;unsigned negative=0;
            if(type=='d') {
                int32_t v=lng?(int32_t)va_arg(args,long):(int32_t)va_arg(args,int);
                negative=v<0;value=negative?0U-(uint32_t)v:(uint32_t)v;
            } else value=lng?(uint32_t)va_arg(args,unsigned long):(uint32_t)va_arg(args,unsigned);
            char digits[10];unsigned count=0,base=type=='x'?16U:10U;
            do {unsigned d=value%base;digits[count++]=(char)(d<10?'0'+d:'a'+d-10);value/=base;}while(value);
            if(negative && pad=='0')append(out,size,&n,'-');
            while(width>count+negative){append(out,size,&n,pad);--width;}
            if(negative && pad!='0')append(out,size,&n,'-');
            while(count)append(out,size,&n,digits[--count]);
        } else {if(size)out[n<size?n:size-1]=0;return -1;}
    }
    if(size)out[n<size?n:size-1]=0;
    return n>INT_MAX?-1:(int)n;
}
int kg_format(char *out,size_t size,const char *format,...)
{
    va_list args;va_start(args,format);int n=kg_vformat(out,size,format,args);va_end(args);return n;
}
