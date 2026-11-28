#ifndef KIOSK_METERS_H
#define KIOSK_METERS_H
#include <stdint.h>
enum { METER_CMD, METER_PIR, METER_ADC, METER_IMU, METER_POLICY, METER_AUDIT, METER_HEART, METER_OUTPUT, METER_COUNT };
void meter_end(unsigned id,uint32_t start_ms,uint16_t start_ticks,unsigned period_ms);
void meter_line(unsigned id,char *dst,unsigned len);
void meter_health(char *dst,unsigned len,unsigned cmd_n,unsigned cmd_max,unsigned age);
void meter_system(char *dst,unsigned len);
#endif
