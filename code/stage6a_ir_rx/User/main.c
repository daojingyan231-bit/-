/* 第六阶段 A：接收原遥控器包络，保留 OLED、FreeRTOS、计时、板载灯与 Flash。 */
#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "FlashStore.h"
#include "IRReceiver.h"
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

/* 接收维护优先级 4，每 2ms 检查结束间隔，不忙等、不在 ISR 内写屏。 */
static void IRTask(void *argument)
{
    TickType_t wake = xTaskGetTickCount();
    (void)argument;
    for (;;) {
        IRReceiver_Poll();
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(2u));
    }
}

/* 仅此任务操作 OLED，旧核心功能仍在，画面换成本阶段所需信息。 */
static void DisplayTask(void *argument)
{
    TickType_t wake = xTaskGetTickCount();
    IRReceiverStats ir;
    uint16_t seconds;
    (void)argument;
    OLED_ShowString(1u, 1u, "STAGE6A IR RX");
    OLED_ShowString(2u, 1u, "RX:0000 N:0000");
    OLED_ShowString(3u, 1u, "B:0000 RUN:0000");
    OLED_ShowString(4u, 1u, "E:0000 IN:1 O:0");
    OLED_ShowNum(3u, 3u, (uint16_t)(g_boot_count % 10000u));
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(200u));
        IRReceiver_GetStats(&ir);
        seconds = g_seconds;
        g_ui_frames = (uint16_t)((g_ui_frames + 1u) % 10000u);
        OLED_ShowNum(2u, 4u, (uint16_t)(ir.frames % 10000u));
        OLED_ShowNum(2u, 11u, ir.intervals);
        OLED_ShowNum(3u, 12u, seconds);
        OLED_ShowNum(4u, 3u, (uint16_t)(ir.edges % 10000u));
        OLED_ShowString(4u, 11u, ir.level ? "1" : "0");
        OLED_ShowString(4u, 15u, ir.overflows ? "Y" : "0");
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
    if (!IRReceiver_Init()) { Fatal(20u); }
    if (xTaskCreate(IRTask, "IR_RX", 128u, 0, 4u, 0) != pdPASS) { Fatal(2u); }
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
