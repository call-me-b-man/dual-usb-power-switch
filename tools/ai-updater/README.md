# ai-updater：Windows HID 升级工具

单文件控制台程序，使用 Windows 自带的 .NET Framework 4.x 和 HID 驱动，无需安装第三方库。无需打开 COM 口。

```text
ai-updater.exe list
ai-updater.exe enter --serial 0123456789ABCDEF01234567
ai-updater.exe flash application.bin
ai-updater.exe flash app.bin --serial 0123456789ABCDEF01234567
```

- `list` 显示 VID:PID、模式和 24 位 USB 序列号。示例序列号请换成实际值。多台设备必须用 `--serial` 选择，仍有重号时请断开多余设备。
- `enter` 查询应用升级能力，收到切换确认后等待同一序列号的 Boot。已在 Boot 时直接返回就绪。
- `flash` 可从应用自动进入 Boot，也可从 Boot 重新开始完整升级。只用应用镜像 `application.bin`（可改名为 `app.bin`）；不要使用全片或 Boot 镜像。打开设备前检查 `.bin`、128～20464 字节、4 字节对齐和偏移 4 的 `AI01`，计算 IEEE CRC32。
- 每包发送 56 字节，末包补零，按实际累计字节核对确认。收到 FINISH 成功响应后，等待原序列号的应用重新出现并查询状态。升级期间保持供电和 USB 连接。

写入和一般应答各限 3 秒，BEGIN、FINISH 应答各限 15 秒，每次重枚举等待 20 秒。失败显示阶段；DATA 同时显示偏移。中断后先用 `list` 确认模式和序列号，再重新执行 `flash`，不续写。

退出码：`0` 命令完成（列表可为空），`1` 设备或协议错误，`2` 参数或镜像错误。

## 项目上下文说明

CH32V203F6P6 双路 USB 控电转接器，应用 `CAFE:4005`、Boot `CAFE:4006`，Usage Page `FF00`、Usage `1`。协议 v1，64 字节无编号报告，Windows API 前置 `00`。真机切换、掉线恢复及升级验收待 test-anything 执行。

在源码目录用 Windows 命令提示符编译：

```cmd
%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe /nologo /unsafe /optimize+ /warnaserror+ /target:exe /platform:anycpu /out:ai-updater.exe Hid.cs Updater.cs
```
