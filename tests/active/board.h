#include <stdlib.h>
#include "../../firmware/Platform/board.h"
#include "qpc.h"
#include <assert.h>
#undef NVIC_SetPriority
#undef NVIC_EnableIRQ
#undef NVIC_SystemReset
#define NVIC_SetPriority(...) ((void)0)
#define NVIC_EnableIRQ(...) ((void)0)
#define NVIC_SystemReset() abort()
#undef __NOP
#define __NOP() ((void)0)
#define __ISB() ((void)0)
#define TASK_NAME_ATTR 0
/* Native QP queues are real. POSIX has no per-AO stack. */
#define QActive_start(a,p,q,n,s,sz,arg) ((void)(s),QActive_start(a,p,q,n,NULL,0,arg))
#define QActive_setAttr(a,attr,name) ((void)(a))
