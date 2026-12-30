# FW-001 Windows 应用 HID 只读冒烟 · 1.0.0.0

项目上下文：52770 V1.0 正常应用模式，CH32-USB-1.1；TA-DESIGN 1.1.0。前置由操作人保证：先取得 HIL 租约，确认独占 HID、仅一块目标板、CDC 无程序打开。程序不打开串口，偏移 20 检查板端报告。

登记入口 `FW001.exe`，无参数，Windows .NET Framework 4.x 控制台，建议超时 30 秒。SHA-256 `5C9D6BEC78EB4D85AF226465D99A3A279680BA77CFAFF6DDFABCE843E9811DA2`。旧版 csc 重编后重新计算摘要。

同一入口包含实现器 Runner.cs 和独立校验器 Checker.cs。实现器复用 Hid.Select/Open 和 Exchange，反射访问私有 Paths 及选取失败时的 Open，依赖原 Hid.cs SHA-256 `62366E6E29C0EF67F94B58D174418BC84280F3B39F2CDEB535033CA375563386`，升级时复核过滤规则和异常文本。保守要求仅一个候选 HID 路径（含引导模式候选）。每次写、读各 3 秒，结束释放句柄。stderr 保留路径、身份、时间及原始 64 字节收发载荷（Windows 报告 ID 0 由 Hid.cs 处理）或异常。stdout 单行 TA JSON，正常返回 0，以 outcome 和 criterion_results 判定。

- identity：唯一应用 CAFE:4005、FF00:01、双向 65 B、24 位十六进制序列号。
- reply：仅发 A5 01 seq 01 补零至 64 B，FE、FF、00 各一次；64 B 回包头 5A 01 seq 01 00。
- state：仅解析匹配响应，三个偏移 6 的值相同且 ≤3；偏移 5/7/20/21 为 3/1/0/1，8..11 小端无符号数 1200..460800，22..63 全零。firstNonzeroTail=-1 表示尾部全零。

无设备、歧义、采集异常或证据不足阻塞；有效反例优先失败。Hid.cs 丢弃的无效传输不作为完整响应。未执行硬件验收。

## 复现（PowerShell 7，仅启动离线程序）

```powershell
Set-Location .\qa\runners\windows-hid
$csc='C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$outDir=(New-Item -ItemType Directory -Force build).FullName
& $csc /nologo /unsafe /optimize+ /target:exe /r:System.Web.Extensions.dll /out:$outDir\FW001.exe Runner.cs Checker.cs ..\..\..\tools\ai-updater\Hid.cs
& $csc /nologo /optimize+ /r:System.Web.Extensions.dll /out:$outDir\Calibration.exe Calibration.cs Checker.cs
& "$outDir\Calibration.exe" > "$outDir\calibration.jsonl"
$LASTEXITCODE
Get-FileHash "$outDir\FW001.exe"
```

Calibration.exe 不含 HID，不登记。退出码为不匹配数；本次 0。calibration.jsonl 每行含合成输入、预期和实际（依次为总结果、identity、reply、state，p/f/b 表示通过/失败/阻塞）及完整判定。25/25 一致：2 正例、18 失败、5 阻塞。仅校准判定逻辑，未验证 Windows 实际枚举或传输。
