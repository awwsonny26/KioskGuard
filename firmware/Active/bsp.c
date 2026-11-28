#include "guard.h"
#include "board.h"
#include "measure.h"
#include "rtos_support.h"
#include "textfmt.h"
#include <string.h>

static QF_MPOOL_EL(ByteEvent) bytes[32];
/* Records and commands share a size class. */
typedef union { Record record; Command command; } Message;
static QF_MPOOL_EL(Message) messages[10];
static QF_MPOOL_EL(Text) lines[6];
static StaticTask_t idle;
static StackType_t idle_stack[configMINIMAL_STACK_SIZE];
static unsigned peak[3];
volatile uint32_t kg_tx_lost, kg_rx_lost, kg_ore, kg_i2c_lost;
/* Hardware transmit descriptor. Wire retains immutable storage until TX_DONE. */
static const uint8_t *volatile tx_cursor;
static volatile size_t tx_remaining;
void vApplicationGetIdleTaskMemory(StaticTask_t **t,StackType_t **s,uint32_t *n) {
    *t=&idle; *s=idle_stack; *n=configMINIMAL_STACK_SIZE;
}
void kg_queue_sample(void) {
    QActive *roles[]={AO_Journal,AO_Wire,AO_Case};
    for(unsigned i=0;i<3;++i) {
        unsigned n=uxQueueMessagesWaitingFromISR(roles[i]->eQueue);
        if(n>peak[i])peak[i]=n;
    }
}
unsigned kg_queue_peak(unsigned i) {return peak[i];}
static void deliver_irq_events(BaseType_t *wake);
void vApplicationTickHook(void) {
    BaseType_t wake=pdFALSE;
    deliver_irq_events(&wake);
    QTIMEEVT_TICK_FROM_ISR(0,&wake,0);
    kg_queue_sample();
    portYIELD_FROM_ISR(wake);
}
Q_NORETURN Q_onError(char const *const module,int_t const id) {
    kg_rtos_assert(module,(unsigned)id);
    for(;;){}
}
void QF_onStartup(void) {}
void QF_onCleanup(void) {}
static bool send_byte(QActive *to,unsigned sig,uint8_t byte,BaseType_t *wake) {
    ByteEvent *e;
    Q_NEW_X_FROM_ISR(e,ByteEvent,1,sig);
    if(!e)return false;
    e->at=HAL_GetTick();e->byte=byte;
    return QACTIVE_POST_X_FROM_ISR(to,&e->super,2,wake,0);
}
/* A single-producer peripheral transfer. The AO sets the target length
 * before RXIE and the IRQ copies the complete register into an immutable event. */
static uint8_t rx_bytes[14];
static volatile unsigned rx_count,rx_goal;
void kg_receive_begin(unsigned count) {
    rx_count=0;rx_goal=count;I2C1->CR1|=I2C_CR1_RXIE;
}
static volatile bool frame_ready,tx_done;
static uint8_t serial_data[64];static volatile unsigned serial_head,serial_tail;
void I2C1_IRQHandler(void) {
    if(!(I2C1->CR1&I2C_CR1_RXIE) || !(I2C1->ISR&I2C_ISR_RXNE))return;
    uint8_t byte=(uint8_t)I2C1->RXDR;
    if(rx_count<sizeof(rx_bytes))rx_bytes[rx_count++]=byte;
    if(rx_count==rx_goal) {
        I2C1->CR1&=~I2C_CR1_RXIE;__DMB();frame_ready=true;
    }
}
static void deliver_irq_events(BaseType_t *wake) {
    static const QEvt done=QEVT_INITIALIZER(TX_DONE);
    if(frame_ready) {
        Frame *frame;Q_NEW_X_FROM_ISR(frame,Frame,1,I2C_FRAME);
        if(frame) {
            frame->count=rx_count;memcpy(frame->bytes,rx_bytes,rx_count);
            if(!QACTIVE_POST_X_FROM_ISR(AO_Case,&frame->super,2,wake,0))++kg_i2c_lost;
        } else ++kg_i2c_lost;
        frame_ready=false;
    }
    if(tx_done){tx_done=false;QACTIVE_POST_FROM_ISR(AO_Wire,&done,wake,0);}
    for(unsigned budget=0;budget<16 && serial_head!=serial_tail;++budget) {
        uint8_t ch=serial_data[serial_tail];serial_tail=(serial_tail+1U)%sizeof(serial_data);
        if(!send_byte(AO_Wire,RX_BYTE,ch,wake))++kg_rx_lost;
    }
}
void kg_uart_listen(void) {
    USART2->CR1|=USART_CR1_RXNEIE_RXFNEIE;
    USART2->CR3|=USART_CR3_EIE;
}
void kg_uart_send(char const *s,size_t n) {
    tx_cursor=(uint8_t const *)s;tx_remaining=n;
    USART2->ICR=USART_ICR_TCCF;
    USART2->CR1|=USART_CR1_TXEIE_TXFNFIE;
}
void kg_uart_irq(void) {
    uint32_t flags=USART2->ISR;
    if(flags&(USART_ISR_ORE|USART_ISR_FE|USART_ISR_NE)) {
        if(flags&USART_ISR_ORE)++kg_ore;
        ++kg_rx_lost;USART2->ICR=USART_ICR_ORECF|USART_ICR_FECF|USART_ICR_NECF;
    }
    if(flags&USART_ISR_RXNE_RXFNE) {
        uint8_t byte=(uint8_t)USART2->RDR;
        unsigned next=(serial_head+1U)%sizeof(serial_data);
        if(next==serial_tail)++kg_rx_lost;
        else {serial_data[serial_head]=byte;__DMB();serial_head=next;}
    }
    if((USART2->CR1&USART_CR1_TXEIE_TXFNFIE) && (flags&USART_ISR_TXE_TXFNF)) {
        USART2->TDR=*tx_cursor++;
        if(--tx_remaining==0) {
            USART2->CR1=(USART2->CR1&~USART_CR1_TXEIE_TXFNFIE)|USART_CR1_TCIE;
        }
    } else if((USART2->CR1&USART_CR1_TCIE) && (flags&USART_ISR_TC)) {
        USART2->CR1&=~USART_CR1_TCIE;USART2->ICR=USART_ICR_TCCF;
        tx_done=true;
    }
}
bool say(unsigned sig,const char *fmt,...) {
    Text *line=Q_NEW_X(Text,0,sig);
    if(!line){++kg_tx_lost;return false;}
    va_list args;va_start(args,fmt);
    int n=kg_vformat(line->text,sizeof(line->text),fmt,args);
    va_end(args);
    if(n<1 || (unsigned)n>=sizeof(line->text)){QF_gc(&line->super);++kg_tx_lost;return false;}
    if(!QACTIVE_POST_X(AO_Wire,&line->super,2,0)){++kg_tx_lost;return false;}
    return true;
}
void kg_platform_start(void) {
    kg_measure_init();kg_rtos_markers_init();
    case_board_init();
    QF_init();QF_poolInit(bytes,sizeof(bytes),sizeof(ByteEvent));
    QF_poolInit(messages,sizeof(messages),sizeof(Message));
    QF_poolInit(lines,sizeof(lines),sizeof(Text));
    journal_start();wire_start();case_start();
    say(TEXT,"BOOT project=KioskGuard lab=5 QP/C=8.1.6 FreeRTOS=11.1.0\r\n");
    QF_run();
}
void kg_platform_run(void) {}
