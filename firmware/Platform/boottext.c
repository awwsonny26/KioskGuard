#include "board.h"
#include "textfmt.h"

int kg_boot_printf(const char *format,...)
{
    char text[256];va_list args;va_start(args,format);
    int n=kg_vformat(text,sizeof(text),format,args);va_end(args);
    if(n>0 && (unsigned)n<sizeof(text))HAL_UART_Transmit(&huart2,(uint8_t *)text,(uint16_t)n,100);
    return n;
}
