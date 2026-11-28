/* KioskGuard's isolated kernel experiments. No product FR is inferred from them.
 * Modes:1mutex,2binary,3queue,4starvation,5stack,6heap,7notify+ISR. */
#include "board.h"
#include "measure.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"
#include "textfmt.h"
#include "rtos_support.h"
#ifndef KG_DIAG_STACK_WORDS
#define KG_DIAG_STACK_WORDS 320
#endif
static TaskHandle_t high,low,medium;
static SemaphoreHandle_t resource;
static QueueHandle_t event_queue;
static volatile uint32_t low_runs;
static volatile unsigned queue_drained;
static volatile unsigned notify_phase;
static uint32_t waits[30];
static void pause_ms(unsigned ms) {vTaskDelay(pdMS_TO_TICKS(ms)+1);}
static void spin_ms(unsigned ms)
{
    uint32_t start=HAL_GetTick();
    while((uint32_t)(HAL_GetTick()-start)<ms)__NOP();
}
static void done(void)
{
    kg_boot_printf("DIAG done mode=%u t=%lu heap_free=%u heap_min=%u\r\n",
       (unsigned)KG_DIAG_MODE,(unsigned long)HAL_GetTick(),
       (unsigned)xPortGetFreeHeapSize(),(unsigned)xPortGetMinimumEverFreeHeapSize());
    for(;;)vTaskSuspend(NULL);
}
static void low_task(void *arg)
{
    (void)arg;
    for(;;) {
#if KG_DIAG_MODE == 1 || KG_DIAG_MODE == 2
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        configASSERT(xSemaphoreTake(resource,portMAX_DELAY)==pdTRUE);
        xTaskNotifyGive(high);
        GPIOA->BSRR=GPIO_PIN_4;
        spin_ms(80);
        GPIOA->BSRR=(uint32_t)GPIO_PIN_4<<16;
        xSemaphoreGive(resource);
#elif KG_DIAG_MODE == 3
        /* The consumer starts after the producer's bounded full-queue wait. */
        pause_ms(50);
        uint32_t value;
        while(xQueueReceive(event_queue,&value,0)==pdTRUE)++queue_drained;
        xTaskNotifyGive(high);
        vTaskSuspend(NULL);
#elif KG_DIAG_MODE == 7
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        GPIOA->BSRR=GPIO_PIN_12;
        xTaskNotifyGive(high);
        GPIOA->BSRR=(uint32_t)GPIO_PIN_12<<16;
#else
        ++low_runs;
        GPIOA->ODR^=GPIO_PIN_4;
        vTaskDelay(1);
#endif
    }
}
static void medium_task(void *arg)
{
    (void)arg;
    for(;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        GPIOA->BSRR=GPIO_PIN_6;spin_ms(125);
        GPIOA->BSRR=(uint32_t)GPIO_PIN_6<<16;
    }
}
__attribute__((noinline)) static unsigned stack_work(void)
{
    volatile uint8_t bytes[512];unsigned total=0;
    for(unsigned i=0;i<sizeof(bytes);++i)bytes[i]=(uint8_t)(i^0x35);
    for(unsigned i=0;i<sizeof(bytes);++i)total+=bytes[i];
    /* Force the check at the deepest point rather than after frame unwinding. */
    vTaskDelay(1);
    return total;
}
static void high_task(void *arg)
{
    (void)arg;
#if KG_DIAG_MODE == 1 || KG_DIAG_MODE == 2
    for(unsigned i=0;i<30;++i) {
        xTaskNotifyGive(low);
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        uint32_t start=HAL_GetTick();
        GPIOA->BSRR=GPIO_PIN_7;
        xTaskNotifyGive(medium);
        configASSERT(xSemaphoreTake(resource,pdMS_TO_TICKS(1000))==pdTRUE);
        waits[i]=HAL_GetTick()-start;
        GPIOA->BSRR=(uint32_t)GPIO_PIN_7<<16;
        xSemaphoreGive(resource);
        kg_boot_printf("INVERSION kind=%s i=%u wait_ms=%lu\r\n",
          KG_DIAG_MODE==1?"mutex":"binary",i,(unsigned long)waits[i]);
        pause_ms(250);
    }
#elif KG_DIAG_MODE == 3
    unsigned kept=0,lost=0;uint32_t value;
    for(value=0;value<100;++value) {
        if(xQueueSend(event_queue,&value,0)==pdTRUE)++kept;else ++lost;
    }
    uint32_t start=HAL_GetTick();
    BaseType_t result=xQueueSend(event_queue,&value,pdMS_TO_TICKS(10));
    uint32_t elapsed=HAL_GetTick()-start;
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    kg_boot_printf("QUEUE produced=100 kept=%u lost=%u timeout=%u wait_ms=%lu drained=%u\r\n",
       kept,lost,result==errQUEUE_FULL,(unsigned long)elapsed,queue_drained);
#elif KG_DIAG_MODE == 4
    TaskStatus_t st[4];uint32_t total;
    for(unsigned i=0;i<30;++i) {
        uint32_t before=low_runs;
        UBaseType_t n=uxTaskGetSystemState(st,4,&total);
        uint32_t low_before=0,idle_before=0;
        for(unsigned j=0;j<n;++j) {
            if(st[j].xHandle==low)low_before=st[j].ulRunTimeCounter;
            if(st[j].xHandle==xTaskGetIdleTaskHandle())idle_before=st[j].ulRunTimeCounter;
        }
        GPIOA->BSRR=GPIO_PIN_7;spin_ms(200);GPIOA->BSRR=(uint32_t)GPIO_PIN_7<<16;
        uint32_t busy_runs=low_runs-before;
        n=uxTaskGetSystemState(st,4,&total);
        for(unsigned j=0;j<n;++j)if(st[j].xHandle==low || st[j].xHandle==xTaskGetIdleTaskHandle())
            kg_boot_printf("STARVE_RUNTIME i=%u task=%s delta_ms=%lu\r\n",i,st[j].pcTaskName,(unsigned long)(st[j].ulRunTimeCounter-(st[j].xHandle==low?low_before:idle_before)));
        before=low_runs;pause_ms(100);
        kg_boot_printf("STARVE i=%u busy_ms=200 low_busy=%lu low_recovery=%lu\r\n",i,(unsigned long)busy_runs,(unsigned long)(low_runs-before));
    }
#elif KG_DIAG_MODE == 5
    kg_boot_printf("STACK begin words=%u check=%u\r\n",(unsigned)KG_DIAG_STACK_WORDS,(unsigned)configCHECK_FOR_STACK_OVERFLOW);
    unsigned checksum=stack_work();
    kg_boot_printf("STACK survived checksum=%u free_min_words=%u\r\n",checksum,(unsigned)uxTaskGetStackHighWaterMark(NULL));
#elif KG_DIAG_MODE == 7
    for(unsigned i=0;i<30;++i) {
        xTaskNotifyGive(low);
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        GPIOA->BSRR=GPIO_PIN_11;__NOP();GPIOA->BSRR=(uint32_t)GPIO_PIN_11<<16;
        kg_boot_printf("NOTIFY kind=task i=%u t=%lu\r\n",i,(unsigned long)HAL_GetTick());
        pause_ms(20);
    }
    notify_phase=1;
    for(unsigned i=0;i<30;++i) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        GPIOA->BSRR=GPIO_PIN_12;__NOP();GPIOA->BSRR=(uint32_t)GPIO_PIN_12<<16;
        kg_boot_printf("NOTIFY kind=isr i=%u t=%lu\r\n",i,(unsigned long)HAL_GetTick());
    }
    notify_phase=0;
