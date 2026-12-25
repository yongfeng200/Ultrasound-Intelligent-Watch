# 28.sonar_meter —— 整机五项（V2，2026-12-15）

> 芯片：龙芯 1D（LS1D100，LA32）
> 基础：`26.sonar_lcd_measure`（Tf/Tr 测量 → 流量 → 串口 + 段码屏）
> 新增：**电压 / 休眠 / 流量 / 定时存档 / 温度**（清单红笔 ①~⑤）

---

## 1. 五项分别在哪

| # | 功能 | 代码位置 | 说明 |
|---|---|---|---|
| ① | 电池电压 | `UserSrc/UserMeter.c` `Meter_VbatMilliVolt()` | ADC 采样 → mV，乘分压比 |
| ② | 休眠 | `UserMeter.c` `Meter_Idle()` | 默认 `idle` 等测量完成中断；可选 PMU 休眠 |
| ③ | 流量 | `UserSrc/UserFlow.c`（沿用 26） | 速度×时间×截面积；重启后恢复累计量 |
| ④ | 定时存档 | `UserMeter.c` `Meter_Task()` | RTC 到点写 16 字节记录到片上 Flash 环形区 |
| ⑤ | 温度 | `UserMeter.c` `Meter_TempX10()` | THSENS 单次测温 + 两点标定 |

所有开关和参数集中在 **`UserInc/AppConfig.h` 第 7 节**。

---

## 2. 主流程

```
SystemClock → GPIOInit → UartInit → LCD_Init（初始化期间喂狗）
 → App_Init()        上电日志 + 流量初始化
 → Measure_Init()    巡航测量
 → EXTI_EnableInt()
 → Meter_Init()      ADC / RTC / 扫描记录区 / 恢复累计量 / 上电测温
 → while(1)
      App_Task()       有新样本 → 算流量 / 刷屏 / 按需打印
      Meter_Task()     到记录周期 → 测温 + 测电压 + 写一条 Flash 记录
      WDG_DogFeed()
      Meter_Idle()     等下一次测量完成中断
```

---

## 3. 串口输出（UART0，115200 8N1）

```text
SONAR_READY,...                         原有上电日志
SONAR_DATA,<seq>,<dtof>,<tf>,<tr>       原有：每帧（APP_REPORT_FRAME=1 时）
SONAR_FLOW,<seq>,<status>,<dt>,<v>,<q>,<total>  原有

METER_VBAT,ADC0,raw=1234,adc_mv=994     上电扫描两路 ADC（判断电池接哪路）
METER_VBAT,ADC1,raw=2345,adc_mv=1888
METER_VBAT,vbat_mv=3700                 运行中周期上报（默认每 10 s，由 METER_VBAT_REPORT_SEC 控制）
METER_RTC,set_default=1                 可选：RTC 掉电，先给默认时间
METER_RTC,restore_from_log=1            可选：RTC 掉电，用最新记录时标接上
METER_FLOW,restore_total_ml=1234        可选：从最后一条记录恢复累计量
METER_READY,vbat_mv=3700,period_min=60,log_cap=4095,log_count=0,
            log_next=0,log_ready=1,sleep=1,sleep_mode=1,
            rtc=2026-12-15 10:00:00
METER_TEMP,raw=71434261,x10=251,spread=120    0.1℃ 单位，spread=极差
METER_LOG,2026-12-15 11:00,total_ml=1234,vbat_mv=3700,temp_x10=251
METER_LOG,<idx>,<日期 时间>,total_ml=...,vbat_mv=...,temp_x10=...  上电回放最近 3 条
```

- `METER_LOG,write_fail=1,...`：写 Flash 失败（状态/校验/地址会一并打印）。
- `METER_LOG,disabled=code_overlap,...`：程序镜像压到记录区，记录功能自动停用。
- `APP_REPORT_FRAME` 改成 `0` 后，每帧的 `SONAR_DATA/SONAR_FLOW`、`SONAR_REJECT`、
  `SONAR_PTR_ERR`、`SONAR_TDCCAL_ERR` 都不再打印，只剩上电日志、一次性零点和
  `METER_*`，适合测功耗。流量计算仍然照常进行。

---

## 4. 记录格式（16 字节，环形）

```
+0  magic  0xA5
+1  year   年份 − 2000（RTC 里是 26 = 2026）
+2  mon    +3 day  +4 hour  +5 min
+6  flags  bit0 = 温度有效
+7  sum    其余 15 字节的 8 位和
+8  temp_x10 (int16)
+10 vbat_mv  (uint16)
+12 total_ml (uint32，累计流量)
```

