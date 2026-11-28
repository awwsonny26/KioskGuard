#include "guard.h"
#include "board.h"
#include "imu_cycle.h"
#include "measure.h"
#include "line.h"
#include "meters.h"
#include "textfmt.h"
#include <string.h>
typedef struct {
    QActive super;QTimeEvt pulse;
    kg_kiosk kiosk;kg_input input;kg_button button;ImuCycle bus;
    uint32_t adc_due,pir_due,policy_due;
    uint32_t next_sample,next_heart,ticks,adc_start;
    bool adc_pending,have_imu,have_adc,probe;uint32_t requested;
} Case;
static Case body;
QActive *const AO_Case=&body.super;
static ADC_HandleTypeDef adc;
static void adc_setup(void)
{
    __HAL_RCC_ADC_CLK_ENABLE();
    GPIO_InitTypeDef pin = {0};
    pin.Pin = GPIO_PIN_0;
    pin.Mode = GPIO_MODE_ANALOG;
    HAL_GPIO_Init(GPIOA, &pin);
    adc.Instance = ADC1;
    adc.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    adc.Init.Resolution = ADC_RESOLUTION_12B;
    adc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    adc.Init.ScanConvMode = ADC_SCAN_DISABLE;
    adc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    adc.Init.NbrOfConversion = 1;
    adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    adc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    adc.Init.Overrun = ADC_OVR_DATA_PRESERVED;
    adc.Init.SamplingTimeCommon1 = ADC_SAMPLETIME_160CYCLES_5;
    adc.Init.SamplingTimeCommon2 = ADC_SAMPLETIME_160CYCLES_5;
    adc.Init.TriggerFrequencyMode = ADC_TRIGGER_FREQ_LOW;
    if (HAL_ADC_Init(&adc) != HAL_OK) Error_Handler();
    ADC_ChannelConfTypeDef channel = {0};
    channel.Channel = ADC_CHANNEL_0;
    channel.Rank = ADC_REGULAR_RANK_1;
    channel.SamplingTime = ADC_SAMPLINGTIME_COMMON_1;
    if (HAL_ADC_ConfigChannel(&adc, &channel) != HAL_OK) Error_Handler();
    if (HAL_ADCEx_Calibration_Start(&adc) != HAL_OK) Error_Handler();
}
static QState monitoring(Case *me,QEvt const *e);
static QState control(Case *me,QEvt const *e);
static QState service(Case *me,QEvt const *e);
static void publish_records(Case *me) {
    kg_event current;
    while(kg_event_pop(&me->kiosk,&current)) {
        Record *record=Q_NEW_X(Record,0,RECORD);
        if(!record){++kg_tx_lost;continue;}
        record->event=current;record->baseline=me->kiosk.base_adc;
        QACTIVE_POST(AO_Journal,&record->super,0);
        QACTIVE_POST(AO_Wire,&record->super,0);
    }
}
static bool due(uint32_t *at,uint32_t now,uint32_t period) {
    if((int32_t)(now-*at)<0)return false;
    *at+=((now-*at)/period+1)*period;return true;
}
static void sample(Case *me) {
    uint32_t now=kg_now_ms();uint16_t imu_start=kg_perf_ticks();
    kg_input *in=&me->input;
    if(imu_advance(&me->bus,now,&in->motion)) {
        if(!me->have_imu)say(TEXT,"SELFTEST device=MPU6050 status=%s id_expected=0x68 range_g=4\r\n",kg_status_name(me->bus.result));
        meter_end(METER_IMU,now,imu_start,me->bus.period);
        in->imu_status=me->bus.result;in->imu_valid=me->bus.result==KG_OK;
        if(me->probe) {
            me->probe=false;
            char raw[29];for(unsigned i=0;i<14;++i)kg_format(raw+2*i,3,"%02x",me->input.motion.raw[i]);
            say(TEXT,"CAPTURE t=%u addr=0x%02x id=0x%02x status=%s raw=%s ax=%d ay=%d az=%d temp=%d\r\n",
                now,me->bus.address,me->bus.configured?0x68:0,kg_status_name(me->bus.result),raw,me->input.motion.ax,me->input.motion.ay,me->input.motion.az,me->input.motion.temperature);
            say(TEXT,"BUS_DONE t=%u wait_ms=%u status=%s\r\n",now,now-me->requested,kg_status_name(me->bus.result));
        }
        me->have_imu=true;in->imu_fresh=true;
    }
    if(due(&me->pir_due,now,20)) {
        uint16_t start=kg_perf_ticks();in->pir=HAL_GPIO_ReadPin(GPIOA,KG_PIR_PIN)==GPIO_PIN_SET;
        meter_end(METER_PIR,now,start,20);
    }
    if(me->adc_pending && ((ADC1->ISR&ADC_ISR_EOC) || now-me->adc_start>=3)) {
        in->adc_valid=(ADC1->ISR&ADC_ISR_EOC)!=0;
        if(in->adc_valid)in->adc=(uint16_t)ADC1->DR;
        if(!me->have_adc)say(TEXT,"SELFTEST device=LDR status=%s adc=%u\r\n",in->adc_valid?"READABLE":"ERROR",in->adc);
        in->adc_fresh=true;me->have_adc=true;me->adc_pending=false;
        GPIOA->BSRR=(uint32_t)KG_ADC_MARK_PIN<<16;
    }
    if(due(&me->adc_due,now,50)) {
        uint16_t start=kg_perf_ticks();GPIOA->BSRR=KG_ADC_MARK_PIN;
        ADC1->ISR=ADC_ISR_EOC|ADC_ISR_OVR;ADC1->CR|=ADC_CR_ADSTART;
        me->adc_start=now;me->adc_pending=true;meter_end(METER_ADC,now,start,50);
    }
    if(due(&me->policy_due,now,5)) {
        uint16_t start=kg_perf_ticks();
        if(kg_button_press(&me->button,HAL_GPIO_ReadPin(User_Button_GPIO_Port,User_Button_Pin)==GPIO_PIN_RESET,now))
            kg_request_baseline(&me->kiosk,now,in);
        if(me->have_adc && me->have_imu) {
            bool edge=in->pir && !me->kiosk.pir_previous;
            kg_kiosk_step(&me->kiosk,now,in);
            if(edge){GPIOA->BSRR=GPIO_PIN_7;__NOP();GPIOA->BSRR=(uint32_t)GPIO_PIN_7<<16;}
            in->adc_fresh=false;in->imu_fresh=false;publish_records(me);
        }
        meter_end(METER_POLICY,now,start,5);
    }
    if((int32_t)(now-me->next_sample)>=0) {
        me->next_sample=now+500;
        say(TEXT,"SAMPLE t=%u ax=%d ay=%d az=%d adc=%u pir=%u imu=%s ready=%u base_adc=%u mode=%s\r\n",
            now,in->motion.ax,in->motion.ay,in->motion.az,in->adc,in->pir,kg_status_name(in->imu_status),
            me->kiosk.ready,me->kiosk.base_adc,me->kiosk.service?"SERVICE":"CONTROL");
    }
    if((int32_t)(now-me->next_heart)>=0) {
        uint16_t start=kg_perf_ticks();me->next_heart+=1000;HAL_GPIO_TogglePin(Led_GPIO_Port,Led_Pin);
        say(TEXT,"tick %u t=%u\r\n",++me->ticks,now);meter_end(METER_HEART,now,start,1000);
    }
}
static QState initial(Case *me,QEvt const *e) {
    (void)e;kg_kiosk_init(&me->kiosk);imu_cycle_init(&me->bus);me->input.imu_status=me->bus.result;
    me->next_heart=kg_now_ms()+1000;
    QTimeEvt_armX(&me->pulse,1,1);return Q_TRAN(&control);
}
static QState monitoring(Case *me,QEvt const *e) {
    switch(e->sig) {
    case PULSE:sample(me);return Q_HANDLED();
    case I2C_FRAME: {
        Frame const *f=(Frame const *)e;imu_frame(&me->bus,f->bytes,f->count);return Q_HANDLED();
    }
    case LINE: {
        const char *cmd=((Command const *)e)->text;
        uint32_t now=kg_now_ms();
        if(!strcmp(cmd,"rate 5")||!strcmp(cmd,"rate 10")||!strcmp(cmd,"rate 20")) {
            me->bus.period=cmd[5]=='5'?5:cmd[5]=='1'?10:20;
            kg_emit(&me->kiosk,now,KG_DIAGNOSTIC,&me->input,me->bus.period*1000);
        } else if(!strcmp(cmd,"fault on")||!strcmp(cmd,"fault off")) {
            imu_address(&me->bus,!strcmp(cmd,"fault on")?0x69:0x68,now);
            kg_emit(&me->kiosk,now,KG_DIAGNOSTIC,&me->input,me->bus.address);
        } else if(!strcmp(cmd,"probe")) {
            me->probe=true;me->requested=now;
            if(me->bus.phase==BUS_IDLE)me->bus.due=now;
        } else kg_command(&me->kiosk,now,cmd,&me->input);
        publish_records(me);
        return Q_HANDLED();
    }
    default:return Q_SUPER(&QHsm_top);
    }
}
static QState control(Case *me,QEvt const *e) {
    if(e->sig==LINE && !strcmp(((Command const *)e)->text,"service on")) {
        kg_command(&me->kiosk,kg_now_ms(),"service on",&me->input);publish_records(me);return Q_TRAN(&service);
    }
    return Q_SUPER(&monitoring);
}
static QState service(Case *me,QEvt const *e) {
    if(e->sig==LINE && !strcmp(((Command const *)e)->text,"service off")) {
        kg_command(&me->kiosk,kg_now_ms(),"service off",&me->input);publish_records(me);return Q_TRAN(&control);
    }
    return Q_SUPER(&monitoring);
}
void case_board_init(void) {
    GPIO_InitTypeDef pin={.Pin=KG_PIR_PIN,.Mode=GPIO_MODE_INPUT,.Pull=GPIO_PULLDOWN};HAL_GPIO_Init(GPIOA,&pin);
    pin.Pin=User_Button_Pin;pin.Pull=GPIO_PULLUP;HAL_GPIO_Init(User_Button_GPIO_Port,&pin);
    pin.Pin=KG_ADC_MARK_PIN|GPIO_PIN_6|GPIO_PIN_7|GPIO_PIN_8;pin.Pull=GPIO_NOPULL;pin.Mode=GPIO_MODE_OUTPUT_PP;HAL_GPIO_Init(GPIOA,&pin);
    adc_setup();ADC1->ISR=ADC_ISR_ADRDY;ADC1->CR|=ADC_CR_ADEN;
}
void case_start(void) {
    static QEvtPtr queue[48];static uint32_t stack[224];
    QActive_ctor(AO_Case,Q_STATE_CAST(initial));QTimeEvt_ctorX(&body.pulse,AO_Case,PULSE,0);
    QActive_setAttr(AO_Case,TASK_NAME_ATTR,"Case");QActive_start(AO_Case,3,queue,Q_DIM(queue),stack,sizeof(stack),0);
}
