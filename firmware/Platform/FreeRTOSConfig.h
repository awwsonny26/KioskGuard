#ifndef KG_FREERTOS_CONFIG_H
#define KG_FREERTOS_CONFIG_H
#include <stdint.h>
extern uint32_t SystemCoreClock;
uint32_t kg_rtos_counter(void);
void kg_rtos_fatal(const char *reason);
void kg_rtos_assert(const char *file, unsigned line);
void kg_trace_switch(const char *name);
#define configENABLE_MPU 0
#define configCPU_CLOCK_HZ SystemCoreClock
#ifndef KG_TICK_HZ
#define KG_TICK_HZ 1000
#endif
#define configTICK_RATE_HZ KG_TICK_HZ
#define configUSE_PREEMPTION 1
#define configUSE_TIME_SLICING 1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configMAX_PRIORITIES 5
#define configMINIMAL_STACK_SIZE 80
#define configMAX_TASK_NAME_LEN 12
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD 1
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configSUPPORT_STATIC_ALLOCATION 0
#ifndef KG_OS_HEAP
#define KG_OS_HEAP 4800
#endif
#define configTOTAL_HEAP_SIZE KG_OS_HEAP
#define configUSE_MUTEXES 1
#define configUSE_RECURSIVE_MUTEXES 0
#define configUSE_COUNTING_SEMAPHORES 0
#define configUSE_TASK_NOTIFICATIONS 1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 1
#define configQUEUE_REGISTRY_SIZE 0
#define configUSE_TIMERS 0
#define configUSE_IDLE_HOOK 0
#define configUSE_TICK_HOOK 0
#define configUSE_MALLOC_FAILED_HOOK 1
#ifndef KG_STACK_CHECK
#define KG_STACK_CHECK 2
#endif
#define configCHECK_FOR_STACK_OVERFLOW KG_STACK_CHECK
#define configUSE_TRACE_FACILITY 1
#define configUSE_STATS_FORMATTING_FUNCTIONS 0
#define configGENERATE_RUN_TIME_STATS 1
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() ((void)0)
#define portGET_RUN_TIME_COUNTER_VALUE() kg_rtos_counter()
#define configUSE_NEWLIB_REENTRANT 0
#define configUSE_TICKLESS_IDLE 0
#define configASSERT(x) do {if(!(x))kg_rtos_assert(__FILE__,__LINE__);} while(0)
#define traceTASK_SWITCHED_IN() kg_trace_switch(pxCurrentTCB->pcTaskName)
/* Keep the HAL's SysTick wrapper as the vector; only the kernel implementation
 * receives this alternate name. SVC/PendSV use the official port handlers. */
#define SysTick_Handler kg_kernel_tick
#define INCLUDE_vTaskDelay 1
#define INCLUDE_xTaskDelayUntil 1
#define INCLUDE_vTaskSuspend 1
#define INCLUDE_xTaskGetSchedulerState 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_eTaskGetState 1
#define INCLUDE_vTaskDelete 0
#define INCLUDE_xTaskGetIdleTaskHandle 1
#endif
