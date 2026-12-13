/* 第六阶段 B1：定时器调制发送与光学回环自检，保留已验收基础功能。 */
#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "FlashStore.h"
#include "IRReceiver.h"
#include "IRTransmitter.h"
#include "IRTestPacket.h"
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
volatile uint16_t g_ir_test_started;
volatile uint16_t g_ir_test_ok;
volatile uint16_t g_ir_start_errors;
volatile uint32_t g_ir_tx_timing_errors;
volatile uint32_t g_ir_rx_overflows;

static void Fatal(uint16_t code)
{
    __disable_irq();
    IRTransmitter_Stop(); /* 驱动未初始化时直接返回；故障后停止载波。 */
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

/* 每2ms维护原接收，启动5秒后每3秒发送一次，总共5次，之后自动停止。
 * 自检成功需发出后的300ms内收到全部35个间隔匹配，不只检查RX是否增加。 */
static void IRTask(void *argument)
{
    TickType_t wake = xTaskGetTickCount();
    TickType_t next_test = wake + pdMS_TO_TICKS(5000u);
    TickType_t receive_deadline = wake;
    TickType_t now;
    IRReceiverStats rx;
    IRTransmitterStats tx;
    uint16_t received[IR_TEST_INTERVALS];
    uint16_t n;
    uint32_t serial, seen_serial = 0u;
    uint8_t waiting = 0u;
    (void)argument;
    for (;;) {
        IRReceiver_Poll();
        now = xTaskGetTickCount();
        IRReceiver_GetStats(&rx);
        IRTransmitter_GetStats(&tx);
        g_ir_tx_timing_errors = tx.timing_errors;
        g_ir_rx_overflows = rx.overflows;
        if (waiting && (int32_t)(now - receive_deadline) >= 0) { waiting = 0u; }
        if (waiting && rx.frames != seen_serial) {
            seen_serial = rx.frames;
            if (IRReceiver_CopyLatest(received, IR_TEST_INTERVALS, &n, &serial) &&
                serial == seen_serial && IRTestPacket_Matches(received, n)) {
                ++g_ir_test_ok;
                waiting = 0u;
            }
        }
        if (g_ir_test_started < 5u && (int32_t)(now - next_test) >= 0) {
            seen_serial = rx.frames;
            if (IRTransmitter_Start(g_ir_test_packet, IR_TEST_INTERVALS)) {
                waiting = 1u;
                receive_deadline = now + pdMS_TO_TICKS(300u);
            } else {
                ++g_ir_start_errors;
            }
            ++g_ir_test_started;
            next_test = now + pdMS_TO_TICKS(3000u);
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(2u));
    }
}

/* 仅OLED任务写屏，发送ISR和接收ISR均不访问I2C。 */
static void DisplayTask(void *argument)
{
    TickType_t wake = xTaskGetTickCount();
    IRReceiverStats rx;
    IRTransmitterStats tx;
    (void)argument;
    OLED_ShowString(1u, 1u, "STAGE6B1 TX E:0");
    OLED_ShowString(2u, 1u, "TX:0000 OK:0000");
    OLED_ShowString(3u, 1u, "RX:0000 N:0000");
    OLED_ShowString(4u, 1u, "B:0000 RUN:0000");
    OLED_ShowNum(4u, 3u, (uint16_t)(g_boot_count % 10000u));
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(200u));
        IRReceiver_GetStats(&rx);
        IRTransmitter_GetStats(&tx);
        g_ui_frames = (uint16_t)((g_ui_frames + 1u) % 10000u);
        OLED_ShowString(1u, 15u,
            (tx.timing_errors || rx.overflows || g_ir_start_errors) ? "Y" : "0");
        OLED_ShowNum(2u, 4u, (uint16_t)(tx.completed % 10000u));
        OLED_ShowNum(2u, 12u, g_ir_test_ok);
        OLED_ShowNum(3u, 4u, (uint16_t)(rx.frames % 10000u));
        OLED_ShowNum(3u, 11u, rx.intervals);
        OLED_ShowNum(4u, 12u, g_seconds);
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
    if (!IRTransmitter_Init()) { Fatal(21u); }
    if (xTaskCreate(IRTask, "IR_IO", 192u, 0, 4u, 0) != pdPASS) { Fatal(2u); }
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
