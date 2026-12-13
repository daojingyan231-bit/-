#include "Delay.h"

/* 使用 DWT 周期计数器，不占用 SysTick，便于后续接入 RTOS。 */
#define DEMCR_REG     (*(volatile uint32_t *)0xE000EDFCu)
#define DWT_CTRL_REG  (*(volatile uint32_t *)0xE0001000u)
#define DWT_COUNT_REG (*(volatile uint32_t *)0xE0001004u)

void Delay_Init(void)
{
    SystemCoreClockUpdate();
    DEMCR_REG |= (1u << 24);
    DWT_COUNT_REG = 0u;
    DWT_CTRL_REG |= 1u;
}

void Delay_us(uint32_t us)
{
    uint32_t start = DWT_COUNT_REG;
    uint32_t cycles = us * (SystemCoreClock / 1000000u);
    while ((uint32_t)(DWT_COUNT_REG - start) < cycles) { __NOP(); }
}

void Delay_ms(uint32_t ms)
{
    while (ms != 0u) { Delay_us(1000u); --ms; }
}
