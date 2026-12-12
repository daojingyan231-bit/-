# 第三阶段：FreeRTOS 多任务框架

状态：2026-12-12 已通过实物验收；完整编译 0 错误、0 警告，用户确认三个计数、灯闪、复位和断电恢复正常。第二阶段因温湿度模块未到暂缓，不模拟温湿度。

## 接线与编译

保持第一阶段接线：OLED GND→GND、VCC→3.3V、SCL→PB8、SDA→PB9；DAP-LINK 原接线不变，无需增加模块。

打开 `Stage3_FreeRTOS.uvprojx`，使用 ARM Compiler 5。DAP-LINK 选择 CMSIS-DAP Debugger、SWD，勾选 Reset and Run。Rebuild 后 Download，再按 RESET。

## 正常现象

```text
FREERTOS RUN
SYS:0000 UI:0000
LED:0000
SENSOR:PENDING
```

- Clock 任务每秒更新 SYS；OLED 任务约每 0.5 秒刷新 UI；LED 任务每 0.5 秒翻转 PC13 并更新 LED 计数。
- SYS 约每秒加 1，UI 和 LED 约每秒加 2；SENSOR:PENDING 表示传感器待接入。
- 观察约 20 秒三个计数均增长、灯正常闪烁，并验证复位和断电恢复后反馈结果。
- 仅 OLED 任务操作显示总线；共享数据快照使用短临界区。SysTick/SVC/PendSV 由 FreeRTOS 移植层接管。

出现 FATAL ERROR 时记录 CODE：1=OLED 初始化，2=任务创建，3=调度器返回，4=运行中写屏，5=内存分配，6=栈溢出，7=断言。

## 来源

硬件驱动基于本项目第一阶段；内核采用 [FreeRTOS-Kernel V10.6.2](https://github.com/FreeRTOS/FreeRTOS-Kernel/tree/V10.6.2)，ARMCC/RVDS Cortex-M3 移植、heap_4、8 KB 堆。所需源码与 `FreeRTOS/LICENSE.md` 已包含。HEX、日志和完整验证说明仅本地保存。
