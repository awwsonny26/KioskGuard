QP_DIR = Middlewares/qpc
C_INCLUDES := -IActive -I$(QP_DIR)/ports/freertos -I$(QP_DIR)/include $(C_INCLUDES)
C_DEFS += -DKG_QP
C_SOURCES := $(filter-out Core/Src/stm32c0xx_it.c App/audit.c Platform/rtos_support.c Platform/rtos_runtime.c Platform/bus.c Platform/nvflash.c Middlewares/FreeRTOS/portable/MemMang/heap_4.c,$(C_SOURCES))
C_SOURCES += $(wildcard Active/*.c) $(QP_DIR)/ports/freertos/qf_port.c
C_SOURCES += $(addprefix $(QP_DIR)/src/qf/,qep_hsm.c qf_act.c qf_qact.c qf_dyn.c qf_mem.c qf_time.c qf_defer.c qf_qeq.c)
LDSCRIPT = Active/kiosk.ld