- 区首 `0x10000`，长度 `0x10000`（64 KB），容量 **4095 条**；
- 写满后覆盖最旧记录。上电扫描整区，取**时间最新**的一条，下一条写它后面；
- 写记录前先检查程序镜像是否压到 `0x10000`：
  `_sidata + (.data 长度)` 与记录区起点比较，超过就自动停用；
- 当前固件镜像 36,120 字节（结束偏移 `0x8D18`），离 `0x10000` 还有 29,416 字节（约 28.7 KB）；
- 每条记录写入后会**回读逐字节校验**；
- **注意**：`FLASH_WritePage()` 每次都会擦除整页（128 字节）。按小时记录很耐用；
  `METER_LOG_PERIOD_MIN=1` 只建议短时间调试，长期运行会加快 Flash 磨损。

---

## 5. 上板后先确认这几处

1. **电池电压通道与分压比**
   上电看 `METER_VBAT,ADC0/ADC1` 两行，用万用表量电池/分压点，确认用哪一路；
   再对比 `METER_READY` 的 `vbat_mv`。不对就改
   `METER_VBAT_ADC_CHANNEL`、`METER_VBAT_DIV_NUM/DEN`。
2. **温度标定 `METER_TEMP_RAW0/RAW1`**
   现在的数值是上一版工程沿用的，需要用冰水（0℃）和沸水（100℃）实际复核：
   记录对应的 `raw`，填回 `METER_TEMP_RAW0/RAW1`（`T0/T1` 单位 0.1℃）。
   `spread` 应远小于两个标定点之间的差值；偏大会看到温度跳动。
3. **记录周期**
   默认 `60` = 按小时。要马上看效果，先改成 `1`（每分钟一条），验证完改回 `60`。
4. **温度端口/方向**
   默认 `PT1/PT2`、方向 0。若 `METER_TEMP,timeout=1` 或 `raw` 异常，再改
   `METER_TEMP_PORT_NUM/DIR`（或 `LOAD/UNLOAD`）。

---

## 6. 休眠说明

- 默认 `METER_SLEEP_ENABLE=1`、`METER_SLEEP_MODE=1`：主循环空闲时执行 `idle`，
  等测量完成中断（约 0.25 s 一次）后继续处理。
- `METER_SLEEP_MODE=2`：满足 `MEASURE_CanCpuSleep()` 时调用 `POWER_SleepCPU()`，
  属于 PMU 休眠，建议先实测唤醒和电流再启用。
- `METER_SLEEP_ENABLE=0`：只用 10 ms 延时，调试方便但耗电。
- 如果烧录后串口反复出现上电日志，先关休眠（`METER_SLEEP_ENABLE=0`）排查。
- 32K 低速时钟没被选为时钟源时，`Meter_Idle()` 会自动退化为 10 ms 忙等，
  避免 CPU 睡着后等不到测量中断只能靠看门狗复位。

---

## 7. 编译 / 烧录

EIDE：打开 `sonar_meter.code-workspace` → Build / Flash。

命令行（在工程目录下）：

```powershell
pwsh -File ..\..\..\..\DeepSeek2\_tools\build26.ps1 -ProjDir . -OutDir .\build\Debug -BinName sonar_meter
```

烧录：

```powershell
.\openocd_flash_tool.bat program_and_verify build\Debug\sonar_meter.bin 0x1f000000
```

> `program_and_verify` 只擦写 `.bin` 覆盖的扇区，通常不会动 `0x10000` 以后的记录区；
> **`erase_full` 会清掉所有历史记录**。

---

## 8. RTC 与掉电

- RTC 无效时先置默认时间（`METER_RTC_DEFAULT_*`，默认 2026-01-01 00:00）；
- 若记录区里有历史记录，上电会用最新一条记录的时标替换 RTC 时间，
  这样继续记录时时间顺序不乱；但这不能代替真正的对时；
- 主电源/电池持续供电时 RTC 正常走时。没有备份电源且完全断电后，
  只能从最后记录接上，不能自动知道真实日期。

---

## 9. 已知限制

- 记录区没有掉电写缓冲：写当前条时掉电，可能丢这一条（或该页的旧记录），
  但 `magic + sum` 会保证损坏记录不会被当成有效数据。
- 测温会短暂停超声巡航（约 0.5~1 s），按小时记录时对累计流量影响可忽略；
  1 分钟模式会更明显。
- 段码屏仍显示 Tf/Tr；温度/电压/记录只走串口。
- 4G/NB、认证、标定模式、供电方式、口径参数等不在本工程内。
