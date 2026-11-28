#include "guard.h"
#include "board.h"
#include "line.h"
#include "measure.h"
#include "meters.h"
#include "rtos_support.h"
#include "textfmt.h"
#include <string.h>
typedef struct {
    QActive super;QTimeEvt poll;QEQueue pending;kg_line line;
    char tx[256];uint32_t bytes,drops_seen,commands,command_max,age_max;
    bool export_line;unsigned stats_row;bool stats;char previous[64];unsigned dispatch;
} Wire;
static Wire wire;
QActive *const AO_Wire=&wire.super;
void kg_uart_listen(void);
void kg_uart_send(char const *,size_t);
static QState idle(Wire *me,QEvt const *e);
static QState sending(Wire *me,QEvt const *e);
static QState initial(Wire *me,QEvt const *e) {
    (void)e;QTimeEvt_armX(&me->poll,1,0);return Q_TRAN(&idle);
}
static void command(Wire *me,char const *s) {
    if(!strcmp(s,"tasks")||!strcmp(s,"TASKS")||!strcmp(s,"STACK")||!strcmp(s,"stack"))kg_os_report_request();
    else if(!strcmp(s,"QSTAT")||!strcmp(s,"qstat")) {
        say(TEXT,"QSTAT sampled_peak_journal=%u sampled_peak_wire=%u sampled_peak_case=%u pool1_min=%u pool2_min=%u pool3_min=%u tx_drop=%u i2c_drop=%u\r\n",
            kg_queue_peak(0),kg_queue_peak(1),kg_queue_peak(2),QF_getPoolMin(1),QF_getPoolMin(2),QF_getPoolMin(3),kg_tx_lost,kg_i2c_lost);
    } else if(!strcmp(s,"stats")){if(!me->stats){me->stats_row=0;me->stats=true;}}
    else if(!strcmp(s,"health")) {
        char row[256];meter_health(row,sizeof(row),me->commands,me->command_max,me->age_max);say(TEXT,"%s",row);
    } else if(!strcmp(s,"rxdiag"))
        say(TEXT,"RXDIAG bytes=%u errors=%u drop=%u armfail=0 retry=0 pending=0 recorded=0 first=0 state=0 err=0 dispatch=%u line=%s ore=%u\r\n",
            me->bytes,kg_ore,kg_rx_lost,me->dispatch,me->previous,kg_ore);
    else if(!strcmp(s,"restart"))NVIC_SystemReset();
    else {
        Command *cmd=Q_NEW_X(Command,0,LINE);
        if(!cmd){++kg_rx_lost;return;}
        strcpy(cmd->text,s);
        bool journal=!strcmp(s,"audit save")||!strcmp(s,"audit status")||!strcmp(s,"audit retry")||!strcmp(s,"export");
        if(!QACTIVE_POST_X(journal?AO_Journal:AO_Case,&cmd->super,2,0))++kg_rx_lost;
    }
}
static QState connected(Wire *me,QEvt const *e) {
    if(e->sig==PULSE) {
        QTimeEvt_rearm(&me->poll,(KG_TICK_HZ+99)/100);
        char row[256];kg_uart_listen();
        if(kg_os_report_line(row,sizeof(row)))say(TEXT,"%s",row);
        else if(me->stats) {
            if(me->stats_row<METER_COUNT)meter_line(me->stats_row++,row,sizeof(row));
            else {meter_system(row,sizeof(row));me->stats=false;}
            say(TEXT,"%s",row);
        }
        return Q_HANDLED();
    }
    if(e->sig==RX_BYTE) {
        ByteEvent const *rx=(ByteEvent const *)e;
        ++me->bytes;
        if(me->drops_seen!=kg_rx_lost){me->drops_seen=kg_rx_lost;me->line.rejected=true;}
        kg_line_result result=kg_line_feed(&me->line,rx->byte);
        if(result!=KG_LINE_WAIT) {
            uint32_t delay=(HAL_GetTick()-rx->at)*1000;
            if(delay>me->command_max)me->command_max=delay;
            uint16_t t=kg_perf_ticks();uint32_t now=kg_now_ms();
            const char *s=result==KG_LINE_READY?me->line.text:"";
            if(strcmp(s,"rxdiag")) {
                strcpy(me->previous,s);me->dispatch=!strcmp(s,"stats")?1:!strcmp(s,"audit status")?2:!strcmp(s,"audit save")?3:!strcmp(s,"service on")?4:!strcmp(s,"service off")?5:0;
            }
            ++me->commands;command(me,s);meter_end(METER_CMD,now,t,0);
        }
        return Q_HANDLED();
    }
    return Q_SUPER(&QHsm_top);
}
static bool outgoing(QEvt const *e){return e->sig==TEXT||e->sig==RECORD||e->sig==EXPORT_ROW;}
static QState idle(Wire *me,QEvt const *e) {
    if(!outgoing(e))return Q_SUPER(&connected);
    uint32_t start_ms=kg_now_ms();uint16_t t=kg_perf_ticks();
    if(e->sig==RECORD) {
        kg_event const *r=&((Record const *)e)->event;
        uint32_t age=HAL_GetTick()-r->time;if(age>me->age_max)me->age_max=age;
        kg_format(me->tx,sizeof(me->tx),"EVENT seq=%u t=%u type=%s mode=%s severity=%s ax=%d ay=%d az=%d adc=%u metric=%d\r\n",
            r->number,r->time,kg_event_name(r->type),r->service?"SERVICE":"CONTROL",kg_severity(r),
            r->motion.ax,r->motion.ay,r->motion.az,r->adc,r->value);
    } else strcpy(me->tx,((Text const *)e)->text);
    me->export_line=e->sig==EXPORT_ROW;
    kg_uart_send(me->tx,strlen(me->tx));meter_end(METER_OUTPUT,start_ms,t,0);return Q_TRAN(&sending);
}
static QState sending(Wire *me,QEvt const *e) {
    if(outgoing(e)) {
        if(!QActive_defer(AO_Wire,&me->pending,e)) {
            ++kg_tx_lost;
            if(e->sig==EXPORT_ROW) {
                static QEvt const retry=QEVT_INITIALIZER(RETRY_ROW);QACTIVE_POST(AO_Journal,&retry,0);
            }
        }
        return Q_HANDLED();
    }
    if(e->sig==TX_DONE) {
        if(me->export_line) {
            static const QEvt next=QEVT_INITIALIZER(NEXT_ROW);QACTIVE_POST(AO_Journal,&next,0);
        }
        QActive_recall(AO_Wire,&me->pending);return Q_TRAN(&idle);
    }
    return Q_SUPER(&connected);
}
void wire_start(void) {
    static QEvtPtr queue[48],deferred[8];static uint32_t stack[320];
    QActive_ctor(AO_Wire,Q_STATE_CAST(initial));QEQueue_init(&wire.pending,deferred,Q_DIM(deferred));
    QTimeEvt_ctorX(&wire.poll,AO_Wire,PULSE,0);QActive_setAttr(AO_Wire,TASK_NAME_ATTR,"Wire");
    QActive_start(AO_Wire,2,queue,Q_DIM(queue),stack,sizeof(stack),0);
}
