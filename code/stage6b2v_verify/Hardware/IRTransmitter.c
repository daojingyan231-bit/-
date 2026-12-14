#include "IRTransmitter.h"

static const uint16_t * volatile sequence;
static volatile uint16_t length, position;
static volatile uint8_t initialized, busy;
static volatile uint32_t completed, timing_errors;
static uint16_t carrier_pulse;
static uint32_t actual_carrier_hz;

/* PA8/TIM1_CH1：硬件产生载波；CCR1=0 时输出保持低，停止发光。 */
static void Carrier(uint8_t enabled)
{
    TIM_SetCompare1(TIM1, enabled ? carrier_pulse : 0u);
}

static void StopLocked(void)
{
    Carrier(0u);
    TIM_ITConfig(TIM3, TIM_IT_CC1, DISABLE);
    TIM_Cmd(TIM3, DISABLE);
    TIM_ClearITPendingBit(TIM3, TIM_IT_CC1);
    busy = 0u;
}

uint8_t IRTransmitter_Init(void)
{
    RCC_ClocksTypeDef clocks;
    GPIO_InitTypeDef gpio;
    TIM_TimeBaseInitTypeDef timer;
    TIM_OCInitTypeDef output;
    uint32_t carrier_clock, envelope_clock, period;
    RCC_GetClocksFreq(&clocks);
    carrier_clock = clocks.PCLK2_Frequency;
    envelope_clock = clocks.PCLK1_Frequency;
    if ((RCC->CFGR & RCC_CFGR_PPRE2) != 0u) { carrier_clock *= 2u; }
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != 0u) { envelope_clock *= 2u; }
    period = (carrier_clock + IR_TX_CARRIER_HZ / 2u) / IR_TX_CARRIER_HZ;
    if (period < 3u || period > 65536u || envelope_clock < 1000000u ||
        (envelope_clock % 1000000u) != 0u || envelope_clock / 1000000u > 65536u) {
        return 0u;
    }
    carrier_pulse = (uint16_t)(period / 3u); /* 约 1/3 占空比，减少持续驱动电流。 */
    actual_carrier_hz = carrier_clock / period;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_TIM1, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    /* 先置低，完整初始化 PWM 后再切换 AF 输出；DAT 不输出5V。 */
    GPIO_ResetBits(GPIOA, GPIO_Pin_8);
    gpio.GPIO_Pin = GPIO_Pin_8;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio);

    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = 0u;
    timer.TIM_Period = (uint16_t)(period - 1u);
    TIM_TimeBaseInit(TIM1, &timer);
    TIM_OCStructInit(&output);
    output.TIM_OCMode = TIM_OCMode_PWM1;
    output.TIM_OutputState = TIM_OutputState_Enable;
    output.TIM_OCPolarity = TIM_OCPolarity_High;
    output.TIM_Pulse = 0u;
    output.TIM_OCIdleState = TIM_OCIdleState_Reset;
    TIM_OC1Init(TIM1, &output);
    TIM_OC1PreloadConfig(TIM1, TIM_OCPreload_Disable);
    TIM_CtrlPWMOutputs(TIM1, ENABLE);
    TIM_Cmd(TIM1, ENABLE);
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &gpio);

    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = (uint16_t)(envelope_clock / 1000000u - 1u);
    timer.TIM_Period = 65535u;
    TIM_TimeBaseInit(TIM3, &timer);
    TIM_OCStructInit(&output);
    output.TIM_OCMode = TIM_OCMode_Timing;
    output.TIM_OutputState = TIM_OutputState_Disable;
    TIM_OC1Init(TIM3, &output);
    TIM_ITConfig(TIM3, TIM_IT_CC1, DISABLE);
    TIM_Cmd(TIM3, DISABLE);
    TIM_ClearITPendingBit(TIM3, TIM_IT_CC1);
    NVIC_SetPriority(TIM3_IRQn, 5u); /* 高于接收 IRQ6，ISR 不调用 RTOS API。 */
    NVIC_ClearPendingIRQ(TIM3_IRQn);
    NVIC_EnableIRQ(TIM3_IRQn);
    initialized = 1u;
    return 1u;
}

uint8_t IRTransmitter_Start(const uint16_t *durations, uint16_t count)
{
    uint16_t i;
    uint32_t saved;
    if (!initialized || durations == 0 || count < 3u || count > IR_TX_MAX_INTERVALS ||
        (count & 1u) == 0u) { return 0u; }
    for (i = 0u; i < count; ++i) {
        if (durations[i] < 100u || durations[i] > 30000u) { return 0u; }
    }
    saved = __get_PRIMASK();
    __disable_irq();
    if (busy) { __set_PRIMASK(saved); return 0u; }
    sequence = durations;
    length = count;
    position = 0u;
    busy = 1u;
    TIM_Cmd(TIM3, DISABLE);
    TIM_SetCounter(TIM3, 0u);
    TIM_SetCompare1(TIM3, durations[0]);
    TIM_ClearITPendingBit(TIM3, TIM_IT_CC1);
    NVIC_ClearPendingIRQ(TIM3_IRQn);
    TIM_SetCounter(TIM1, 0u);
    Carrier(1u);
    TIM_ITConfig(TIM3, TIM_IT_CC1, ENABLE);
    TIM_Cmd(TIM3, ENABLE);
    __set_PRIMASK(saved);
    return 1u;
}

void TIM3_IRQHandler(void)
{
    uint16_t deadline, now, next;
    if (TIM_GetITStatus(TIM3, TIM_IT_CC1) == RESET) { return; }
    TIM_ClearITPendingBit(TIM3, TIM_IT_CC1);
    if (!busy) { return; }
    deadline = (uint16_t)TIM_GetCapture1(TIM3);
    now = (uint16_t)TIM_GetCounter(TIM3);
    /* 超过80us的包络服务延迟则中止；不把明显失时的序列算作完成。 */
    if ((uint16_t)(now - deadline) > 80u) {
        ++timing_errors;
        StopLocked();
        return;
    }
    ++position;
    if (position >= length) {
        StopLocked();
        ++completed;
        return;
    }
    Carrier((position & 1u) == 0u ? 1u : 0u);
    next = (uint16_t)(deadline + sequence[position]);
    TIM_SetCompare1(TIM3, next); /* 累加绝对比较点，避免逐段累积 ISR 延迟。 */
}

void IRTransmitter_Stop(void)
{
    uint32_t saved;
    if (!initialized) { return; }
    saved = __get_PRIMASK();
    __disable_irq();
    StopLocked();
    __set_PRIMASK(saved);
}

void IRTransmitter_GetStats(IRTransmitterStats *stats)
{
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    stats->completed = completed;
    stats->timing_errors = timing_errors;
    stats->carrier_hz = actual_carrier_hz;
    stats->busy = busy;
    __set_PRIMASK(saved);
}
