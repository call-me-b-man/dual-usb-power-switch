# 双路 USB 控电转接器 · 测试设计 AI01-QA 1.0

[72 条用例与需求映射](CASES.md) · [自动化绑定快照](automation.json) · [PRD v0.2](../PRD.md) · [原理图 V1.0 P1](../hardware/CH32_52770.pdf) · [USB 协议](../firmware/USB.md) · [升级与恢复](../firmware/UPDATE.md)

基线：TA-DESIGN 1.1.0、PRD 2026-12-24、CH32_52770 V1.0、CH32-USB-1.1。TA 外部项目沿用 `CH32 USB ELF`。原工作区共 72 例、166 条判据。下表表示设计和绑定情况，预检不代表实测通过。

| 编号 | 范围 | 用例 / 判据 | 原工作区已绑定 |
|---|---|---:|---:|
| PRD-001…030 | R01–R05、T01–T08、发布资料与证据 | 30 / 61 | 0 |
| HW-001…022 | 装配、供电、复位、保护、串口电平转换 | 22 / 44 | 0 |
| FW-001…016 | 枚举、CDC + HID、控电、首次烧录、升级与恢复 | 16 / 33 | 1 |
| USB-001…004 | ELF 描述符、USB 栈与 Flash 仿真 | 4 / 28 | 4 |

## 首板执行顺序与判定

1. 核实版次和器件，断电检查接线与短路，再限流上电，确认默认关断、复位及电源域。无经批准的电压、电流、温升、反灌、掉电时间等限值时，相关判据阻塞。记录仪器、量程、精度、夹具和负载。保护试验须满足用例中的隔离和停机条件。
2. 首次安装按 FW-011。取得板卡租约并核实 USB 归属后，先做 FW-001 只读查询和枚举，再测串口、带负载控电、并发、恢复和升级。记录板号、源版本、镜像摘要、主机与驱动、执行方式、时间戳及原始证据。清理按各例执行，释放句柄与租约。
3. 产品验收独立进行。Windows/Linux 对照至少 3 款旧 USB 串口；单线、双线各 20 轮；PC 和适配器供电下物理总开关各 10 轮。用例参数给出的压力向量用于本轮设计，不构成产品额定值。发布前由 PRD-030 回查各项真实结果。

**现板与产品要求的差异：** PB1 控制 USB1 → CH1，PA7 控制 USB2 → CH2；D3/D1 汇合后经 U4 供串口转换器设备侧。双关时 USB 仍可在线，H1 的 UART 不能据此认定可用。H1 不等于旧 USB 串口直通；两位掩码清零不能证明共用硬件总关、锁定或实测放电；两路供电不能证明外接优先与自动接管。缺少采样时不能以软件掩码代替电压、来源或故障证据。

有效反例判失败；缺设备、必要限值或有效证据判阻塞；仅在明确排除时跳过。所有适用判据成立才通过。保留失败原件、缺陷、修订和复测关联；仿真及校准不替代实机结论。

## 在新工作区导入

使用 test-anything 0.2.0-alpha.26 验证。以下命令在新检出的仓库根目录执行。已有正式库请使用单独副本，避免与已评审修订或机器绑定冲突。

```powershell
test-anything project check --workspace ./qa
test-anything project import --workspace ./qa
```

首次导入 72 条草稿；不改内容重复导入应为 72 条 unchanged。保留稳定的项目和用例 UUID，USB 系列输入路径相对仓库根目录。Git 不分发数据库、历史运行、机器绑定或二进制。`automation.json` 是原工作区 5 条绑定的版本、摘要和参数索引，**不会自动安装**。其余 67 条为手工设计，未配自动实现器与校验器。

## 恢复自动化能力

| 用例 | 实现器 / 采集 | 校验器 | 参数 |
|---|---|---|---|
| USB-001 | [读取 ELF](runners/linux/usbcheck.c) | [解析接口、端点与报告](runners/linux/verify.h) | 无；输入 `candidate.elf` |
| USB-002、003 | [TinyUSB 模拟控制器](../firmware/tests/usb_sim.c) | [按字段校验](runners/linux/simcheck.c) | `basic` 或 `isp`，再传 `usb-sim` 的 SHA-256 |
| USB-004 | [升级与 Flash 仿真](../firmware/tests/update_sim.c) | [按字段校验](runners/linux/simcheck.c) | `update` 和 `update-sim` 的 SHA-256 |
| FW-001 | [Windows HID 采集](runners/windows-hid/Runner.cs) | [身份、应答与状态](runners/windows-hid/Checker.cs) | 无；[构建与离线校准](runners/windows-hid/README.md) |

Ubuntu 20.04 安装 GCC 和 `libssl-dev`，在仓库根目录构建可迁移版并校准合成证据：

```sh
mkdir -p qa/build
gcc -O2 -Wall qa/runners/linux/usbcheck.c -lcrypto -o qa/build/usbcheck
gcc -O2 -Wall qa/runners/linux/simcheck.c -lcrypto -o qa/build/simcheck
qa/build/usbcheck calibrate
qa/build/simcheck calibrate
```

按[固件构建说明](../firmware/README.md)准备应用 ELF 和两个仿真程序。将 `firmware.elf` 复制为 `candidate.elf`，与 `usb-sim`、`update-sim` 放在执行器工作目录，确保可执行、可写入 `sim-*` 原始日志。Linux 源码将原机器路径改为当前目录，可用编译宏 `ROOT` 指向以 `/` 结尾的固定目录。重编后须重新计算实际摘要，不能沿用旧二进制摘要。

在新工作区按绑定索引配置本机运行器，WSL 使用 `wsl.exe -d Ubuntu-20.04 -e <Linux入口绝对路径>`，Windows 使用本机 FW001.exe。按 `evaluation`、JSON 判定、30 秒超时登记，先 `capability_validate` 再 `capability_register`。变更产物使用新版本，核验摘要，绑定对应参数并重新评审。FW-001 要求唯一目标、独占 HID 和关闭 CDC；租约由操作者在运行前确认。

正式运行从 TA 的 `run_check` 开始，就绪后才用 `run_start`，再以 `run_status`、`run_case_result`、`report_get` 归档运行 ID、逐判据实测值和证据。手工用例走 TA 手工流程并逐条录入，不用预检状态代替结果。
