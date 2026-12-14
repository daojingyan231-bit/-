#ifndef GREE_VERIFY_H
#define GREE_VERIFY_H
#include "GreeProtocol.h"
#define GREE_VERIFY_WINDOW_MS 500u
/* 本版默认回放采到的包络间隔；设0可恢复B2名义编码路径用于对照。 */
#define GREE_TX_CAPTURE_TIMING 1u
enum {GREE_V_IDLE=0,GREE_V_WAIT,GREE_V_PASS,GREE_V_NONE,GREE_V_BAD,GREE_V_DIFF};
typedef struct {
    uint32_t started_ms,serial;
    const uint16_t *reference; /* 参考139项在窗口结束前必须保持不变。 */
    uint8_t expected[8],received[8];
    uint16_t count,max_diff_us,max_diff_index;
    uint8_t status,pending,decode_error;
} GreeVerify;
void GreeVerify_Init(GreeVerify *v);
uint8_t GreeVerify_Arm(GreeVerify *v,const uint8_t expected[8],
                       const uint16_t reference[139],uint32_t serial,uint32_t now);
void GreeVerify_Feed(GreeVerify *v,const uint16_t *raw,uint16_t count,
                     uint32_t serial,uint32_t now);
void GreeVerify_Tick(GreeVerify *v,uint32_t now);
#endif
