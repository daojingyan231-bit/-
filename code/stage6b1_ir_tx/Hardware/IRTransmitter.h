#ifndef IR_TRANSMITTER_H
#define IR_TRANSMITTER_H
#include "stm32f10x.h"
#define IR_TX_CARRIER_HZ 38000u
#define IR_TX_MAX_INTERVALS 1024u

typedef struct {
    uint32_t completed;
    uint32_t timing_errors;
    uint32_t carrier_hz;
    uint8_t busy;
} IRTransmitterStats;

uint8_t IRTransmitter_Init(void);
/* 数据从 mark 开始并以 mark 结束，间隔单位 us，100..30000，长度为奇数。
 * 指针指向的数据在发送结束之前必须保持有效且不被修改。仅任务调用。
 * 返回1=启动成功，0=未初始化/忙/参数不合法；不代表光学发送或空调已执行。 */
uint8_t IRTransmitter_Start(const uint16_t *durations, uint16_t count);
void IRTransmitter_Stop(void);
void IRTransmitter_GetStats(IRTransmitterStats *stats);
void TIM3_IRQHandler(void);
#endif
