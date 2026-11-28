#!/bin/bash
set -eu
cd /workspace
q=firmware/Middlewares/qpc
mkdir -p tests/build/active
gcc -std=gnu11 -O1 -g -ffunction-sections -fdata-sections -Wl,--gc-sections -pthread \
  -Itests/active -Ifirmware/Active -I"$q/ports/posix-qv" -I"$q/include" \
  -Ifirmware/App -Ifirmware/Devices -Ifirmware/Platform -Ifirmware/Core/Inc \
  -Ifirmware/Drivers/STM32C0xx_HAL_Driver/Inc -Ifirmware/Drivers/CMSIS/Include \
  -Ifirmware/Drivers/CMSIS/Device/ST/STM32C0xx/Include -DSTM32C031xx -DUSE_HAL_DRIVER -DKG_TICK_HZ=1000 \
  -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast \
  tests/active/test_flow.c firmware/Active/{case,wire,journal,imu_cycle,record_store}.c \
  firmware/App/{kiosk,line}.c firmware/Devices/imu.c firmware/Platform/textfmt.c \
  "$q"/ports/posix-qv/qf_port.c "$q"/src/qf/*.c -o tests/build/active/test_flow
tests/build/active/test_flow
tests/build/active/test_flow matrix
tests/build/active/test_flow startup-missing
tests/build/active/test_flow startup-unstable
gcc -std=c11 -O2 -Wall -Wextra -Werror -Ifirmware/Active -Ifirmware/App tests/active/test_cut.c firmware/Active/record_store.c firmware/App/cadence.c -o tests/build/active/test_cut
tests/build/active/test_cut
gcc -std=gnu11 -O1 -ffunction-sections -Wl,--gc-sections -I"$q/ports/posix-qv" -I"$q/include" -Itests/active -Ifirmware/Active -Ifirmware/Devices -Ifirmware/App \
  -Ifirmware/Platform -Ifirmware/Core/Inc -Ifirmware/Drivers/STM32C0xx_HAL_Driver/Inc -Ifirmware/Drivers/CMSIS/Include \
  -Ifirmware/Drivers/CMSIS/Device/ST/STM32C0xx/Include -DSTM32C031xx -DUSE_HAL_DRIVER -DKG_TICK_HZ=1000 \
  -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast tests/active/test_late.c firmware/Active/imu_cycle.c -o tests/build/active/test_late
tests/build/active/test_late
