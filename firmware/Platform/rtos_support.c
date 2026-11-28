#include "board.h"
#include "measure.h"
#include "FreeRTOS.h"
#include "task.h"
#include "rtos_support.h"
#include <stdio.h>
#include <string.h>
#include "textfmt.h"
#define snprintf kg_format
static TaskHandle_t service_task;
static uint32_t switches, lock_timeouts, span_range_errors, tick_count;
static unsigned os_line;
static bool os_pending, scheduler_ready;
static TaskStatus_t status[4];
static UBaseType_t status_count;
static uint32_t total_counter;
uint32_t kg_rtos_counter(void) {return HAL_GetTick();}
void kg_rtos_markers_init(void)
{
    GPIO_InitTypeDef p={0};
    p.Pin=GPIO_PIN_9|GPIO_PIN_10|GPIO_PIN_11|GPIO_PIN_12;
    p.Mode=GPIO_MODE_OUTPUT_PP;p.Pull=GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA,&p);
    p.Pin=GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_2;HAL_GPIO_Init(GPIOB,&p);
}
void kg_rtos_set_service(void *task) {service_task=task;}
void kg_rtos_rx_notify(void)
{
    if(service_task && scheduler_ready) {
        BaseType_t woken=pdFALSE;
        GPIOA->BSRR=GPIO_PIN_12;
        vTaskNotifyGiveFromISR(service_task,&woken);
        portYIELD_FROM_ISR(woken);
    }
}
void kg_os_lock_timeout(void) {taskENTER_CRITICAL();++lock_timeouts;taskEXIT_CRITICAL();}
void kg_trace_switch(const char *name)
{
    unsigned code=name[0]=='s'?(name[2]=='r'?2U:3U):name[0]=='j'?1U:name[0]=='h'?3U:name[0]=='m'?2U:name[0]=='l'?1U:0U;
    GPIOB->BSRR=((uint32_t)(~(code<<1)&6U)<<16)|((code<<1)&6U);
    static uint32_t previous_ms;
    uint32_t now=HAL_GetTick();
    if(switches && now-previous_ms>=65U)++span_range_errors;
    previous_ms=now;++switches;
    GPIOA->ODR^=GPIO_PIN_10;
}
/* Separate HAL milliseconds from the kernel tick. At100Hz, HAL still advances
 * at1kHz; every tenth SysTick calls the unmodified official kernel handler. */
void vPortSetupTimerInterrupt(void)
{
    SysTick->CTRL=0;SysTick->LOAD=SystemCoreClock/1000U-1U;
    SysTick->VAL=0;SysTick->CTRL=7;
    scheduler_ready=true;
}
void kg_kernel_tick(void);
__attribute__((weak)) void kg_os_tick_event(void) {}
void kg_rtos_tick(void)
{
    static unsigned divider;
    if(!scheduler_ready)return;
    if(++divider>=1000U/configTICK_RATE_HZ) {
        divider=0;GPIOB->BSRR=GPIO_PIN_0;
        kg_kernel_tick();++tick_count;kg_os_tick_event();
        GPIOB->BSRR=(uint32_t)GPIO_PIN_0<<16;
    }
}
void kg_os_report_request(void)
{
    if(os_pending)return;
    status_count=uxTaskGetSystemState(status,4,&total_counter);
    os_line=0;os_pending=true;
}
bool kg_os_report_line(char *out,size_t capacity)
{
    if(!os_pending)return false;
    if(os_line<status_count) {
        TaskStatus_t *s=&status[os_line++];
        snprintf(out,capacity,"TASK name=%s priority=%lu runtime_ms=%lu stack_free_words=%u state=%u\r\n",
          s->pcTaskName,(unsigned long)s->uxCurrentPriority,
          (unsigned long)s->ulRunTimeCounter,(unsigned)s->usStackHighWaterMark,(unsigned)s->eCurrentState);
    } else {
        os_pending=false;
        snprintf(out,capacity,"OS t=%lu total_ms=%lu tick_hz=%u ticks=%lu switches=%lu heap_total=%u free=%u min_free=%u msp_used=%u lock_timeout=%lu range_errors=%lu\r\n",
          (unsigned long)HAL_GetTick(),(unsigned long)total_counter,(unsigned)configTICK_RATE_HZ,
          (unsigned long)tick_count,(unsigned long)switches,(unsigned)configTOTAL_HEAP_SIZE,
          (unsigned)xPortGetFreeHeapSize(),(unsigned)xPortGetMinimumEverFreeHeapSize(),kg_stack_used(),
          (unsigned long)lock_timeouts,(unsigned long)span_range_errors);
    }
    return true;
}
static void fatal_byte(unsigned char value)
{
    unsigned guard=1000000;
    while(!(USART2->ISR&USART_ISR_TXE_TXFNF) && --guard){}
    if(guard)USART2->TDR=value;
}
static void fatal_text(const char *text)
{while(*text)fatal_byte((unsigned char)*text++);}
static void fatal_hex(uint32_t value)
{
    for(int shift=28;shift>=0;shift-=4)
        fatal_byte((unsigned char)"0123456789abcdef"[(value>>(unsigned)shift)&15U]);
}
/* The naked vector supplies the untouched exception frame and EXC_RETURN. */
__attribute__((used,externally_visible,noreturn))
void kg_rtos_hardfault(uint32_t *frame,uint32_t exception_return)
{
    __disable_irq();
    fatal_text("FATAL hardfault sp=");fatal_hex((uint32_t)(uintptr_t)frame);
    fatal_text(" exc=");fatal_hex(exception_return);
    uintptr_t address=(uintptr_t)frame;
    if(address>=0x20000000U && address<=0x20003000U-32U && !(address&3U)) {
        fatal_text(" pc=");fatal_hex(frame[6]);
        fatal_text(" lr=");fatal_hex(frame[5]);
        fatal_text(" xpsr=");fatal_hex(frame[7]);
    }
    fatal_text("\r\n");
    for(;;){}
}
void kg_rtos_fatal(const char *reason)
{
    __disable_irq();
    fatal_text("FATAL ");fatal_text(reason);fatal_text("\r\n");
    for(;;){}
}
void kg_rtos_assert(const char *file,unsigned line)
{
    __disable_irq();
    const char *name=file;
    for(const char *p=file;*p;++p)if(*p=='/')name=p+1;
    fatal_text("FATAL assert ");fatal_text(name);fatal_byte(':');
    unsigned divisor=1;
    while(line/divisor>=10U)divisor*=10U;
    do {fatal_byte((unsigned char)('0'+line/divisor));line%=divisor;divisor/=10U;} while(divisor);
    fatal_text("\r\n");
    for(;;){}
}
void vApplicationMallocFailedHook(void) {kg_rtos_fatal("malloc");}
void vApplicationStackOverflowHook(TaskHandle_t task,char *name)
{(void)task;(void)name;kg_rtos_fatal("stack");}
