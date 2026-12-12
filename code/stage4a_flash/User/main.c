/* 第四阶段第一部分：验证内置 Flash 启动计数的掉电保留；保留 RTOS 三任务。 */
#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "FlashStore.h"
#include "FreeRTOS.h"
#include "task.h"

volatile uint32_t g_boot_count;
volatile uint32_t g_previous_boot;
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
    uint16_t seconds;
    (void)argument;
    OLED_ShowString(1u, 1u, "STAGE4A FLASH");
    OLED_ShowString(2u, 1u, "BOOT:0000");
    OLED_ShowString(3u, 1u, "PREV:0000");
    OLED_ShowString(4u, 1u, "RUN:0000");
    OLED_ShowNum(2u, 6u, (uint16_t)(g_boot_count % 10000u));
    OLED_ShowNum(3u, 6u, (uint16_t)(g_previous_boot % 10000u));
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(500u));
        /* 临界区只取快照，耗时的 I2C 写屏在临界区之外。 */
        taskENTER_CRITICAL();
        seconds = g_seconds;
        taskEXIT_CRITICAL();
        g_ui_frames = (uint16_t)((g_ui_frames + 1u) % 10000u);
        OLED_ShowNum(4u, 5u, seconds);
        g_oled_ok = OLED_IsHealthy();
        g_free_heap = xPortGetFreeHeapSize();
        if (!g_oled_ok) { Fatal(4u); }
    }
}

int main(void)
{
    GPIO_InitTypeDef gpio;
    FlashStoreResult store;
    uint16_t store_error;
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
    OLED_ShowString(1u, 1u, "FLASH CHECK");
    /* 只在调度器启动前写一次。测试期间复位即可，不需重烧录。 */
    store_error = FlashStore_RecordBoot(&store);
    if (store_error != 0u) { Fatal(store_error); }
    g_previous_boot = store.previous;
    g_boot_count = store.current;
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
