/* 第三阶段：用现有 OLED 与 PC13 灯验证 FreeRTOS，不模拟温湿度数据。 */
#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "FreeRTOS.h"
#include "task.h"

volatile uint16_t g_seconds;
volatile uint16_t g_ui_frames;
volatile uint16_t g_led_edges;
volatile uint8_t g_oled_ok;
volatile uint16_t g_fault_code;
volatile size_t g_free_heap;

static void Fatal(uint16_t code)
{
    __disable_irq();
    g_fault_code = code;
    if (OLED_IsHealthy()) {
        OLED_ShowString(1u, 1u, "FATAL ERROR     ");
        OLED_ShowString(2u, 1u, "CODE:           ");
        OLED_ShowNum(2u, 6u, code);
    }
    for (;;) {
        GPIO_ResetBits(GPIOC, GPIO_Pin_13);
        Delay_ms(100u);
        GPIO_SetBits(GPIOC, GPIO_Pin_13);
        Delay_ms(100u);
    }
}

/* 周期 1 秒：维护真实软件运行计时。 */
static void ClockTask(void *argument)
{
    TickType_t wake = xTaskGetTickCount();
    (void)argument;
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1000u));
        g_seconds = (uint16_t)((g_seconds + 1u) % 10000u);
    }
}

/* 周期 500 ms：翻转 PC13 板载灯，记录实际翻转次数。 */
static void LedTask(void *argument)
{
    TickType_t wake = xTaskGetTickCount();
    uint8_t on = 0u;
    (void)argument;
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(500u));
        on ^= 1u;
        GPIO_WriteBit(GPIOC, GPIO_Pin_13, on ? Bit_RESET : Bit_SET);
        g_led_edges = (uint16_t)((g_led_edges + 1u) % 10000u);
    }
}

/* 仅此任务操作 OLED，避免多个任务交错操作 I2C。 */
static void DisplayTask(void *argument)
{
    TickType_t wake = xTaskGetTickCount();
    uint16_t seconds, edges;
    (void)argument;
    OLED_ShowString(1u, 1u, "FREERTOS RUN");
    OLED_ShowString(2u, 1u, "SYS:0000 UI:0000");
    OLED_ShowString(3u, 1u, "LED:0000");
    OLED_ShowString(4u, 1u, "SENSOR:PENDING");
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(500u));
        /* 临界区只取快照，耗时的 I2C 写屏在临界区之外。 */
        taskENTER_CRITICAL();
        seconds = g_seconds;
        edges = g_led_edges;
        taskEXIT_CRITICAL();
        g_ui_frames = (uint16_t)((g_ui_frames + 1u) % 10000u);
        OLED_ShowNum(2u, 5u, seconds);
        OLED_ShowNum(2u, 13u, g_ui_frames);
        OLED_ShowNum(3u, 5u, edges);
        g_oled_ok = OLED_IsHealthy();
        g_free_heap = xPortGetFreeHeapSize();
        if (!g_oled_ok) { Fatal(4u); }
    }
}

int main(void)
{
    GPIO_InitTypeDef gpio;
    Delay_Init();
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);
    GPIO_SetBits(GPIOC, GPIO_Pin_13);
    gpio.GPIO_Pin = GPIO_Pin_13;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOC, &gpio);
    /* 四个有效优先级位全部用于抢占优先级。 */
    NVIC_SetPriorityGrouping(3u);
    g_oled_ok = OLED_Init();
    if (!g_oled_ok) { Fatal(1u); }
    OLED_ShowString(1u, 1u, "RTOS STARTING");
    if (xTaskCreate(ClockTask, "Clock", 128u, 0, 3u, 0) != pdPASS) { Fatal(2u); }
    if (xTaskCreate(LedTask, "LED", 128u, 0, 2u, 0) != pdPASS) { Fatal(2u); }
    if (xTaskCreate(DisplayTask, "OLED", 256u, 0, 1u, 0) != pdPASS) { Fatal(2u); }
    vTaskStartScheduler();
    Fatal(3u); /* 调度器正常启动后不会返回。 */
    return 0;
}

void vApplicationMallocFailedHook(void) { Fatal(5u); }
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    Fatal(6u);
}
void App_AssertFailed(const char *file, unsigned long line)
{
    (void)file;
    (void)line;
    Fatal(7u);
}
