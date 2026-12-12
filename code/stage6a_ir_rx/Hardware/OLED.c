#include "OLED.h"
#include "OLED_Font.h"
#include "Delay.h"

#define SCL_PIN GPIO_Pin_8
#define SDA_PIN GPIO_Pin_9
static uint8_t address;
static uint8_t healthy;

static void SCL(uint8_t high)
{
    GPIO_WriteBit(GPIOB, SCL_PIN, high ? Bit_SET : Bit_RESET);
    Delay_us(5u);
}

static void SDA(uint8_t high)
{
    GPIO_WriteBit(GPIOB, SDA_PIN, high ? Bit_SET : Bit_RESET);
    Delay_us(5u);
}

static void Start(void) { SDA(1u); SCL(1u); SDA(0u); SCL(0u); }
static void Stop(void) { SDA(0u); SCL(1u); SDA(1u); }

/* 第九个时钟释放 SDA 并读取 ACK；没有应答也会退出，不永久等待。 */
static uint8_t SendByte(uint8_t data)
{
    uint8_t i, ack;
    for (i = 0u; i < 8u; ++i) {
        SDA((data & 0x80u) != 0u);
        SCL(1u);
        SCL(0u);
        data <<= 1;
    }
    SDA(1u);
    SCL(1u);
    ack = GPIO_ReadInputDataBit(GPIOB, SDA_PIN) == Bit_RESET;
    SCL(0u);
    return ack;
}

static uint8_t Probe(uint8_t addr)
{
    uint8_t ack;
    Start();
    ack = SendByte((uint8_t)(addr << 1));
    Stop();
    return ack;
}

static void Write(uint8_t control, const uint8_t *data, uint16_t size)
{
    uint16_t i;
    uint8_t ok;
    if (!healthy) { return; }
    Start();
    ok = SendByte((uint8_t)(address << 1));
    if (ok) { ok = SendByte(control); }
    for (i = 0u; i < size && ok; ++i) { ok = SendByte(data[i]); }
    Stop();
    if (!ok) { healthy = 0u; }
}

static void Cursor(uint8_t page, uint8_t x)
{
    uint8_t command[3];
    command[0] = (uint8_t)(0xB0u | page);
    command[1] = (uint8_t)(0x10u | (x >> 4));
    command[2] = (uint8_t)(x & 0x0Fu);
    Write(0x00u, command, 3u);
}

uint8_t OLED_Init(void)
{
    GPIO_InitTypeDef gpio;
    uint8_t page;
    static const uint8_t blank[128] = {0};
    /* SSD1306：128x64、页寻址、正常显示、内部电荷泵。 */
    static const uint8_t commands[] = {
        0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
        0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x7F,
        0xD9, 0xF1, 0xDB, 0x30, 0xA4, 0xA6, 0x8D, 0x14, 0xAF
    };
    healthy = 0u;
    address = 0u;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    /* 先写高电平，再切开漏，避免初始化时把总线长时间拉低。 */
    GPIO_SetBits(GPIOB, SCL_PIN | SDA_PIN);
    gpio.GPIO_Pin = SCL_PIN | SDA_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_OD;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &gpio);
    Delay_ms(100u);
    /* 模块需自带 I2C 上拉；低电平卡住时报告失败。 */
    if (!GPIO_ReadInputDataBit(GPIOB, SCL_PIN) ||
        !GPIO_ReadInputDataBit(GPIOB, SDA_PIN)) { return 0u; }
    if (Probe(0x3Cu)) { address = 0x3Cu; }
    else if (Probe(0x3Du)) { address = 0x3Du; }
    else { return 0u; }
    healthy = 1u;
    Write(0x00u, commands, sizeof(commands));
    for (page = 0u; page < 8u; ++page) {
        Cursor(page, 0u);
        Write(0x40u, blank, sizeof(blank));
    }
    return healthy;
}

static void ShowChar(uint8_t line, uint8_t column, char ch)
{
    uint8_t index;
    if (line < 1u || line > 4u || column < 1u || column > 16u) { return; }
    if (ch < ' ' || ch > '~') { ch = '?'; }
    index = (uint8_t)(ch - ' ');
    Cursor((uint8_t)((line - 1u) * 2u), (uint8_t)((column - 1u) * 8u));
    Write(0x40u, &OLED_F8x16[index][0], 8u);
    Cursor((uint8_t)((line - 1u) * 2u + 1u), (uint8_t)((column - 1u) * 8u));
    Write(0x40u, &OLED_F8x16[index][8], 8u);
}

void OLED_ShowString(uint8_t line, uint8_t column, const char *text)
{
    if (text == 0 || line < 1u || line > 4u || column < 1u) { return; }
    while (*text != '\0' && column <= 16u) { ShowChar(line, column++, *text++); }
}

/* 固定显示四位十进制运行计数，调用位置需为第 1 至 13 列。 */
void OLED_ShowNum(uint8_t line, uint8_t column, uint16_t value)
{
    char digits[5];
    uint8_t i;
    if (column < 1u || column > 13u) { return; }
    value %= 10000u;
    digits[4] = '\0';
    for (i = 0u; i < 4u; ++i) {
        digits[3u - i] = (char)('0' + value % 10u);
        value /= 10u;
    }
    OLED_ShowString(line, column, digits);
}

uint8_t OLED_GetAddress(void) { return address; }
uint8_t OLED_IsHealthy(void) { return healthy; }
