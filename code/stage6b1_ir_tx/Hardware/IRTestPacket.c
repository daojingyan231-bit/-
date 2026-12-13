#include "IRTestPacket.h"
/* 自定义实验包：2400/1200头部、0xA55A的16位脉冲距离编码及600us尾部。
 * 仅作收发自检；不是格力/NEC开关机命令，不代表目标空调一定忽略任意波形。
 * 测试时对准本项目接收头，避免对准家电。 */
const uint16_t g_ir_test_packet[IR_TEST_INTERVALS] = {
    2400u, 1200u, 600u, 1200u, 600u, 600u, 600u, 1200u, 600u, 600u, 600u, 600u, 600u, 1200u, 600u, 600u, 600u, 1200u, 600u, 600u, 600u, 1200u, 600u, 600u, 600u, 1200u, 600u, 1200u, 600u, 600u, 600u, 1200u, 600u, 600u, 600u
};

uint8_t IRTestPacket_Matches(const uint16_t *data, uint16_t count)
{
    uint16_t i;
    if (data == 0 || count != IR_TEST_INTERVALS) { return 0u; }
    for (i = 0u; i < count; ++i) {
        uint32_t expected = g_ir_test_packet[i];
        uint32_t measured = data[i];
        /* ±25% + 60us；吸收解调器整形及少量中断误差，不用于测量精度承诺。 */
        uint32_t tolerance = expected / 4u + 60u;
        if (measured + tolerance < expected || measured > expected + tolerance) { return 0u; }
    }
    return 1u;
}
