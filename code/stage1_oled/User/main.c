/* 第一阶段：只验证 STM32 + SSD1306 I2C OLED，不包含其他阶段功能。 */
#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"

/* 可在调试器查看：总线是否应答、OLED 七位地址、运行计数。 */
volatile uint8_t g_oled_ok;
volatile uint8_t g_oled_address;
volatile uint16_t g_run_count;

static void BoardLED_Init(void)
{
    GPIO_InitTypeDef gpio;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);
    GPIO_SetBits(GPIOC, GPIO_Pin_13);
    gpio.GPIO_Pin = GPIO_Pin_13;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOC, &gpio);
}

static void DisplayTitle(void)
{
    OLED_ShowString(1u, 1u, "STAGE1 OLED");
    OLED_ShowString(2u, 1u, "STM32F103C8T6");
    OLED_ShowString(3u, 1u, "I2C:PB8/PB9");
    OLED_ShowString(4u, 1u, "RUN:0000");
}

int main(void)
{
    Delay_Init();
    BoardLED_Init();
    g_oled_ok = OLED_Init();
    g_oled_address = OLED_GetAddress();
    if (g_oled_ok) { DisplayTitle(); }

    while (1) {
        if (!g_oled_ok) {
            /* 无应答时快闪；重新接好线并复位后再次检查。 */
            GPIO_ResetBits(GPIOC, GPIO_Pin_13);
            Delay_ms(100u);
            GPIO_SetBits(GPIOC, GPIO_Pin_13);
            Delay_ms(100u);
        } else {
            /* 正常时每秒计数一次，板载 PC13 灯慢闪。 */
            GPIO_ResetBits(GPIOC, GPIO_Pin_13);
            Delay_ms(500u);
            GPIO_SetBits(GPIOC, GPIO_Pin_13);
            Delay_ms(500u);
            g_run_count = (uint16_t)((g_run_count + 1u) % 10000u);
            OLED_ShowNum(4u, 5u, g_run_count);
            g_oled_ok = OLED_IsHealthy();
        }
    }
}
