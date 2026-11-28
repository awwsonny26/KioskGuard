#include "board.h"
#include "imu_cycle.h"
#include <string.h>
static const uint8_t registers[]={0x75,0x6b,0x1a,0x1c,0x1b,0x19,0x3b};
static const uint8_t settings[]= {0,1,2,8,0,4,0};
static void stop_bus(void) {
    I2C1->CR1 &= ~I2C_CR1_RXIE;
    I2C1->CR1 &= ~I2C_CR1_PE;
    I2C1->CR1 |= I2C_CR1_PE;
    I2C1->ICR=I2C_ICR_STOPCF|I2C_ICR_NACKCF;
    I2C1->CR2=0;
    GPIOA->BSRR=(uint32_t)GPIO_PIN_6<<16;
}
void imu_cycle_init(ImuCycle *b) {
    *b=(ImuCycle){.address=0x68,.period=20,.result=KG_TIMEOUT};
    NVIC_SetPriority(I2C1_IRQn,0);NVIC_EnableIRQ(I2C1_IRQn);
}
void imu_address(ImuCycle *b,uint8_t addr,uint32_t now) {
    stop_bus();b->address=addr;b->phase=BUS_IDLE;b->stage=0;b->configured=false;b->due=now;
}
void imu_frame(ImuCycle *b,uint8_t const *bytes,unsigned count) {
    if(b->phase==READ_BYTES && count==b->need){memcpy(b->payload,bytes,count);b->count=count;}
}
static bool failure(ImuCycle *b,uint32_t now,kg_status status) {
    stop_bus();b->phase=BUS_IDLE;b->result=status;b->configured=false;b->stage=0;b->due=now+1000;
    return true;
}
static int32_t word(const uint8_t *p) {
    return (int16_t)((uint16_t)p[0]<<8|p[1]);
}
bool imu_advance(ImuCycle *b,uint32_t now,kg_motion *sample) {
    uint32_t flags=I2C1->ISR;
    bool read=b->stage==0 || b->stage==6;
    if(b->phase!=BUS_IDLE) {
        if(flags&I2C_ISR_NACKF)return failure(b,now,KG_NACK);
        if(now-b->started>=12U+4U*(1000U/KG_TICK_HZ-1U))return failure(b,now,KG_TIMEOUT);
    }
    switch(b->phase) {
    case BUS_IDLE:
        if((int32_t)(now-b->due)<0)return false;
        b->started=now;b->count=0;b->need=b->stage==6?14:1;
        GPIOA->BSRR=GPIO_PIN_6;
        I2C1->ICR=I2C_ICR_NACKCF|I2C_ICR_STOPCF;
        I2C1->CR2=(b->address<<1)|((read?1U:2U)<<16)|I2C_CR2_AUTOEND|I2C_CR2_START;
        b->phase=REGISTER;break;
    case REGISTER:
        if(flags&I2C_ISR_TXIS) {I2C1->TXDR=registers[b->stage];b->phase=read?STOP_WRITE:VALUE;}
        break;
    case VALUE:
        if(flags&I2C_ISR_TXIS) {I2C1->TXDR=settings[b->stage];b->phase=STOP_WRITE;}
        break;
    case STOP_WRITE:
        if(!(flags&I2C_ISR_STOPF))break;
        I2C1->ICR=I2C_ICR_STOPCF;
        if(read) {
            b->phase=READ_BYTES;kg_receive_begin(b->need);
            I2C1->CR2=(b->address<<1)|(b->need<<16)|I2C_CR2_AUTOEND|I2C_CR2_RD_WRN|I2C_CR2_START;
        } else {++b->stage;b->phase=BUS_IDLE;}
        break;
    case READ_BYTES:
        if(!(flags&I2C_ISR_STOPF) || b->count!=b->need)break;
        I2C1->ICR=I2C_ICR_STOPCF;I2C1->CR1&=~I2C_CR1_RXIE;
        b->phase=BUS_IDLE;
        if(b->stage==0) {
            if(b->payload[0]!=0x68)return failure(b,now,KG_BAD_ID);
            ++b->stage;break;
        }
        memcpy(sample->raw,b->payload,14);
        sample->ax=word(b->payload)*1000/8192;
        sample->ay=word(b->payload+2)*1000/8192;
        sample->az=word(b->payload+4)*1000/8192;
        sample->temperature=word(b->payload+6)*1000/340+36530;
        b->due=b->started+b->period;b->result=KG_OK;b->configured=true;
        GPIOA->BSRR=(uint32_t)GPIO_PIN_6<<16;return true;
    }
    return false;
}
