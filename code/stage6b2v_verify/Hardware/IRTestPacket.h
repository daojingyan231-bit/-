#ifndef IR_TEST_PACKET_H
#define IR_TEST_PACKET_H
#include <stdint.h>
#define IR_TEST_INTERVALS 35u
extern const uint16_t g_ir_test_packet[IR_TEST_INTERVALS];
/* 比对所有35个包络间隔，不仅检查长度。容差用于低成本解调接收自检。 */
uint8_t IRTestPacket_Matches(const uint16_t *data, uint16_t count);
#endif
