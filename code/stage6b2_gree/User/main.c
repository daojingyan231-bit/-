/* 第六阶段 B2：候选Gree64实码分析、临时开关机指令与手动单次发送。 */
#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "FlashStore.h"
#include "IRReceiver.h"
#include "IRTransmitter.h"
#include "IRTestPacket.h"
#include "GreeProtocol.h"
#include "CommandButtons.h"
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
volatile uint8_t g_gree_last[8];
volatile uint8_t g_gree_on[8], g_gree_off[8];
volatile uint8_t g_gree_have_last, g_gree_have_on, g_gree_have_off;
volatile uint8_t g_gree_action, g_gree_decode_error, g_gree_ready;
volatile uint16_t g_gree_received, g_gree_sent;
static uint16_t command_wave[GREE_INTERVALS]; /* 发送期间保持不变。 */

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

/* 模块调试输入：只把A0/A1短暂接GND，不接外部电源。 */
static void CommandInputs_Init(void)
{
    GPIO_InitTypeDef gpio;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    gpio.GPIO_Pin=GPIO_Pin_0|GPIO_Pin_1;
    gpio.GPIO_Mode=GPIO_Mode_IPU;
    gpio.GPIO_Speed=GPIO_Speed_2MHz;
    GPIO_Init(GPIOA,&gpio);
}

/* 先保留B1五次自检；20秒后只接收原指令，A0/A1消抖边沿触发一次发送。
 * 两个槽仅在RAM用于本台格力调试；不自动发出捕获数据、不写Flash学习码库。 */
static void IRTask(void *argument)
{
    TickType_t wake=xTaskGetTickCount();
    TickType_t startup=wake;
    TickType_t next_test=wake+pdMS_TO_TICKS(5000u);
    TickType_t receive_deadline=wake,ignore_until=wake,manual_after=wake;
    TickType_t now;
    IRReceiverStats rx;
    IRTransmitterStats tx;
    CommandButton keys[2];
    uint16_t received[GREE_INTERVALS],n;
    uint8_t decoded[8],i,event,error;
    uint32_t serial,seen_serial=0u,decoded_serial=0u;
    uint8_t waiting=0u;
    (void)argument;
    CommandButtons_Init(keys,(uint32_t)wake);
    for(;;){
        IRReceiver_Poll();
        now=xTaskGetTickCount();
        if(!g_gree_ready && (TickType_t)(now-startup)>=pdMS_TO_TICKS(20000u))g_gree_ready=1u;
        if(g_gree_action==9u && (int32_t)(now-manual_after)>=0)
            g_gree_action=g_gree_have_last?((g_gree_last[0]&8u)?1u:2u):0u;
        IRReceiver_GetStats(&rx);
        IRTransmitter_GetStats(&tx);
        g_ir_tx_timing_errors=tx.timing_errors;
        g_ir_rx_overflows=rx.overflows;
        if(waiting && (int32_t)(now-receive_deadline)>=0)waiting=0u;
        if(waiting && rx.frames!=seen_serial){
            seen_serial=rx.frames;
            if(IRReceiver_CopyLatest(received,GREE_INTERVALS,&n,&serial) &&
               serial==seen_serial && IRTestPacket_Matches(received,n)){
                ++g_ir_test_ok;waiting=0u;
            }
        }
        if(g_ir_test_started<5u && (int32_t)(now-next_test)>=0){
            seen_serial=rx.frames;
            if(IRTransmitter_Start(g_ir_test_packet,IR_TEST_INTERVALS)){
                waiting=1u;receive_deadline=now+pdMS_TO_TICKS(300u);
            }else ++g_ir_start_errors;
            ++g_ir_test_started;next_test=now+pdMS_TO_TICKS(3000u);
        }
        /* 自己发出的包在500ms内忽略，防止被当成外部新指令再入槽。 */
        if(!g_gree_ready || tx.busy || (int32_t)(now-ignore_until)<0){
            decoded_serial=rx.frames;
        }else if(rx.frames!=decoded_serial){
            decoded_serial=rx.frames;
            if(IRReceiver_CopyLatest(received,GREE_INTERVALS,&n,&serial) && serial==decoded_serial){
                error=GreeProtocol_Decode(received,n,decoded);
            }else error=1u;
            g_gree_decode_error=error;
            if(error==0u){
                for(i=0u;i<8u;++i){
                    g_gree_last[i]=decoded[i];
                    if(GreeProtocol_Power(decoded))g_gree_on[i]=decoded[i];
                    else g_gree_off[i]=decoded[i];
                }
                g_gree_have_last=1u;
                if(GreeProtocol_Power(decoded)){g_gree_have_on=1u;g_gree_action=1u;}
                else {g_gree_have_off=1u;g_gree_action=2u;}
                ++g_gree_received;
            }else g_gree_action=7u;
        }
        event=CommandButtons_Update(keys,
            GPIO_ReadInputDataBit(GPIOA,GPIO_Pin_0)?1u:0u,
            GPIO_ReadInputDataBit(GPIOA,GPIO_Pin_1)?1u:0u,(uint32_t)now);
        if(event && g_gree_ready){
            if(tx.busy || (int32_t)(now-manual_after)<0)g_gree_action=9u;
            else if((event==1u && !g_gree_have_on)||(event==2u && !g_gree_have_off)){
                g_gree_action=(event==1u)?5u:6u;
            }else{
                for(i=0u;i<8u;++i)decoded[i]=(event==1u)?g_gree_on[i]:g_gree_off[i];
                if(GreeProtocol_Encode(decoded,command_wave,GREE_INTERVALS)==GREE_INTERVALS &&
                   IRTransmitter_Start(command_wave,GREE_INTERVALS)){
                    for(i=0u;i<8u;++i)g_gree_last[i]=decoded[i];
                    g_gree_have_last=1u;g_gree_action=(event==1u)?3u:4u;
                    ++g_gree_sent; /* 启动计数，不代表物理空调已执行。 */
                    ignore_until=now+pdMS_TO_TICKS(500u);
                    manual_after=now+pdMS_TO_TICKS(5000u);
                }else {++g_ir_start_errors;g_gree_action=8u;}
            }
        }
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(2u));
    }
}