#endif
    done();
}
void kg_os_tick_event(void)
{
#if KG_DIAG_MODE == 7
    static unsigned ticks;
    if(notify_phase && ++ticks>=pdMS_TO_TICKS(50)) {
        ticks=0;GPIOA->BSRR=GPIO_PIN_11;
        BaseType_t woken=pdFALSE;vTaskNotifyGiveFromISR(high,&woken);
        GPIOA->BSRR=(uint32_t)GPIO_PIN_11<<16;portYIELD_FROM_ISR(woken);
    }
#endif
}
void kg_platform_start(void)
{
    kg_measure_init();kg_rtos_markers_init();
    kg_boot_printf("BOOT project=KioskGuard lab=4 diag=%u tick_hz=%u\r\n",(unsigned)KG_DIAG_MODE,(unsigned)configTICK_RATE_HZ);
    GPIO_InitTypeDef p={0};p.Pin=GPIO_PIN_4|GPIO_PIN_6|GPIO_PIN_7;p.Mode=GPIO_MODE_OUTPUT_PP;HAL_GPIO_Init(GPIOA,&p);
#if KG_DIAG_MODE == 6
    kg_boot_printf("HEAP create_queue items=4 bytes=64 total=%u\r\n",(unsigned)configTOTAL_HEAP_SIZE);
    event_queue=xQueueCreate(4,64);kg_rtos_fatal("heap_did_not_fail");
#else
#if KG_DIAG_MODE == 1
    resource=xSemaphoreCreateMutex();configASSERT(resource);
#elif KG_DIAG_MODE == 2
    resource=xSemaphoreCreateBinary();configASSERT(resource);xSemaphoreGive(resource);
#elif KG_DIAG_MODE == 3
    event_queue=xQueueCreate(4,sizeof(uint32_t));configASSERT(event_queue);
#endif
    configASSERT(xTaskCreate(high_task,"high",KG_DIAG_STACK_WORDS,NULL,3,&high)==pdPASS);
    configASSERT(xTaskCreate(low_task,"low",128,NULL,1,&low)==pdPASS);
#if KG_DIAG_MODE == 1 || KG_DIAG_MODE == 2
    configASSERT(xTaskCreate(medium_task,"medium",128,NULL,2,&medium)==pdPASS);
#endif
    vTaskStartScheduler();kg_rtos_fatal("scheduler");
#endif
}
void kg_platform_run(void) {for(;;){}}
