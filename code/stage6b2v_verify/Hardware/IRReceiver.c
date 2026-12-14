#include "IRReceiver.h"

volatile uint16_t g_ir_raw_us[2][IR_RX_CAPACITY];
volatile uint8_t g_ir_last_buffer = 1u;
volatile uint16_t g_ir_last_count;
volatile uint32_t g_ir_frames;
static volatile uint32_t edges, overflows, rejected;
static volatile uint16_t count, last_edge;
static volatile uint8_t capturing, active_buffer, last_level, overflowed;

/* 仅在中断中或已关闭中断时调用；发布后的缓冲区保持到下一段完成。 */
static void FinishCapture(uint8_t idle_high)
{
    if (idle_high && !overflowed && count >= 10u) {
        g_ir_last_buffer = active_buffer;
        g_ir_last_count = count;
        __DMB();
        ++g_ir_frames;
        active_buffer ^= 1u;
    } else {
        ++rejected;
    }
    capturing = 0u;
    count = 0u;
    overflowed = 0u;
}

uint8_t IRReceiver_Init(void)
{
    GPIO_InitTypeDef gpio;
    EXTI_InitTypeDef exti;
    TIM_TimeBaseInitTypeDef timer;
    RCC_ClocksTypeDef clocks;
    uint32_t timer_hz;
    RCC_GetClocksFreq(&clocks);
    timer_hz = clocks.PCLK1_Frequency;
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != 0u) { timer_hz *= 2u; }
    if (timer_hz < 1000000u || (timer_hz % 1000000u) != 0u ||
        (timer_hz / 1000000u) > 65536u) { return 0u; }

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    gpio.GPIO_Pin = GPIO_Pin_10;
    /* PB10 是 FT 引脚。5V 接收信号必须使用浮空数字输入，禁用内部上下拉。
     * MCU 必须已正常供电，接收器与 MCU 共地；不可换成任意非 FT 引脚。 */
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &gpio);

    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = (uint16_t)(timer_hz / 1000000u - 1u);
    timer.TIM_Period = 65535u;
    TIM_TimeBaseInit(TIM2, &timer);
    TIM_SetCounter(TIM2, 0u);
    TIM_Cmd(TIM2, ENABLE);

    GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource10);
    EXTI_StructInit(&exti);
    exti.EXTI_Line = EXTI_Line10;
    exti.EXTI_Mode = EXTI_Mode_Interrupt;
    exti.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    exti.EXTI_LineCmd = ENABLE;
    EXTI_ClearITPendingBit(EXTI_Line10);
    EXTI_Init(&exti);
    /* 主程序设置全部四位为抢占优先级。ISR 不调用任何 FreeRTOS API。 */
    NVIC_SetPriority(EXTI15_10_IRQn, 6u);
    NVIC_ClearPendingIRQ(EXTI15_10_IRQn);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
    return 1u;
}

void EXTI15_10_IRQHandler(void)
{
    uint16_t now, elapsed;
    uint8_t level;
    if (EXTI_GetITStatus(EXTI_Line10) == RESET) { return; }
    EXTI_ClearITPendingBit(EXTI_Line10);
    now = (uint16_t)TIM_GetCounter(TIM2);
    level = (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_10) != Bit_RESET) ? 1u : 0u;
    ++edges;
    if (capturing) {
        /* 两次边沿间隔低于 30ms；无符号减法允许 16 位计时器自然回绕。 */
        elapsed = (uint16_t)(now - last_edge);
        if (elapsed >= IR_RX_GAP_US) {
            FinishCapture(last_level);
        } else if (level != last_level) {
            if (count < IR_RX_CAPACITY) {
                g_ir_raw_us[active_buffer][count++] = elapsed;
            } else if (!overflowed) {
                overflowed = 1u;
                ++overflows;
            }
        } else {
            /* 已错过边沿或干扰；这一段不可作为有效原始波形使用。 */
            FinishCapture(0u);
        }
    }
    /* 首个下降沿开始采样，忽略遥控器发令前的不定长空闲时间。 */
    if (!capturing && level == 0u) {
        capturing = 1u;
        count = 0u;
        overflowed = 0u;
    }
    last_edge = now;
    last_level = level;
}

void IRReceiver_Poll(void)
{
    uint32_t saved = __get_PRIMASK();
    uint16_t now;
    __disable_irq();
    now = (uint16_t)TIM_GetCounter(TIM2);
    if (capturing && (uint16_t)(now - last_edge) >= IR_RX_GAP_US) {
        /* 高电平空闲结束一段；长低电平按异常丢弃，不能当成有效帧。 */
        FinishCapture(last_level);
    }
    __set_PRIMASK(saved);
}

void IRReceiver_GetStats(IRReceiverStats *stats)
{
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    stats->frames = g_ir_frames;
    stats->edges = edges;
    stats->overflows = overflows;
    stats->rejected = rejected;
    stats->intervals = g_ir_last_count;
    stats->level = (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_10) != Bit_RESET) ? 1u : 0u;
    __set_PRIMASK(saved);
}

uint8_t IRReceiver_CopyLatest(uint16_t *data, uint16_t capacity,
                             uint16_t *out_count, uint32_t *serial)
{
    uint16_t i, n;
    uint8_t index;
    uint32_t saved;
    if (data == 0 || out_count == 0 || serial == 0 || capacity == 0u || capacity > 192u) {
        return 0u;
    }
    saved = __get_PRIMASK();
    __disable_irq();
    n = g_ir_last_count;
    *out_count = n;
    *serial = g_ir_frames;
    if (n == 0u || n > capacity) { __set_PRIMASK(saved); return 0u; }
    index = g_ir_last_buffer;
    for (i = 0u; i < n; ++i) { data[i] = g_ir_raw_us[index][i]; }
    __set_PRIMASK(saved);
    return 1u;
}