static void HexLine(char line[17],const uint8_t *bytes)
{
    static const char digits[]="0123456789ABCDEF";
    uint8_t i;
    for(i=0u;i<16u;++i)line[i]=' ';
    line[16]=0;
    for(i=0u;i<4u;++i){line[3u*i]=digits[bytes[i]>>4];line[3u*i+1u]=digits[bytes[i]&15u];}
}

/* 原始8字节始终保留；只有此任务写屏。短临界区取一致快照，写I2C在外。 */
static void DisplayTask(void *argument)
{
    TickType_t wake=xTaskGetTickCount();
    IRReceiverStats rx;
    IRTransmitterStats tx;
    uint8_t data[8],i,last,on,off,action,error,temp,have_error;
    uint16_t sent;
    char title[17],row2[17],row3[17],row4[17];
    (void)argument;
    for(;;){
        taskENTER_CRITICAL();
        for(i=0u;i<8u;++i)data[i]=g_gree_last[i];
        last=g_gree_have_last;on=g_gree_have_on;off=g_gree_have_off;
        action=g_gree_action;error=g_gree_decode_error;sent=g_gree_sent;
        taskEXIT_CRITICAL();
        IRReceiver_GetStats(&rx);IRTransmitter_GetStats(&tx);
        have_error=(tx.timing_errors||rx.overflows||g_ir_start_errors)?1u:0u;
        if(!g_gree_ready || !last){
            OLED_ShowString(1u,1u,(!g_gree_ready)?"6B2 SELFTEST    ":"6B2 WAIT ON/OFF ");
            OLED_ShowString(2u,1u,"TX:0000 OK:0000 ");
            OLED_ShowNum(2u,4u,(uint16_t)(tx.completed%10000u));
            OLED_ShowNum(2u,12u,g_ir_test_ok);
            OLED_ShowString(3u,1u,"RX:0000 N:0000  ");
            OLED_ShowNum(3u,4u,(uint16_t)(rx.frames%10000u));
            OLED_ShowNum(3u,11u,rx.intervals);
            OLED_ShowString(4u,1u,"B:0000 RUN:0000 ");
            OLED_ShowNum(4u,3u,(uint16_t)(g_boot_count%10000u));
            OLED_ShowNum(4u,12u,g_seconds);
        }else{
            for(i=0u;i<16u;++i)title[i]=' ';
            title[16]=0;
            title[0]='6';title[1]='B';title[2]='2';
            title[4]=(action==3u||action==4u)?'T':'R';title[5]='X';
            title[7]='O';title[8]=GreeProtocol_Power(data)?'N':'F';
            title[9]=GreeProtocol_Power(data)?' ':'F';
            temp=GreeProtocol_TempC(data);
            title[10]=temp?(char)('0'+temp/10u):'-';
            title[11]=temp?(char)('0'+temp%10u):'-';
            title[12]=temp?'C':'?';title[14]='E';title[15]=have_error?'Y':'0';
            HexLine(row2,data);HexLine(row3,data+4);
            for(i=0u;i<16u;++i)row4[i]=' ';
            row4[16]=0;
            row4[0]='O';row4[1]='N';row4[2]=':';row4[3]=on?'1':'0';
            row4[5]='O';row4[6]='F';row4[7]='F';row4[8]=':';row4[9]=off?'1':'0';
            row4[11]='T';row4[12]=':';row4[13]=(char)('0'+(sent/10u)%10u);row4[14]=(char)('0'+sent%10u);
            OLED_ShowString(1u,1u,title);OLED_ShowString(2u,1u,row2);
            OLED_ShowString(3u,1u,row3);OLED_ShowString(4u,1u,row4);
        }
        if(action==5u)OLED_ShowString(1u,1u,"6B2 NEED ON     ");
        if(action==6u)OLED_ShowString(1u,1u,"6B2 NEED OFF    ");
        if(action==7u){OLED_ShowString(1u,1u,"6B2 BAD E:0000  ");OLED_ShowNum(1u,11u,error);}
        if(action==8u)OLED_ShowString(1u,1u,"6B2 TX START ERR");
        if(action==9u)OLED_ShowString(1u,1u,"6B2 WAIT 5 SEC  ");
        if(have_error)OLED_ShowString(1u,1u,"6B2 IO ERROR    ");
        g_ui_frames=(uint16_t)((g_ui_frames+1u)%10000u);
        g_oled_ok=OLED_IsHealthy();g_free_heap=xPortGetFreeHeapSize();
        if(!g_oled_ok)Fatal(4u);
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(250u));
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
    CommandInputs_Init();
    if (xTaskCreate(IRTask, "IR_IO", 256u, 0, 4u, 0) != pdPASS) { Fatal(2u); }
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
