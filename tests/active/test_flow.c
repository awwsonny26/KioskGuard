#define _GNU_SOURCE
#include "guard.h"
#include "board.h"
#include "textfmt.h"
#include "record_store.h"
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/mman.h>
static uint32_t now;static unsigned seen[KG_DIAGNOSTIC+1], led, exports;
static bool near_level,have_tx,disconnected;
static bool user_button_pressed;
static int ax,az=8192,light=1250;
static char transcript[KG_DIAGNOSTIC+1][256];
volatile uint32_t kg_tx_lost,kg_rx_lost,kg_ore,kg_i2c_lost;
static QF_MPOOL_EL(ByteEvent) small[32];
typedef union {Record rec; Command cmd;} Payload;
static QF_MPOOL_EL(Payload) medium[10];static QF_MPOOL_EL(Text) large[6];
Q_NORETURN Q_onError(char const *const mod,int_t const id){fprintf(stderr,"CONTRACT %s %d\n",mod,id);abort();}
void QF_onCleanup(void){}
void QF_onStartup(void){}
void QF_onClockTick(void){}
uint32_t HAL_GetTick(void){return now;}
uint32_t kg_now_ms(void){return now;}
uint16_t kg_perf_ticks(void){return 0;}
void kg_uart_listen(void){}
void kg_receive_begin(unsigned n){(void)n;}
unsigned kg_queue_peak(unsigned i){(void)i;return 0;}
void meter_end(unsigned i,uint32_t a,uint16_t b,unsigned c){(void)i;(void)a;(void)b;(void)c;}
void meter_line(unsigned i,char *s,unsigned len){snprintf(s,len,"STAT name=test%u",i);}
void meter_system(char *s,unsigned len){snprintf(s,len,"SYSTEM");}
void meter_health(char *s,unsigned len,unsigned a,unsigned b,unsigned c){(void)a;(void)b;(void)c;snprintf(s,len,"HEALTH");}
void kg_os_report_request(void){}
bool kg_os_report_line(char *s,size_t len){(void)s;(void)len;return false;}
void kg_uart_send(char const *s,size_t n){
    assert(!have_tx && n==strlen(s));have_tx=true;
    if(!strncmp(s,"EVENT ",6)) {
        for(unsigned i=0;i<=KG_DIAGNOSTIC;++i){
            char field[64];snprintf(field,sizeof(field)," type=%s ",kg_event_name(i));
            if(strstr(s,field)){++seen[i];strcpy(transcript[i],s);break;}
        }
        fputs(s,stdout);
    }
    if(!strncmp(s,"EXPORT ",7)){unsigned slot;assert(sscanf(s,"EXPORT slot=%u",&slot)==1 && slot==exports);++exports;}
    if(!strncmp(s,"AUDIT ",6))fputs(s,stdout);
}
bool say(unsigned sig,const char *fmt,...){
    Text *e=Q_NEW_X(Text,0,sig);assert(e);
    va_list list;va_start(list,fmt);kg_vformat(e->text,sizeof(e->text),fmt,list);va_end(list);
    QACTIVE_POST(AO_Wire,&e->super,0);return true;
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *gpio,uint16_t pin){
    (void)gpio;
    if (pin == KG_PIR_PIN) return near_level ? GPIO_PIN_SET : GPIO_PIN_RESET;
    if (pin == User_Button_Pin) return user_button_pressed ? GPIO_PIN_RESET : GPIO_PIN_SET;
    return GPIO_PIN_SET;
}
void HAL_GPIO_TogglePin(GPIO_TypeDef *gpio,uint16_t pin){(void)gpio;(void)pin;++led;}
HAL_StatusTypeDef HAL_FLASH_Unlock(void){return HAL_OK;}
HAL_StatusTypeDef HAL_FLASH_Lock(void){return HAL_OK;}
static void pump(void) {
    static QEvt const done=QEVT_INITIALIZER(TX_DONE);
    QActive *roles[]={AO_Case,AO_Wire,AO_Journal};
    for(unsigned guard=0;guard<512;++guard) {
        if(have_tx){have_tx=false;QACTIVE_POST(AO_Wire,&done,0);}
        QActive *next=NULL;
        for(unsigned i=0;i<3;++i)if(roles[i]->eQueue.frontEvt.e){next=roles[i];break;}
        if(!next)return;
        QEvt const *e=QActive_get_(next);QASM_DISPATCH(next,e,next->prio);QF_gc(e);
    }
    abort();
}
static void byte(QActive *to,unsigned sig,uint8_t b) {
    ByteEvent *e=Q_NEW(ByteEvent,sig);e->byte=b;e->at=now;QACTIVE_POST(to,&e->super,0);
}
static void command(const char *s){
    while(*s){byte(AO_Wire,RX_BYTE,(uint8_t)*s++);pump();}
    byte(AO_Wire,RX_BYTE,'\n');pump();
}
static void memory(unsigned addr,size_t n){
    assert(mmap((void *)(uintptr_t)addr,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void *)(uintptr_t)addr);
}
static void elapsed(unsigned n){
    for(unsigned i=0;i<n;++i) {
        ++now;FLASH->SR=0;
        if(FLASH->CR&FLASH_CR_STRT){unsigned page=(FLASH->CR&FLASH_CR_PNB)>>FLASH_CR_PNB_Pos;memset((void *)(uintptr_t)(0x08000000+2048*page),255,2048);FLASH->CR&=~FLASH_CR_STRT;}
        ADC1->ISR=ADC_ISR_EOC;ADC1->DR=light;
        uint32_t cr=I2C1->CR2;I2C1->ISR=I2C_ISR_TXIS|I2C_ISR_STOPF;
        if((cr&I2C_CR2_START) && (disconnected || (cr&I2C_CR2_SADD)==0xd2))I2C1->ISR=I2C_ISR_NACKF;
        else if((cr&(I2C_CR2_START|I2C_CR2_RD_WRN))==(I2C_CR2_START|I2C_CR2_RD_WRN)) {
            unsigned len=(cr>>16)&255;uint8_t buf[14]={ax>>8,ax,0,0,az>>8,az};
            if(len==1)buf[0]=0x68;
            Frame *f=Q_NEW(Frame,I2C_FRAME);memcpy(f->bytes,buf,len);f->count=len;QACTIVE_POST(AO_Case,&f->super,0);
            I2C1->CR2&=~I2C_CR2_START;
        }
        QTIMEEVT_TICK(0);pump();
    }
}
static unsigned observed_time(kg_event_type type) {
    unsigned ts;
    const char *field = strstr(transcript[type], " t=");
    assert(field && sscanf(field, " t=%u", &ts) == 1);
    return ts;
}
static void require_event(kg_event_type type, unsigned previous, unsigned start,
                          unsigned deadline, const char *level) {
    assert(seen[type] == previous + 1);
    assert(observed_time(type) >= start && observed_time(type) - start <= deadline);
    assert(strstr(transcript[type], level));
}
static void exercise_modes(void) {
    for (unsigned cycle = 0; cycle < 60; ++cycle) {
        bool service = (cycle % 2) != 0;
        command(service ? "service on" : "service off");
        const char *severity = service ? "severity=INFO" : "severity=WARN";
        unsigned at = now, near = seen[KG_USER_NEAR], shock = seen[KG_BODY_SHOCK];
        near_level = true; ax = 16384;
        elapsed(80);
        require_event(KG_USER_NEAR, near, at, 200, "severity=INFO");
        require_event(KG_BODY_SHOCK, shock, at, 200, severity);
        ax = 0;
        elapsed(200);
        unsigned moved = seen[KG_BODY_MOVED];
        at = now; ax = 5792; az = 5792;
        elapsed(1200);
        require_event(KG_BODY_MOVED, moved, at, 1200, severity);
        ax = 0; az = 8192;
        elapsed(300);
        unsigned changed = seen[KG_LIGHT_CHANGED];
        light = 2200; elapsed(50); light = 1250; elapsed(400);
        assert(seen[KG_LIGHT_CHANGED] == changed);
        at = now; light = 2200; elapsed(500);
        require_event(KG_LIGHT_CHANGED, changed, at, 500, severity);
        light = 1250;
        elapsed(2300);
        assert(seen[KG_USER_NEAR] == near + 1);
        near_level = false;
        elapsed(100);
    }
    printf("PASS 30 CONTROL + 30 SERVICE: simultaneous PIR/2g, held HIGH >=5s, sustained tilt/light, rejected 50ms light, logical deadlines. %u logical ms.\n", now);
}
static void exercise_startup(bool missing_sensor)
{
    disconnected = missing_sensor;
    ax = missing_sensor ? 0 : 16384;
    elapsed(3000);
    assert(seen[KG_BASELINE_READY] == 0);
    assert(seen[KG_BODY_SHOCK] == 0 && seen[KG_BODY_MOVED] == 0);
    assert(seen[KG_LIGHT_CHANGED] == 0 && led >= 2);

    ax = 0;
    disconnected = false;
    elapsed(missing_sensor ? 3300 : 2100);
    assert(seen[KG_BASELINE_READY] == 1);
    assert(strstr(transcript[KG_BASELINE_READY], "mode=CONTROL"));

    unsigned pending = seen[KG_BASELINE_PENDING];
    user_button_pressed = true;
    elapsed(20);
    assert(seen[KG_BASELINE_PENDING] == pending);
    elapsed(80);
    assert(seen[KG_BASELINE_PENDING] == pending + 1);
    user_button_pressed = false;
    elapsed(2100);
    assert(seen[KG_BASELINE_READY] == 2);
    printf("PASS startup %s, delayed baseline, one debounced B1 request and CONTROL recovery; logical %u ms.\n",
           missing_sensor ? "missing sensor" : "unstable orientation", now);
}

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    memory(0x08007000,4096);memset((void*)0x08007000,255,4096);
    memory(0x40000000,0x30000);memory(0x50000000,0x10000);
    QF_init();QF_poolInit(small,sizeof(small),sizeof(ByteEvent));QF_poolInit(medium,sizeof(medium),sizeof(Payload));QF_poolInit(large,sizeof(large),sizeof(Text));
    journal_start();wire_start();case_start();
    if (argc == 2 && (!strcmp(argv[1], "startup-missing") || !strcmp(argv[1], "startup-unstable"))) {
        exercise_startup(!strcmp(argv[1], "startup-missing"));
        return 0;
    }
    elapsed(2200);
    assert(seen[KG_BASELINE_READY]==1 && led==2);
    if(argc==2 && !strcmp(argv[1],"matrix")){exercise_modes();return 0;}
    near_level=true;ax=16384;elapsed(100);
    assert(seen[KG_USER_NEAR]==1 && seen[KG_BODY_SHOCK]==1 && strstr(transcript[KG_BODY_SHOCK],"severity=WARN"));
    command("service on");assert(seen[KG_SERVICE_ON]==1);
    light=2200;elapsed(400);assert(seen[KG_LIGHT_CHANGED]==1 && strstr(transcript[KG_LIGHT_CHANGED],"severity=INFO"));
    ax=5792;az=5792;elapsed(1400);assert(seen[KG_BODY_MOVED]==1 && strstr(transcript[KG_BODY_MOVED],"mode=SERVICE"));
    disconnected=true;elapsed(500);assert(seen[KG_SENSOR_ERROR]==1);
    near_level=false;elapsed(30);near_level=true;elapsed(50);assert(seen[KG_USER_NEAR]==2);
    disconnected=false;elapsed(1200);assert(seen[KG_SENSOR_RECOVERED]==1);
    command("service off");command("invalid");assert(seen[KG_SERVICE_OFF]==1 && seen[KG_COMMAND_REJECTED]==1);
    command("audit save");elapsed(40);command("audit status");command("export");assert(exports==64);
    command("baseline");elapsed(2200);assert(seen[KG_BASELINE_READY]==2);
    assert(!kg_tx_lost && !kg_rx_lost);
    printf("PASS three product HSMs; %u logical ms, %u export rows; GPIO/UART/Flash/I2C model.\n",now,exports);
}
