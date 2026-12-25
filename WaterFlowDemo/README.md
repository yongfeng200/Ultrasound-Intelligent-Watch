# LS1D 水流速监测终端（无固定延时 / 手动零点版）

## 28 号串口输入

“原始数据”页显示串口收到的全部行（最近 200 行），用于核对 `SONAR_DATA`、`SONAR_PTR_ERR` 等。界面按 28 号协议使用，不再提供 27 号诊断面板。


配套 `26.sonar_lcd_measure` 固件：**直接显示芯片测到的飞行时间（约 68.5 µs）**，
不再使用“固定延时 d”；**零点由用户在静水时自己测**。
温度暂时不测试，界面里的“水温 / 温度转换”已隐藏。

![实时监测](preview.png)

## 1. 运行

双击 `WaterFlowDemo.exe`（Windows 10/11 自带 .NET Framework 4.8）。

1. 关掉 SSCOM 等占用串口的程序；
2. 选 `USB-SERIAL CH340` 对应的 COM 口，波特率 `115200`；
3. 点“连接串口”。

也可以带参数：

```powershell
WaterFlowDemo.exe --port COM5 --baud 115200
WaterFlowDemo.exe --replay samples\sscom_capture.txt --page 0
WaterFlowDemo.exe --w 1600 --h 1000      # 调试用：指定窗口尺寸
```

窗口大小与屏幕：启动时会**按桌面可用区域自动收缩**（不会被任务栏/屏幕底边切掉），
页面内容放在可滚动区域里，屏幕矮的时候往下滚就能看到“数据设置”。
把窗口拉大 / 缩回时，中间“声波传播示意 / 时差与计算”那一行会**跟着一起放大 / 缩回**
（示意图按可用空间等比缩放，但**最大只到 200 高**，约为原始尺寸的 1.4 倍；窗口再大就不长了，多出来的高度会均分在该行上下）。

## 2. 界面

### 2.1 实时监测

- **顺流飞行时间 T_f / 逆流飞行时间 T_r**：固件上报的原始 µs 值（约 68.5）；
- **计算水流速度 v**：`v = L / (2·cosθ) · (1/T_f − 1/T_r)`，其中 ΔT 先减零点；
- **流量 Q（m³/h）**：`A = πD²/4`，`Q = v·A·0.0036`；
- 数据设置：**声程 L / 夹角 θ / 管内径 D / 零点 ΔT0**（没有固定延时 d）。

零点测量：

1. 管路满水、静止、无气泡；
2. 看“飞行时间差 ΔT”稳定值；
3. 点“**取当前为零点**”（或把 ΔT 的 ns 值手填到“零点 ΔT0 / ns（自己测）”）。

### 2.2 原始数据

- 串口收到的全部行（最近 200 行），用于核对 `SONAR_DATA`、`SONAR_PTR_ERR` 等；
- 右上角固定显示最近一次 `vbat_mv`（`METER_READY` / `METER_LOG` / 周期 `METER_VBAT`）；
- 原始数据筛选新增 `METER`，可查看表状态行；串口行很多时，上电日志会先被挤出显示窗口。

### 2.3 记录导出

- 开始记录：在 exe 同目录 `记录\` 下新建 `LS1D_yyyyMMdd_HHmmss.csv`，每帧追加一行；
- 导出 CSV / 打开文件夹。
- 最后一列 `电压(V)` 来自 28 号的 `vbat_mv`；固件每 10 秒更新一次，逐帧行会带上当时的最新值。

CSV 列（本版没有 d 列）：

```text
时间,序号,Tf(us),Tr(us),dT(ns),v(m/s),水温(C),温度raw,DTOF(ps),实测声速(m/s),理论声速(m/s),L(mm),角度(deg),内径(mm),流量(m3/h),零点(ns),电压(V)
```

> 温度暂不测试，`水温(C)` / `温度raw` 两列会是空值。

## 3. 公式与参数说明

```text
ΔT = (Tr − Tf) − 零点
v  = L / (2·cosθ) · ΔT / (Tf · Tr)
Q  = v · πD²/4 · 0.0036
```

- 固件输出的是**原始飞行时间**（含电路/换能器延时），没有再扣任何固定延时；
- **L 必须是换能器之间声波实际走过的距离**（不是管道长度）。如果 L 填错，流速/流量会按比例错；
- 零点只修正 ΔT 的固定偏置，不改变 Tf/Tr 的绝对值；
- 本版不显示“实测声速 c”（没有 d 时 c 没有参考意义），温度相关面板已隐藏。

## 4. 串口协议

```text
SONAR_DATA,<seq>,<dtof_ps>,<forward_ps>,<backward_ps>
tof_f =<forward_ps> , tof_b =<backward_ps>
```

- `forward_ps / backward_ps`：Tf/Tr，ps，除 1e6 得 µs；
- `dtof_ps`：Tr−Tf，ps；
- 上电另打印 `SONAR_READY / SONAR_CLOCK / SONAR_LCD,...start_fix=0`，
  以及异常 `SONAR_PTR_ERR / SONAR_REJECT`。

## 5. 编译

用 Visual Studio 2019/2022 打开 `WaterFlowDemo.csproj`，或：

```powershell
C:\Windows\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe WaterFlowDemo.csproj /p:Configuration=Release
```

输出在 `bin\Release\WaterFlowDemo.exe`，复制到本目录覆盖同名 exe 即可。

## 6. 常见问题

| 现象 | 处理 |
|---|---|
| 打开失败：串口被占用 | 关闭 SSCOM / 其它串口助手 |
| 有连接但 0 帧、全是 `SONAR_PTR_ERR` | 固件侧 32K/LSE 没起振或没回波，先看固件 README 的 32K 排查 |
| 静水 ΔT 不为 0 | 正常，点“取当前为零点”把它扣掉 |
| 流速与预期差很多 | 先核对 L（声程）是否填的是实际声路长度；本版不扣固定延时，L 必须准确 |
| 温度一直空 | 本版温度不测试，已隐藏温度页 |

## 7. 文件

| 文件 | 用途 |
|---|---|
| `MainWindow.xaml` / `.xaml.cs` | 三页界面、串口、零点、流速/流量 |
| `FlowMath.cs` | `v = L/(2cosθ)·ΔT/(Tf·Tr)`、流量 |
| `SonarParser.cs` | `SONAR_DATA` / `tof_f`/`tof_b` 解析与去重 |
| `MeterLineParser.cs` | 读取 `METER_*` 行里的 `vbat_mv` |
| `SerialLink.cs` / `SerialPorts.cs` | 串口读取/枚举 |
| `Temperature.cs` | 温度换算（本版界面已隐藏） |
| `SelfTest.cs` | `--selftest` 自检 |
| `preview.png` | 新版界面截图 |
| `WaterFlowDemo.exe` | 可直接运行 |
