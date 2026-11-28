#ifndef KG_TEXTFMT_H
#define KG_TEXTFMT_H
#include <stddef.h>
#include <stdarg.h>
int kg_vformat(char *out,size_t size,const char *format,va_list args);
int kg_format(char *out,size_t size,const char *format,...);
int kg_boot_printf(const char *format,...);
#endif
