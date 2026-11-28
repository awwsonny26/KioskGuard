#include "board.h"
#include "bus.h"
#include "measure.h"
#ifdef KG_COMPARE_MEASURE
uint32_t kg_bus_fault_flags, kg_bus_fault_position;
static uint8_t *volatile rx_target;
static volatile unsigned rx_index, rx_count;
void I2C1_IRQHandler(void)
{
    if((I2C1->CR1&I2C_CR1_RXIE) && (I2C1->ISR&I2C_ISR_RXNE)) {
        uint8_t byte=(uint8_t)I2C1->RXDR;
        unsigned index=rx_index;
        if(index<rx_count) {
            rx_target[index]=byte;
            __DMB();
            rx_index=index+1U;
        }
    }
}
static kg_status await_rx(unsigned index,uint32_t start)
{
    for(;;) {
        if(I2C1->ISR&I2C_ISR_NACKF)return KG_NACK;
        if(rx_index>index)return KG_OK;
        if((uint32_t)(kg_now_us()-start)>=5000U)return KG_TIMEOUT;
    }
}
#endif
/* Register adapter for the Wokwi C0 model. HAL still owns peripheral init.
 * TXDR writes are separated because this model exposes TXIS before the prior
 * transmit event has consumed TXDR. RXDR must be consumed immediately. */
static void tx_settle(void)
{
    uint32_t before = SysTick->VAL;
    uint32_t ticks = 0;
    uint32_t period = SysTick->LOAD + 1;
    while (ticks < SystemCoreClock / 4000U) {
        uint32_t value = SysTick->VAL;
        ticks += before >= value ? before - value : before + period - value;
        before = value;
    }
}
static kg_status await_flag(uint32_t flag, uint32_t start)
{
    for (;;) {
        uint32_t status = I2C1->ISR;
        if (status & I2C_ISR_NACKF) return KG_NACK;
        if (status & flag) return KG_OK;
        if ((uint32_t)(kg_now_us() - start) >= 5000U) return KG_TIMEOUT;
    }
}
static void release_bus(kg_status status)
{
    if (status != KG_OK) {
        I2C1->CR2 |= I2C_CR2_STOP;
        I2C1->CR1 &= ~I2C_CR1_PE;
        I2C1->CR1 |= I2C_CR1_PE;
    }
    I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
    I2C1->CR2 = 0;
}
static kg_status transfer(uint8_t address, uint8_t *bytes, size_t count, bool receive)
{
    uint32_t start = kg_now_us();
    I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
#ifdef KG_COMPARE_MEASURE
    if(receive) {
        rx_target=bytes;rx_index=0;rx_count=(unsigned)count;
        I2C1->CR1|=I2C_CR1_RXIE;
    }
#endif
    I2C1->CR2 = ((uint32_t)address << 1) | ((uint32_t)count << 16) |
                I2C_CR2_AUTOEND | (receive ? I2C_CR2_RD_WRN : 0) | I2C_CR2_START;
    kg_status status = KG_OK;
    size_t i;
    for (i = 0; i < count; ++i) {
#ifdef KG_COMPARE_MEASURE
        status = receive ? await_rx((unsigned)i,start) : await_flag(I2C_ISR_TXIS,start);
#else
        status = await_flag(receive ? I2C_ISR_RXNE : I2C_ISR_TXIS, start);
#endif
        if (status != KG_OK) break;
#ifndef KG_COMPARE_MEASURE
        if (receive) bytes[i] = (uint8_t)I2C1->RXDR;
        else
#endif
        if(!receive) {
            I2C1->TXDR = bytes[i];
            tx_settle();
        }
    }
#ifdef KG_COMPARE_MEASURE
    if(receive)I2C1->CR1&=~I2C_CR1_RXIE;
#endif
    if (status == KG_OK) status = await_flag(I2C_ISR_STOPF, start);
#ifdef KG_COMPARE_MEASURE
    /* Keep the first timeout: a later intentional NACK must not replace it. */
    if (status == KG_TIMEOUT && kg_bus_fault_position == 0) {
        kg_bus_fault_flags = I2C1->ISR;
        /* bit16: receive; bits8..15: requested; bits0..7: consumed. */
        kg_bus_fault_position = (receive ? 0x10000U : 0U) | ((uint32_t)count << 8) | (uint32_t)i;
    }
#endif
    release_bus(status);
    return status;
}
static kg_status read_register(void *context, uint8_t address, uint8_t reg,
                               uint8_t *bytes, size_t count)
{
    (void)context;
    kg_status status = transfer(address, &reg, 1, false);
    return status == KG_OK ? transfer(address, bytes, count, true) : status;
}
static kg_status write_register(void *context, uint8_t address, uint8_t reg,
                                const uint8_t *bytes, size_t count)
{
    (void)context;
    if (count != 1) return KG_NACK;
    uint8_t packet[] = {reg, bytes[0]};
    return transfer(address, packet, 2, false);
}
kg_bus kg_platform_bus(void)
{
#ifdef KG_COMPARE_MEASURE
    /* This IRQ only moves bytes; it must not call FreeRTOS from priority0. */
    NVIC_SetPriority(I2C1_IRQn,0);
    NVIC_EnableIRQ(I2C1_IRQn);
#endif
    kg_bus bus = {NULL, read_register, write_register};
    return bus;
}
