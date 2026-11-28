#include "guard.h"
#include "board.h"
#include "record_store.h"
#include "textfmt.h"
#include "meters.h"
#include "measure.h"
#include <string.h>
#define BASE 0x08007000U
typedef struct {
    QActive super;QTimeEvt poll;kg_audit audit;StoreOp op;
    uint32_t started;unsigned offset,row,verify_cursor;
    bool exporting,retry,row_in_flight;
} Journal;
static Journal logbook;
QActive *const AO_Journal=&logbook.super;
static bool read_flash(void *unused,unsigned offset,void *p,size_t n) {
    (void)unused;if(offset>4096 || n>4096-offset)return false;
    memcpy(p,(const void *)(BASE+offset),n);return true;
}
static void mount(Journal *me) {
    kg_audit_io io={.read=read_flash};
    kg_audit_mount(&me->audit,io);
}
static void state_line(const kg_audit *a) {
    say(TEXT,"AUDIT gen=%u committed=%u near=%u shock=%u moved=%u light=%u errors=%u service_changes=%u busy=%u dirty=%u failed=%u invalid=%u coalesced=%u\r\n",
        a->generation,a->committed,a->totals.near,a->totals.shocks,a->totals.moves,a->totals.lights,
        a->totals.errors,a->totals.services,a->busy,a->dirty,a->failed,a->invalid,a->coalesced);
}
static void export_next(Journal *me) {
    if(!me->exporting || me->row_in_flight)return;
    uint8_t data[64];char hex[129];read_flash(0,me->row*64,data,sizeof(data));
    for(unsigned i=0;i<sizeof(data);++i)kg_format(hex+2*i,3,"%02x",data[i]);
    me->row_in_flight=say(EXPORT_ROW,"EXPORT slot=%u ok=1 data=%s\r\n",me->row,hex);

}
static QState available(Journal *me,QEvt const *e);
static QState writing(Journal *me,QEvt const *e);
static QState initial(Journal *me,QEvt const *e) {
    (void)e;mount(me);QTimeEvt_armX(&me->poll,1,0);return Q_TRAN(&available);
}
static QState store(Journal *me,QEvt const *e) {
    switch(e->sig) {
    case RECORD: {
        Record const *r=(Record const *)e;kg_audit_event(&me->audit,&r->event,r->baseline);return Q_HANDLED();
    }
    case RETRY_ROW:me->row_in_flight=false;return Q_HANDLED();
    case NEXT_ROW:
        if(me->row_in_flight) {
            me->row_in_flight=false;
            if(++me->row==64)me->exporting=false;
            export_next(me);
        }
        return Q_HANDLED();
    case LINE: {
        const char *s=((Command const *)e)->text;
        if(!strcmp(s,"export")){if(!me->exporting){me->row=0;me->exporting=true;export_next(me);}}
        else {
            if(!strcmp(s,"audit save"))kg_audit_request(&me->audit);
            if(!strcmp(s,"audit retry"))me->retry=true;
            state_line(&me->audit);
        }
        return Q_HANDLED();
    }
    default:return Q_SUPER(&QHsm_top);
    }
}
static QState available(Journal *me,QEvt const *e) {
    if(e->sig!=POLL_FLASH)return Q_SUPER(&store);
    QTimeEvt_rearm(&me->poll,1);export_next(me);
    if(me->retry) {
        kg_audit_totals totals=me->audit.totals;mount(me);me->audit.totals=totals;
        kg_audit_request(&me->audit);me->retry=false;
    }
    uint32_t now=kg_now_ms();uint16_t ticks=kg_perf_ticks();
    me->op=record_next(&me->audit,&me->offset);
    if(me->op==STORE_NONE)return Q_HANDLED();
    if((FLASH->SR&(FLASH_SR_BSY1|FLASH_SR_CFGBSY)) || HAL_FLASH_Unlock()!=HAL_OK) {
        record_complete(&me->audit,me->op,false);state_line(&me->audit);return Q_HANDLED();
    }
    GPIOA->BSRR=GPIO_PIN_8;
    FLASH->SR=FLASH_FLAG_ALL_ERRORS|FLASH_SR_EOP;
    if(me->op==STORE_PAGE) {
        FLASH->CR=(FLASH->CR&~FLASH_CR_PNB)|((14U+me->audit.page)<<FLASH_CR_PNB_Pos)|FLASH_CR_PER|FLASH_CR_STRT;
    } else {
        uint32_t words[2];memcpy(words,me->audit.image+me->audit.cursor,8);
        volatile uint32_t *dest=(volatile uint32_t *)(BASE+me->offset);
        FLASH->CR|=FLASH_CR_PG;dest[0]=words[0];__ISB();dest[1]=words[1];
    }
    me->started=HAL_GetTick();me->verify_cursor=0;meter_end(METER_AUDIT,now,ticks,0);return Q_TRAN(&writing);
}
static QState writing(Journal *me,QEvt const *e) {
    if(e->sig!=POLL_FLASH)return Q_SUPER(&store);
    QTimeEvt_rearm(&me->poll,1);export_next(me);
    bool ok=!(FLASH->SR&FLASH_FLAG_ALL_ERRORS);
    if(FLASH->SR&(FLASH_SR_BSY1|FLASH_SR_CFGBSY)) {
        if(HAL_GetTick()-me->started<100)return Q_HANDLED();
        record_complete(&me->audit,me->op,false);state_line(&me->audit);
        GPIOA->BSRR=(uint32_t)GPIO_PIN_8<<16;return Q_TRAN(&available);
    }
    FLASH->CR&=~(FLASH_CR_PG|FLASH_CR_PER);HAL_FLASH_Lock();
    const uint8_t *p=(const uint8_t *)(BASE+me->offset);
    if(me->op==STORE_WORD)ok=ok && !memcmp(p,me->audit.image+me->audit.cursor,8);
    else if(ok) {
        for(unsigned i=0;i<64;++i)if(p[me->verify_cursor+i]!=0xff){ok=false;break;}
        me->verify_cursor+=64;if(ok && me->verify_cursor<KG_AUDIT_PAGE)return Q_HANDLED();
    }
    uint32_t before=me->audit.committed;record_complete(&me->audit,me->op,ok);
    GPIOA->BSRR=(uint32_t)GPIO_PIN_8<<16;
    if(!ok)state_line(&me->audit);
    if(before!=me->audit.committed) {
        uint32_t event_time;memcpy(&event_time,me->audit.image+36,4);
        uint32_t now=HAL_GetTick();say(TEXT,"COMMIT t=%u gen=%u event_t=%u latency_ms=%u\r\n",now,me->audit.committed,event_time,now-event_time);
    }
    return Q_TRAN(&available);
}
void journal_start(void) {
    static QEvtPtr queue[20];static uint32_t stack[192];
    QActive_ctor(AO_Journal,Q_STATE_CAST(initial));QTimeEvt_ctorX(&logbook.poll,AO_Journal,POLL_FLASH,0);
    QActive_setAttr(AO_Journal,TASK_NAME_ATTR,"Journal");QActive_start(AO_Journal,1,queue,Q_DIM(queue),stack,sizeof(stack),0);
}
