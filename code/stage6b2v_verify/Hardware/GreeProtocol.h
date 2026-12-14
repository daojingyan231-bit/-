/* SPDX-License-Identifier: LGPL-2.1-or-later; reference/notice in NOTICE_GREE.md */
#ifndef GREE_PROTOCOL_H
#define GREE_PROTOCOL_H
#include <stdint.h>
#define GREE_STATE_BYTES 8u
#define GREE_INTERVALS 139u
/* 只识别Gree64两块格式，返回0成功，1参数/长度，2头部，3mark，
 * 4数据space，5中间010，6块间隔，7校验和。失败不改输出字节。 */
uint8_t GreeProtocol_Decode(const uint16_t *raw,uint16_t n,uint8_t out[8]);
/* 验证原字节校验和，原样编码，不猜测/修改电源、模式或未知位。 */
uint16_t GreeProtocol_Encode(const uint8_t data[8],uint16_t *raw,uint16_t capacity);
uint8_t GreeProtocol_Valid(const uint8_t data[8]);
uint8_t GreeProtocol_Power(const uint8_t data[8]);
uint8_t GreeProtocol_TempC(const uint8_t data[8]); /* F单位或非温度范围返回0 */
#endif
