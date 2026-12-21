# Latest update: persistent electrical calibration

Normal DUAL now requires saved electrical calibration and skips startup
alignment. Read [current startup and Flash layout](stm32/PERSISTENT_CALIBRATION.md)
before using earlier commands. Mechanical zero still requires referencing.

# 5010 关节驱动板固件（开发快照）

本目录用于跨电脑查看和修改用户现有的 STM32G474 与 ESP32-C3 代码。记录日期：2026-12-21。

## 打开 STM32 工程

1. 下载本目录的 `G474_DualFOC_source.zip`，在另一台电脑上解压。压缩包包含 Keil 工程、CubeMX 配置、应用源码、SguanFOC 数学模块以及必要的 STM32 HAL、CMSIS 和 USB 库。
2. 使用 Keil MDK 打开解压后 `G474_DualFOC/MDK-ARM/G474_DualFOC.uvprojx`。本机编译使用 ARM Compiler 5.06 update 7；另一台电脑需安装合适的 Keil/编译器和 STM32G4 设备支持包。
3. 在仓库内 `stm32/` 可以直接查看应用源码，注意该目录只提供应用与工程文件，ST 库依赖在上述 ZIP 中；直接从此目录打开 Keil 工程会缺少库，应使用完整压缩包。

## 打开 ESP32 工程

将仓库克隆到本机，用 VS Code 及 ESP-IDF 扩展打开 `esp32c3/` 目录。代码当前仅测试 WS2812，Wi-Fi 和电机通信尚未实现。不同 ESP-IDF 版本的兼容性尚未验证。

## 当前状态与限制

- **STM32G474 双轴 FOC（已于 2026-12-21 在 6S ~25V 下实板验证）**：基于 `SguanFOC` 数学库实现双轴锁步 `25 kHz` 超声 PWM、`200 ns` 死区、`MT6701` SPI `/64`（`2.66 MHz`）及 `25 kHz` 中断电角度插值；已验证 `±1200 RPM` 斜坡速度控制（双轴 `800 RPM` 同步、平滑刹停），提供 USB-CDC 命令行（`DUAL`、`STOP`、`FREE`、`SYNC`、`HAPTIC`、`SPRING`、`DETENT`、`WAVE`、`P1/P2`、`V1/V2`、`T1/T2`）及诊断命令（`BASE`、`INJ`、`DRV`、`CAL1`、`CAL2` 等）。
- **安全与硬件限制**：当前 PCB 版本中 `TIM1/TIM8` 硬件 `BKIN` 未接线（`PD10/PD12` 为 `EXTI`），依赖软件过流保护（`248` 计数，名义约 `4.0A` 峰值，未校准）+ `DRV8320S` `nFAULT` `EXTI` + 串口 `STOP`。大负载前需使用钳形表校准 `INA240` 电流增益，并启用 `VBUS_ADC` / `NTC` 保护。
- **CubeMX 同步提醒**：`G474_DualFOC.ioc` 尚未同步手动修改的 `Src/tim.c`（`Period = 3400`、`DeadTime = 34`），重新用 CubeMX 生成代码前需先同步（`MT6701` SPI `/64` 在 `Src/joint_bringup.c` 运行时覆写）。
- **减速器/整机待办**：装配行星减速器与腿杆前，需补充 Flash 电角度零点保存（取消盲目上电对齐）、8:1 减速比换算、关节软限位及 MIT 阻抗模式。
- **ESP32-C3**：模组及 3.3V 电源历史故障见 12-20 记录；当前代码仅测试 WS2812，Wi-Fi 与 `FDCAN1` 通信尚未实现。
- **调试记录**：最新 [2026-12-21 双轴 FOC 调试与 U9 修复记录](../../notes/2026-12-21-5010-dual-axis-bringup-and-u9-repair/README.md)；前期 [2026-12-20 调试记录](../../notes/2026-12-20-5010-g474-bringup-and-esp32-fault/README.md)。
- 修改压缩包解压出来的文件后，须将更改同步回仓库；单纯修改本地解压目录不会自动上传。仓库当前是公开的，请勿提交 Wi-Fi 密码等敏感信息。

## 8:1 output-shaft bench commands

See [output interface and test limits](stm32/OUTPUT_INTERFACE.md). JP1/JP2 use output degrees, JV1/JV2 use output RPM in DUAL mode. JDEG/JRPM are motor-derived output telemetry. Startup alignment and position accuracy remain unresolved.
