#include "wokwi-api.h"
#include <stdint.h>
#include <stdbool.h>
/* Synthetic registers/GPIO/DAC only; no physical-sensor accuracy is inferred. */
static uint8_t regs[128],address;
static bool first,strobe;
static pin_t pir,adc,button,stim,clamp;
static uint32_t step,missing_until,unstable_until;
static bool exercise;
static void vector(int16_t x,int16_t z)
{
    regs[0x3b]=(uint8_t)(x>>8);regs[0x3c]=(uint8_t)x;
    regs[0x3d]=regs[0x3e]=0;
    regs[0x3f]=(uint8_t)(z>>8);regs[0x40]=(uint8_t)z;
}
static void light(unsigned value) {pin_dac_write(adc,5.0f*(float)value/4095.0f);}
static void changed(void) {strobe=!strobe;pin_write(stim,strobe);}
static void tick(void *unused)
{
    (void)unused;++step;
    if(unstable_until) {if(step*10<unstable_until)vector((step/10)%2?5793:-5793,5793);else {vector(0,8192);unstable_until=0;}}
    if(!exercise || step<400 || step>=60400)return; /* step is10ms; 30 cycles20s */
    unsigned pos=(step-400)%2000;
    switch(pos) {
      case 0:pin_write(pir,HIGH);vector(16384,8192);changed();break;
      case 5:vector(0,8192);changed();break;
      case 200:vector(5793,5793);changed();break;
      case 350:vector(0,8192);changed();break;
      case 400:light(4000);changed();break;
      case 460:light(1000);changed();break;
      case 500:pin_write(pir,LOW);changed();break;
      case 600:light(4000);changed();break;
      case 605:light(1000);changed();break;
      case 900:pin_write(pir,HIGH);vector(16384,8192);changed();break;
      case 905:vector(0,8192);changed();break;
      case 1050:vector(5793,5793);changed();break;
      case 1200:vector(0,8192);changed();break;
      case 1250:light(4000);changed();break;
      case 1310:light(1000);changed();break;
      case 1400:pin_write(pir,LOW);changed();break;
      case 1450:light(4000);changed();break;
      case 1455:light(1000);changed();break;
      case 1700:pin_write(button,LOW);changed();break;
      case 1710:pin_write(button,HIGH);changed();break;
    }
    /* One bounded bus clamp at the end of the product's own FR sequence. */
}
static void fault_tick(void *unused)
{
    (void)unused;
    if(get_sim_nanos()<614000000000ULL) {pin_mode(clamp,OUTPUT_LOW);pin_write(pir,HIGH);light(4000);}
    else {pin_mode(clamp,INPUT);pin_write(pir,LOW);light(1000);}
    changed();
}
static bool connect_device(void *ctx,uint32_t addr,bool read)
{(void)ctx;(void)addr;first=!read;return get_sim_nanos()/1000000ULL>=missing_until;}
static bool write_device(void *ctx,uint8_t b)
{(void)ctx;if(first){address=b;first=false;}else {if(address<128)regs[address]=b;++address;}return true;}
static uint8_t read_device(void *ctx)
{(void)ctx;return address<128?regs[address++]:0;}
void chip_init(void)
{
    regs[0x75]=0x68;vector(0,8192);
    missing_until=attr_read(attr_init("initial_missing_ms",0));
    unstable_until=attr_read(attr_init("initial_unstable_ms",0));
    if(unstable_until)vector(5793,5793);
    exercise=attr_read(attr_init("exercise",1))!=0;
    pir=pin_init("PIR",OUTPUT_LOW);adc=pin_init("ADC",ANALOG);light(1000);
    button=pin_init("BUTTON",OUTPUT_HIGH);stim=pin_init("STIM",OUTPUT_LOW);
    clamp=pin_init("CLAMP",INPUT);
    const i2c_config_t bus={.address=0x68,.scl=pin_init("SCL",INPUT_PULLUP),.sda=pin_init("SDA",INPUT_PULLUP),.connect=connect_device,.read=read_device,.write=write_device};i2c_init(&bus);
    const timer_config_t t={.callback=tick};timer_start(timer_init(&t),10000,true);
    const timer_config_t fault={.callback=fault_tick};
    timer_start(timer_init(&fault),610000000,false);
    timer_start(timer_init(&fault),614000000,false);
}
