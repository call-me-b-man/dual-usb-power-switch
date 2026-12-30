# 双路 USB 控电转接器

面向嵌入式开发和测试的 USB 转接器，兼容现有通过 COM/tty 使用的 USB 串口设备。

- **直插 PC：** 机身自带 USB-A 公头，无尾线。PC 提供数据和 AI 控制链路。
- **外接供电：** PC 的 USB 供电余量不足时，连接侧面的 USB-C `5V IN`，由 5V 适配器供给输出负载。
- **独立控电与总控：** 可分别切断正面的 A、B 输出，也可一起切断两路共用的 5V。总关时 PC 仍可查询状态和重新开启输出。

| 正面方案 | 左侧 A 输出 | 右侧 B 输出 | 右侧电源输入 |
| --- | --- | --- | --- |
| A+C | USB-A 母口，数据 + 可控 5V | USB-C 母口，可控 5V | 独立 USB-C `5V IN` |
| A+A | USB-A 母口，数据 + 可控 5V | USB-A 母口，可控 5V | 独立 USB-C `5V IN` |

![A+C 和 A+A 两种直插版本的正视、俯视、右侧视](assets/dual-usb-three-views.png)

详见[产品需求文档 v0.2](PRD.md)，包含电源路径、总开关语义、双线与单线接法、兼容范围和验收用例。目前是概念评审，图片不作为尺寸图，额定供电范围尚未实测。

## CH32V203F6P6 首板 V1.0

[原理图](hardware/CH32_52770.pdf) · [首次烧录接线](hardware/CH32_52770-first-flash.pdf) · [固件与引脚表](firmware/README.md) · [HID 升级协议](firmware/UPDATE.md) · [Windows 升级工具](tools/ai-updater/README.md)

本版 USB1 提供 CDC 串口与自定义 HID，USB2 只供外部 5 V。PB1 和 PA7 分别控制 PC 侧、外部侧电源，默认关闭。原理图未实现概念方案中的自动选源。首次安装用 `factory.bin`，后续软件升级用 `ai-updater.exe flash application.bin`。首板电气与实际升级链路待验证。

[测试设计与 TA 导入](qa/README.md) · [用例清单与需求映射](qa/CASES.md) · [测试器与校验器](qa/README.md#恢复自动化能力)
