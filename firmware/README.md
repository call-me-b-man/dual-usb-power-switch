# CH32V203F6P6 · 双路控电 / USB CDC + HID

`ai_v1` 对应 `CH32_52770.pdf`（USB 转接 AI 接口版 V1.0）。USB1 同时提供 CDC ACM 串口和厂商 HID。USB2 Type-C 只提供外部电源。使用开发标识 `CAFE:4005`，序列号为 96 位芯片 UID。单独升级时为 `CAFE:4006`，保留同一序列号。

| 网络 | 连接 | 行为 |
| --- | --- | --- |
| EN_A / PC 侧 | PB1，14 脚 | 高有效，bit0，上电关闭 |
| EN_B / 外部侧 | PA7，13 脚 | 高有效，bit1，上电关闭 |
| USART2 | PA2 TX / PA3 RX，8、9 脚 | 默认 115200 8N1，支持主机变速 |
| USB1 | PA11 D− / PA12 D+ | USBD，CDC 和 HID 共存 |
| X1 | PD0 / PD1 | 8 MHz 外部晶振，PLL ×6，USB 48 MHz |

[板级配置](boards/ai_v1/board_config.h) · [HID 协议](USB.md) · [升级与恢复](UPDATE.md) · [项目上下文](项目上下文说明.md)

两路负载默认关闭。串口电平转换的设备侧由 CH1/CH2 经 D3/D1、U4 供电，两路都关时仍能枚举 USB，但不能依靠外部 UART 透传。先开启有输入电源的相应通道，再测 UART。开关状态是软件命令，不代表输出电压或掉电时间。开发用 100 mA 声明不包含未知负载的实测预算；量产前须复核取电及 VID/PID。

## 构建与烧录

在 Ubuntu 20.04 安装 `cmake make gcc gcc-riscv64-unknown-elf binutils-riscv64-unknown-elf libnewlib-dev`。要求 CMake ≥ 3.16 和支持 rv32imac/ilp32 的工具链。厂商依赖已随附，可离线编译。在固件目录执行：

```sh
cmake -S . -B build-v1 -DBOARD=ai_v1
cmake --build build-v1 -j4
```

- 首次用 WCH-LinkE 或 BOOT0 + WCHISPTool 从地址 0 写入 **`build-v1/factory.bin`**（32 KiB，含驻留升级程序、应用及校验信息），也可用 `factory.hex`。
- 后续在 Windows 使用 `ai-updater.exe flash application.bin`，只传 `build-v1/application.bin`。不需要先打开串口或手动进入升级模式。
- `firmware.elf`、`firmware.map` 对应应用，`loader.elf`、`loader.map` 对应升级程序。中间文件 `firmware.bin` 是应用副本，不能作为整片镜像。更换工具链可指定 `-DCROSS_COMPILE=/path/to/riscv-none-elf-`。

## 迁移与仿真

`-DBOARD=generic` 保留原始 CDC 回环、GPIO 均未映射、单镜像 `firmware.bin`、无软件升级。默认 HSI，外部 8 MHz 可加 `-DUSB_HSE=ON`。不同板型用不同构建目录。复制 `boards/generic` 建立其他板型，编辑 `board_config.h`；共享驱动在 `boards/board.c`，同名板内文件可覆盖。PA0…PA7、PB1 和 `PIN_NONE` 可选，串口启用时 PA2/PA3 保留。修改 MCU 时同时检查链接布局、指令集和启动代码。

安装 `zlib1g-dev`，以 `cmake -S tests -B build-sim` 和 `cmake --build build-sim -j4` 构建主机仿真器。模拟控制器和 Flash 只能检查软件，不能替代实板验收。

## 依赖

TinyUSB 设备栈固定到 [0a146eeb](https://github.com/hathach/tinyusb/tree/0a146eeb213a9b4828fd267f7e36674764c78c21)，仅保留裸机设备核心、CDC、HID 和 CH32 FSDEV 相关源文件，许可证见 `vendor/tinyusb/LICENSE`。编译使用 Newlib 头文件，不依赖完整 C 运行库。`platform/ch32v203/interrupts.S` 依赖 WCH 启动代码启用硬件压栈。

WCH 代码来自 [openwch/ch32v20x](https://github.com/openwch/ch32v20x/tree/b375bbbc7dfe8642d6fb7c17e6d3207ee1c3c9c1/EVT/EXAM)。`vendor/wch` 包含 `SRC` 下的 Core、D6 Startup、设备头及 RCC/GPIO/USART 子集。System 来自 `GPIO/GPIO_Toggle/User`，只取消了默认的 `SYSCLK_FREQ_96MHz_HSE`，使用官方 HSI 回退配置。芯片容量依据同版本 `SRC/Ld/Link.ld` 的 F6 分支。保留原厂文件声明，WCH 代码及其二进制限用于沁恒微控制器。

本板的已知条件和未确认项见 [项目上下文说明](项目上下文说明.md)。
