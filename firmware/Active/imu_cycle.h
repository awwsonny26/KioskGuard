#ifndef KG_IMU_CYCLE_H
#define KG_IMU_CYCLE_H
#include "imu.h"
#include <stdbool.h>
typedef enum { BUS_IDLE, REGISTER, VALUE, STOP_WRITE, READ_BYTES } BusPhase;
typedef struct {
    BusPhase phase;
    uint8_t stage,address,count,need;
    uint8_t payload[14];
    uint32_t due,started,period;
    kg_status result;
    bool configured;
} ImuCycle;
void imu_cycle_init(ImuCycle *bus);
bool imu_advance(ImuCycle *bus,uint32_t now,kg_motion *sample);
void imu_frame(ImuCycle *bus,uint8_t const *bytes,unsigned count);
void kg_receive_begin(unsigned count);
void imu_address(ImuCycle *bus,uint8_t address,uint32_t now);
#endif
