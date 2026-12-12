#ifndef STAGE1_OLED_H
#define STAGE1_OLED_H
#include "stm32f10x.h"
/* 本阶段只支持 SSD1306 128x64 I2C 屏，固定 PB8=SCL、PB9=SDA。 */
uint8_t OLED_Init(void);
uint8_t OLED_GetAddress(void); /* 返回 7 位地址 0x3C 或 0x3D */
uint8_t OLED_IsHealthy(void);
void OLED_ShowString(uint8_t line, uint8_t column, const char *text);
void OLED_ShowNum(uint8_t line, uint8_t column, uint16_t value);
#endif
