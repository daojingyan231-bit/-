# 第一阶段：STM32 + OLED

状态：2026-12-12 已实物验收，确认显示、计数、复位和 DAP-LINK 断电恢复正常。

## 接线

适用于 STM32F103C8T6 + SSD1306 128x64 四针 I2C OLED。

| OLED | STM32 |
| --- | --- |
| GND | GND |
| VCC | 3.3V |
| SCL | PB8 |
| SDA | PB9 |

DAP-LINK：SWDIO→PA13，SWCLK→PA14，GND→GND。供电保持已确认的 3.3V 方案，BOOT0=0；不要把 5V 接入 3.3V 引脚。

## 编译与运行

打开 `Stage1_OLED.uvprojx`，使用 ARM Compiler 5（本机 V5.06 update 5）。Debug 选择 CMSIS-DAP Debugger、SWD，在 Flash Download 中勾选 Reset and Run。Rebuild 后 Download，再按 RESET。

屏幕显示 STAGE1 OLED、STM32F103C8T6、I2C:PB8/PB9、RUN:0000，计数约每秒增加一次。PC13 灯正常时慢闪，OLED 无应答时快闪。

OLED 自动尝试 0x3C/0x3D 地址。黑屏先核对供电、PB8/PB9 和下载结果；详细实物照片、HEX、日志和验收记录只保存在本地，不随源码上传。

启动文件、CMSIS、标准库与 ASCII 字库基于用户原有 OLED 示例，保留原文件作者和版权声明。主程序、ACK 检查 OLED 驱动和 DWT 延时在本项目编写。
