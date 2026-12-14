#ifndef IR_RECEIVER_H
#define IR_RECEIVER_H
#include "stm32f10x.h"

#define IR_RX_CAPACITY 1024u
#define IR_RX_GAP_US   30000u

typedef struct {
    uint32_t frames;
    uint32_t edges;
    uint32_t overflows;
    uint32_t rejected;
    uint16_t intervals;
    uint8_t level;
} IRReceiverStats;

/* Keil 调试器可观察最近一次有效捕获的原始包络间隔，单位 us。
 * 索引偶数是低电平持续时间，奇数是高电平；结尾的空闲间隔不存入。
 * 双缓冲只保留最新一段，不是协议解码、持久学习或完整历史记录。
 * 暂停目标后读取 g_ir_last_buffer / g_ir_last_count 及对应数组；继续前复位。 */
extern volatile uint16_t g_ir_raw_us[2][IR_RX_CAPACITY];
extern volatile uint8_t g_ir_last_buffer;
extern volatile uint16_t g_ir_last_count;
extern volatile uint32_t g_ir_frames;

uint8_t IRReceiver_Init(void);
void IRReceiver_Poll(void); /* 任务中每 2ms 调用，关闭空闲或异常长低电平段。 */
void IRReceiver_GetStats(IRReceiverStats *stats);
/* 最多复制192项，只有完整段能装入才返回1；不截断长段，不影响原始捕获。 */
uint8_t IRReceiver_CopyLatest(uint16_t *data, uint16_t capacity,
                             uint16_t *count, uint32_t *serial);
#endif
