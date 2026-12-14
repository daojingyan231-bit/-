/* 格力发送诊断：原始包络回放、光学重收、八字节一致性与时长偏差。 */
#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "FlashStore.h"
#include "IRReceiver.h"
#include "IRTransmitter.h"
#include "IRTestPacket.h"
#include "GreeProtocol.h"
#include "GreeVerify.h"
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
static uint16_t captured_on[GREE_INTERVALS],captured_off[GREE_INTERVALS];
static GreeVerify verifier;
volatile uint8_t g_gree_vstatus,g_gree_verror,g_gree_vreceived[8];
volatile uint16_t g_gree_vcount,g_gree_vdiff,g_gree_vindex;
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
    uint16_t received[GREE_INTERVALS],n,j;
    uint8_t decoded[8],i,event,error;
    uint32_t serial,seen_serial=0u,decoded_serial=0u;
    uint8_t waiting=0u,copy_ok;
    (void)argument;
    CommandButtons_Init(keys,(uint32_t)wake);
    GreeVerify_Init(&verifier);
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
        /* 先重收本板格力发光，再阻止自身波形进入外部指令槽。 */
        if(verifier.status==GREE_V_WAIT && rx.frames!=verifier.serial){
            copy_ok=IRReceiver_CopyLatest(received,GREE_INTERVALS,&n,&serial);
            GreeVerify_Feed(&verifier,copy_ok?received:0,n,serial,(uint32_t)now);
        }
        GreeVerify_Tick(&verifier,(uint32_t)now);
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
                GreeVerify_Init(&verifier); /* 新外部原码不能沿用上一条发送的PASS。 */
                for(i=0u;i<8u;++i){
                    g_gree_last[i]=decoded[i];
                    if(GreeProtocol_Power(decoded))g_gree_on[i]=decoded[i];
                    else g_gree_off[i]=decoded[i];
                }
                for(j=0u;j<GREE_INTERVALS;++j){
                    if(GreeProtocol_Power(decoded))captured_on[j]=received[j];
                    else captured_off[j]=received[j];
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
#if GREE_TX_CAPTURE_TIMING
                for(j=0u;j<GREE_INTERVALS;++j)command_wave[j]=(event==1u)?captured_on[j]:captured_off[j];
                n=GREE_INTERVALS;
#else
                n=GreeProtocol_Encode(decoded,command_wave,GREE_INTERVALS);
#endif
                if(n==GREE_INTERVALS && GreeVerify_Arm(&verifier,decoded,command_wave,rx.frames,(uint32_t)now) &&
                   IRTransmitter_Start(command_wave,GREE_INTERVALS)){
                    for(i=0u;i<8u;++i)g_gree_last[i]=decoded[i];
                    g_gree_have_last=1u;g_gree_action=(event==1u)?3u:4u;
                    ++g_gree_sent; /* 启动计数，不代表物理空调已执行。 */
                    ignore_until=now+pdMS_TO_TICKS(500u);
                    manual_after=now+pdMS_TO_TICKS(5000u);
                }else {GreeVerify_Init(&verifier);++g_ir_start_errors;g_gree_action=8u;}
            }
        }
        g_gree_vstatus=verifier.status;g_gree_verror=verifier.decode_error;
        g_gree_vcount=verifier.count;g_gree_vdiff=verifier.max_diff_us;g_gree_vindex=verifier.max_diff_index;
        for(i=0u;i<8u;++i)g_gree_vreceived[i]=verifier.received[i];
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(2u));
    }
}

