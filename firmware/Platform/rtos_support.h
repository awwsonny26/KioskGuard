#ifndef KG_RTOS_SUPPORT_H
#define KG_RTOS_SUPPORT_H
#include <stddef.h>
#include <stdbool.h>
void kg_rtos_tick(void);
void kg_rtos_rx_notify(void);
void kg_rtos_markers_init(void);
void kg_rtos_set_service(void *task);
void kg_os_report_request(void);
bool kg_os_report_line(char *out,size_t capacity);
void kg_os_lock_timeout(void);
#endif
