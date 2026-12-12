#ifndef STAGE1_DELAY_H
#define STAGE1_DELAY_H
#include "stm32f10x.h"
void Delay_Init(void);
void Delay_us(uint32_t us);
void Delay_ms(uint32_t ms);
#endif