static void FillLine(char *line,const char *text)
{
    uint8_t i=0u;
    while(i<16u && text[i]){line[i]=text[i];++i;}
    while(i<16u)line[i++]=' ';
    line[16]=0;
}
static void PutNum(char *line,uint8_t pos,uint16_t value)
{
    uint8_t i;value%=10000u;
    for(i=0u;i<4u;++i){line[pos+3u-i]=(char)('0'+value%10u);value/=10u;}
}
static void HexAll(char line[17],const uint8_t bytes[8])
{
    static const char digits[]="0123456789ABCDEF";
    uint8_t i;
    for(i=0u;i<8u;++i){line[2u*i]=digits[bytes[i]>>4];line[2u*i+1u]=digits[bytes[i]&15u];}
    line[16]=0;
}
/* 每行仅在内容变化时写OLED，避免先写默认页再覆盖状态的闪动。 */
static void DisplayTask(void *argument)
{
    TickType_t wake=xTaskGetTickCount();
    IRReceiverStats rx;IRTransmitterStats tx;
    uint8_t data[8],i,row,col,last,on,off,action,error,temp,have_error,status,verror,changed;
    uint16_t sent,vcount,vdiff;
    char lines[4][17],shown[4][17]={{0}};
    (void)argument;
    for(;;){
        taskENTER_CRITICAL();
        for(i=0u;i<8u;++i)data[i]=g_gree_last[i];
        last=g_gree_have_last;on=g_gree_have_on;off=g_gree_have_off;
        action=g_gree_action;error=g_gree_decode_error;sent=g_gree_sent;
        status=g_gree_vstatus;verror=g_gree_verror;vcount=g_gree_vcount;vdiff=g_gree_vdiff;
        taskEXIT_CRITICAL();
        IRReceiver_GetStats(&rx);IRTransmitter_GetStats(&tx);
        have_error=(tx.timing_errors||rx.overflows||g_ir_start_errors)?1u:0u;
        if(!g_gree_ready || !last){
            FillLine(lines[0],!g_gree_ready?"6BV SELFTEST":"6BV WAIT ON/OFF");
            FillLine(lines[1],"TX:0000 OK:0000");PutNum(lines[1],3u,(uint16_t)tx.completed);PutNum(lines[1],11u,g_ir_test_ok);
            FillLine(lines[2],"RX:0000 N:0000");PutNum(lines[2],3u,(uint16_t)rx.frames);PutNum(lines[2],10u,rx.intervals);
            FillLine(lines[3],"B:0000 RUN:0000");PutNum(lines[3],2u,(uint16_t)g_boot_count);PutNum(lines[3],11u,g_seconds);
        }else{
            FillLine(lines[0],"6BV RX OFF--? E0");
            lines[0][4]=(action==3u||action==4u)?'T':'R';
            lines[0][8]=GreeProtocol_Power(data)?'N':'F';lines[0][9]=GreeProtocol_Power(data)?' ':'F';
            temp=GreeProtocol_TempC(data);
            lines[0][10]=temp?(char)('0'+temp/10u):'-';lines[0][11]=temp?(char)('0'+temp%10u):'-';
            lines[0][12]=temp?'C':'?';lines[0][15]=have_error?'Y':'0';
            HexAll(lines[1],data);
            if(status==GREE_V_PASS){FillLine(lines[2],"R V:PASS D:0000");PutNum(lines[2],11u,vdiff);}
            else{
                if(status==GREE_V_WAIT)FillLine(lines[2],"R V:WAIT N:0000");
                else if(status==GREE_V_NONE)FillLine(lines[2],"R V:NONE N:0000");
                else if(status==GREE_V_BAD){FillLine(lines[2],"R V:BAD0 N:0000");lines[2][7]=(char)('0'+verror);}
                else if(status==GREE_V_DIFF)FillLine(lines[2],"R V:DIFF N:0000");
                else FillLine(lines[2],"R V:IDLE N:0000");
                PutNum(lines[2],11u,vcount);
            }
#if !GREE_TX_CAPTURE_TIMING
            lines[2][0]='S';
#endif
            FillLine(lines[3],"ON:0 OFF:0 T:00");lines[3][3]=on?'1':'0';lines[3][9]=off?'1':'0';
            lines[3][13]=(char)('0'+(sent/10u)%10u);lines[3][14]=(char)('0'+sent%10u);
        }
        if(action==5u)FillLine(lines[0],"6BV NEED ON");
        if(action==6u)FillLine(lines[0],"6BV NEED OFF");
        if(action==7u){FillLine(lines[0],"6BV BAD E:0000");PutNum(lines[0],10u,error);}
        if(action==8u)FillLine(lines[0],"6BV TX START ERR");
        if(action==9u)FillLine(lines[0],"6BV WAIT 5 SEC");
        if(have_error)FillLine(lines[0],"6BV IO ERROR");
        for(row=0u;row<4u;++row){
            changed=0u;for(col=0u;col<17u;++col)if(lines[row][col]!=shown[row][col]){changed=1u;break;}
            if(changed){OLED_ShowString(row+1u,1u,lines[row]);for(col=0u;col<17u;++col)shown[row][col]=lines[row][col];}
        }
        g_ui_frames=(uint16_t)((g_ui_frames+1u)%10000u);
        g_oled_ok=OLED_IsHealthy();g_free_heap=xPortGetFreeHeapSize();if(!g_oled_ok)Fatal(4u);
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
