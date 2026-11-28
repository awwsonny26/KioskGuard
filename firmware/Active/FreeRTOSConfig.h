#include "../Platform/FreeRTOSConfig.h"
#undef configSUPPORT_STATIC_ALLOCATION
#define configSUPPORT_STATIC_ALLOCATION 1
#undef configSUPPORT_DYNAMIC_ALLOCATION
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#undef configUSE_TICK_HOOK
#define configUSE_TICK_HOOK 1
#undef configUSE_MUTEXES
#define configUSE_MUTEXES 0
#undef configUSE_TASK_NOTIFICATIONS
#define configUSE_TASK_NOTIFICATIONS 0
