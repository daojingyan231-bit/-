# STM32 空调红外控制与环境调温项目

仓库保留源码、必要工程文件和简单说明。各阶段独立存放，版本通过 Git 提交和标签归档。

## 第一阶段：OLED（已实物验收）

- 工程：`code/stage1_oled/Stage1_OLED.uvprojx`。
- 说明：[stage1_oled/README.md](code/stage1_oled/README.md)。
- 已验证 OLED 显示、计数、复位与 DAP-LINK 断电恢复。
- 版本：`v0.1-stage1-verified`。

## 第三阶段：FreeRTOS 框架（已实物验收）

- 工程：`code/stage3_freertos/Stage3_FreeRTOS.uvprojx`。
- 说明：[stage3_freertos/README.md](code/stage3_freertos/README.md)。
- 使用 OLED、计时及板载灯任务验证调度，无需新模块。温湿度模块到货后再补第二阶段。
- 版本：`v0.3-stage3-verified`；此前编译版 `v0.2-stage3-build` 保留。

## 第四阶段 A：内置 Flash（启动次数存储基础已验收）

- 工程：`code/stage4a_flash/Stage4A_Flash.uvprojx`。
- 说明：[stage4a_flash/README.md](code/stage4a_flash/README.md)。
- 保持现有接线，用启动次数验证写入、读回及断电保留；真实采集记录待模块到货后补齐。
- 版本：`v0.5-stage4a-verified`；此前编译版 `v0.4-stage4a-build` 保留。

## 第六阶段 A：红外接收（已实物验收）

- 工程：`code/stage6a_ir_rx/Stage6A_IR_RX.uvprojx`。
- 说明：[stage6a_ir_rx/README.md](code/stage6a_ir_rx/README.md)。
- 保留前面已完成核心功能，新增原遥控器包络捕获；采用 DAP 5V 供接收板、原 3.3V 供主控与 OLED。接收响应、空闲稳定、运行指示、复位与断电恢复均已验收；不含发射或协议解码。
- 版本：`v0.7-stage6a-verified`；此前编译版 `v0.6-stage6a-build` 保留。

## 第六阶段 B1：红外发送自检（已实物验收）

- 工程：`code/stage6b1_ir_tx/Stage6B1_IR_TX.uvprojx`。
- 说明：[stage6b1_ir_tx/README.md](code/stage6b1_ir_tx/README.md)。
- 保留此前功能，新增PA8载波／TIM3包络发送。上电延时5秒后试发5次固定实验包，五次均收到匹配，原接收、运行指示、复位与断电恢复正常；不包含格力开关机命令。
- 版本：`v0.9-stage6b1-verified`；此前编译版 `v0.8-stage6b1-build` 保留。

## 第六阶段 B2：格力原指令与手动开关机（待实物验证）

- 工程：`code/stage6b2_gree/Stage6B2_Gree.uvprojx`。
- 说明：[stage6b2_gree/README.md](code/stage6b2_gree/README.md)。
- 保留前面功能，校验原遥控器Gree64候选帧，显示8字节并临时保留开／关两槽；A0／A1接GND单次发送相应原指令，无默认猜测码。具体YAD0F适配与空调执行待用户实测。
- 版本：`v0.10-stage6b2-build`，编译及1613项协议／输入检查通过。

## 格力波形诊断：原间隔回放与光学重收（单次重收已验证）

- 工程：`code/stage6b2v_verify/Stage6B2V_Verify.uvprojx`。
- 说明：[stage6b2v_verify/README.md](code/stage6b2v_verify/README.md)。
- 保留B2功能，保存原包络时序供回放，手动发送后重收并逐字节比较，显示PASS／NONE／BAD／DIFF与时间差。不能用PASS代替精确载波测量或空调执行验证。
- 版本：`v0.12-stage6b2v-loopback-verified`，用户报告一次重收PASS、最大单段差79us；开关两类完整测试和空调执行仍待。此前编译版`v0.11-stage6b2v-build`保留。

## 版本入口

- [第一阶段](https://github.com/daojingyan231-bit/-/tree/v0.1-stage1-verified)
- [第三阶段已验收版](https://github.com/daojingyan231-bit/-/tree/v0.3-stage3-verified)
- [第四阶段 A 已验收版](https://github.com/daojingyan231-bit/-/tree/v0.5-stage4a-verified)

- [第六阶段 A 已验收版](https://github.com/daojingyan231-bit/-/tree/v0.7-stage6a-verified)

- [第六阶段 B1 已验收版](https://github.com/daojingyan231-bit/-/tree/v0.9-stage6b1-verified)

- [第六阶段 B2 编译版](https://github.com/daojingyan231-bit/-/tree/v0.10-stage6b2-build)

- [格力单次光学重收验收版](https://github.com/daojingyan231-bit/-/tree/v0.12-stage6b2v-loopback-verified)

## 使用环境

STM32F103C8T6，Keil ARM Compiler 5；安装 STM32F1 芯片包。DAP-LINK 对应 CMSIS-DAP Debugger，连接方式 SWD。

照片、报告、规划、HEX、编译日志和临时文件只保存在本地项目，不上传。本仓库原有的实验 ZIP 保留不变。
