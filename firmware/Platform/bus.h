#ifndef KG_PLATFORM_BUS_H
#define KG_PLATFORM_BUS_H
#include "../Devices/imu.h"
kg_bus kg_platform_bus(void);
#ifdef KG_COMPARE_MEASURE
extern uint32_t kg_bus_fault_flags, kg_bus_fault_position;
#endif
#endif
