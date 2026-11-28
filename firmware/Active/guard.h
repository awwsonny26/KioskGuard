#ifndef KIOSK_ACTIVE_H
#define KIOSK_ACTIVE_H
#include "qpc.h"
#include "kiosk.h"
enum {
    PULSE=Q_USER_SIG, RX_BYTE, RX_BAD, I2C_FRAME, TX_DONE, LINE, RECORD,
    TEXT, EXPORT_ROW, NEXT_ROW, RETRY_ROW, POLL_FLASH
};
typedef struct { QEvt super; uint32_t at; uint8_t byte; } ByteEvent;
typedef struct { QEvt super; uint8_t count,bytes[14]; } Frame;
typedef struct { QEvt super; char text[64]; } Command;
typedef struct { QEvt super; kg_event event; uint16_t baseline; } Record;
typedef struct { QEvt super; char text[256]; } Text;
extern QActive *const AO_Case, *const AO_Wire, *const AO_Journal;
void case_board_init(void);
void case_start(void);
void wire_start(void);
void journal_start(void);
bool say(unsigned signal, const char *format,...);
extern volatile uint32_t kg_tx_lost, kg_rx_lost, kg_ore, kg_i2c_lost;
void kg_queue_sample(void);
unsigned kg_queue_peak(unsigned role);
#endif
