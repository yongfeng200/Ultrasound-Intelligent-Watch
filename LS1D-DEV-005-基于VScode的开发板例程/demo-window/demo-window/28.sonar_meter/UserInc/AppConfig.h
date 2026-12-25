/********************************************************************
 * 文件名：  AppConfig.h
 * 版本：    V2.0（2026-11-15）
 *
 * 说明：    本工程**唯一的配置入口**。
 *
 * 分层约定：
 *   AppConfig.h  ← 修改此文件即可
 *   UserMeasure  ← 传感层：芯片怎么发、怎么收、怎么挑 hit
 *   UserFlow     ← 算法层：Tf/Tr → 流速 → 流量（纯计算，不碰硬件）
 *   UserApp      ← 应用层：零点标定、组帧上报、刷新段码屏
 *   main.c       ← 只有初始化和主循环，不放业务逻辑
 ********************************************************************/

#ifndef USERINC_APPCONFIG_H_
#define USERINC_APPCONFIG_H_

/* 巡航间隔常量 */
#include "ls1d_std_measure.h"

/* ==================================================================
 * 1. 测量参数（芯片发射/接收）
 * ================================================================== */

/* 每个测量周期发射的脉冲个数。32 个是厂家例程值，脉冲越多回波越强、
 * 但单次测量时间变长 */
#define MEAS_FIRE_NUM           32

/* 每个方向要命中多少个回波（hit）。命中越多平均越好，但寄存器只有
 * 固定深度，且两端 hit 的信噪比最差，所以要裁掉一部分。 */
#define MEAS_HIT_NUM            12

/* 首尾各丢弃多少个 hit：边缘 hit 常常是半波或噪声触发，
 * 参与平均会把整组时间带偏。12 个里丢 3+3，中间 6 个参与平均。 */
#define MEAS_HIT_TRIM           3

/* 硬件自带滤波档位（芯片内部对 hit 的筛选数），与上面的软件裁剪无关。
 * 厂家例程取 3，和 MEAS_HIT_TRIM 数值相同但含义不同 */
#define MEAS_HW_FLT_RATE        3

/* 首波阈值：回波超过这个值才算一次 hit。
 * 780 偏灵敏，回波弱时能收到，但容易提前触发导致周跳 */
#define MEAS_THRESHOLD          780

/* 门控窗 1：从发射结束起等多久开始找回波、找多长时间。
 * 本管段（9015-20）水下声程 62 mm，20 °C 约 41.8 µs，加上电路与换能器
 * 延时，回波落在 68~75 µs，所以窗口从 54 µs 开到 84 µs。
 * 窗口太宽容易抓到噪声，太窄会漏掉回波 */
#define MEAS_GATE1_START_US     54
#define MEAS_GATE1_WIDTH_US     30

/* 巡航间隔（芯片内部定时自动启动下一组测量，主循环只管取结果）：
 *   0 = 0.25 s（4 帧/秒，默认）
 *   1 = 0.5  s（2 帧/秒） */
#define MEAS_CRUISE_CODE        0

#if   (MEAS_CRUISE_CODE == 0)
#define MEAS_CRUISE_TOF         MEASURE_CRUISE_TOF_0dot25s
#define APP_FRAME_MS            250     /* 每帧对应的实际时间 */
#else
#define MEAS_CRUISE_TOF         MEASURE_CRUISE_TOF_0dot5s
#define APP_FRAME_MS            500
#endif

/* ==================================================================
 * 2. 信号处理（拿到 Tf/Tr 之后怎么修）
 * ================================================================== */

#define MEAS_CYCLE_REPAIR       1

/* 一个声周期（4 MHz 换能器，水中往返一个波长）= 0.964 µs */
#define MEAS_SOUND_CYCLE_PS     ((int32_t)964000)

/* 逆流周期的标称基线 */
#define MEAS_TR_NOMINAL_PS      ((int32_t)74500000)

/* Tf/Tr 的 5 点中值滤波：抑制单帧尖峰（空泡、气泡、干扰）。
 * 0/1/2 关闭，≥3 且用奇数；会带来约 2 帧（0.5 s）延迟。 */
#define MEAS_MEDIAN_N           5

/* 飞行时间有效范围：超出就判为没抓到（空管、换能器掉线、起始沿丢失） */
#define MEAS_TOF_MIN_PS         ((uint32_t)10000000)    /* 10 µs  */
#define MEAS_TOF_MAX_PS         ((uint32_t)500000000)   /* 500 µs */

/* ==================================================================
 * 3. 时间口径（上报给上位机的 Tf/Tr 是哪一种）
 * ================================================================== */
/* 0 = 芯片测到的结束时刻绝对值，约 68.5 µs（默认，上位机按这个口径）
 * 1 = 结束时刻 − 起始沿时刻，约 41.8 µs（纯水中传播时间，仅对比用）*/
#define MEAS_FIX_START_TIME     0

/* ==================================================================
 * 4. 标定参数
 * ================================================================== */

/* 上电静水零点：开机前 N 帧当作"零流量"，取中值作为顺/逆流通道的
 * 固定延时差（静水时 Tr−Tf） */
#define APP_ZERO_FRAMES         20

/* 零点合理范围：超过 ±20 µs 说明上电时在流水或通道异常 */
#define APP_ZERO_LIMIT_PS       ((int32_t)20000000)

/* 固定延时 d：换能器自延时 + 电路 + 竖直段的总和，从 Tf/Tr 里扣掉。 */
#define FLOW_TOF_OFFSET_PS      ((uint32_t)26650000)

/* ==================================================================
 * 5. 管段几何与流量（泰安鑫海泰 9015-20 带阀超声波管段）
 * ================================================================== */
/* 声路 L：两块 45° 反射片的中心距 = 两个换能器座的轴线距。
 * 图纸顶部尺寸链标注 62，按 195 总长标定比例实测 62.14 mm。 */
#define FLOW_PATH_MM            62.0f

/* 声路与水流方向的夹角余弦：两个换能器同侧、经 45° 反射片折成轴向 */
#define FLOW_COS_THETA          1.0f

/* 计量段内径 D：图纸序号 10「φ12 孔流量管」（PP0，φ21.8×φ12-52） */
#define FLOW_PIPE_ID_MM         12.0f

/* 流速分布修正系数 K */
#define FLOW_PROFILE_K          1.0f

/* 流向 */
#define FLOW_SIGN               1

/* 流速上限，超过判为异常 */
#define FLOW_V_LIMIT_MMS        15000

/* ==================================================================
 * 6. 上报与显示
 * ================================================================== */

/* 1 = 额外打印旧格式 "tof_f =.. , tof_b =.." */
#define APP_REPORT_LEGACY_TOF   1

/* 1 = 每帧多打印一行 SONAR_FLOW（流速/流量） */
#define APP_REPORT_FLOW         1

/* 段码屏内容
 *   0 = 左 3 位 Tf、右 3 位 Tr（单位 0.1 µs，工程默认）
 *   1 = 左 3 位 Tf、右 3 位 Tr，但显示的是中值滤波后的值 */
#define APP_LCD_SHOW_TOF        1

/* 1 = 每帧都打印 SONAR_DATA / SONAR_FLOW（调试用，耗电）
 * 0 = 关闭每帧/错误打印，只留上电日志、零点和 METER_*（低功耗用） */
#define APP_REPORT_FRAME        1

/* ==================================================================
 * 7. 整机功能：电压 / 休眠 / 流量 / 定时存档 / 温度
 *    实现都在 UserMeter.c，这里只放开关和参数
 * ================================================================== */

/* ---- 7.1 电池电压（ADC）---- */
#define METER_VBAT_ENABLE       1
/* 上电把 ADC0/ADC1 各打一行，方便用万用表判断电池分压接在哪一路 */
#define METER_VBAT_BOOT_SCAN    1
/* 采样通道：ADC0 / ADC1 由板上实际走线决定 */
#define METER_VBAT_ADC_CHANNEL  ADC_CHANNEL_ADC1
/* 分压比：Vbat = Vadc * NUM / DEN。
 * 量一次 VBAT 电压，和串口 vbat_mv 对比后改这两个数。 */
#define METER_VBAT_DIV_NUM      2
#define METER_VBAT_DIV_DEN      1
/* 运行中周期打印 vbat_mv 的间隔（秒），方便上位机持续显示电压。
 * 0 = 关闭周期打印（仍保留上电和整点日志里的电压）。 */
#define METER_VBAT_REPORT_SEC   10

/* ---- 7.2 休眠 ---- */
#define METER_SLEEP_ENABLE      1
/* 0 = 只延时（调试）；1 = cpu_wait()/idle 等中断（默认，稳）；
 * 2 = POWER_SleepCPU()（PMU 休眠，需实测唤醒可靠后再用） */
#define METER_SLEEP_MODE        1

/* ---- 7.3 定时存档（片上 Flash 环形记录）---- */
#define METER_LOG_ENABLE        1
/* 数据区：0x10000 ~ 0x1FFFF，16 字节一条，容量 4095 条。
 * 程序镜像必须小于 0x10000（64 KB），运行时用链接符号自检，超了自动停用记录区。 */
#define METER_LOG_BASE_OFFSET   0x00010000u
#define METER_LOG_TOTAL_BYTES   0x00010000u
/* 记录周期（分钟）：60 = 按小时（交付默认）；1 = 每分钟一条（只做短时调试）。
 * 驱动每次写记录都会擦除 128 字节页，1 分钟模式不要长期运行。 */
#define METER_LOG_PERIOD_MIN    60
/* RTC 掉电时的默认时间（年在 RTC 里存“2000 起”，所以 26 = 2026） */
#define METER_RTC_DEFAULT_YEAR  26
#define METER_RTC_DEFAULT_MON   1
#define METER_RTC_DEFAULT_DAY   1

/* ---- 7.4 温度（PT1000 + 片上 THSENS）---- */
#define METER_TEMP_ENABLE       1
/* 测温采样次数（取中值；偶数个时取中间两个的平均） */
#define METER_TEMP_SAMPLE_NUM   5
#define METER_TEMP_SETTLE_MS    100
#define METER_TEMP_GAP_MS       5
/* PT1/PT2 = 0，PT3/PT4 = 1 */
#define METER_TEMP_PORT_NUM     0
#define METER_TEMP_PORT_DIR     0
/* 充放电档：0=90us 1=120us 2=150us 3=500us */
#define METER_TEMP_TIME_LOAD    0
#define METER_TEMP_TIME_UNLOAD  0
/* 两点标定：0℃ 和 100℃ 时测到的原始计数（用串口打印的 raw 填）。
 * 下面这组是上一版工程沿用的值，要用冰水/沸水实际复核后再改。 */
#define METER_TEMP_RAW0         65097260L
#define METER_TEMP_T0_X10       0
#define METER_TEMP_RAW1         90163285L
#define METER_TEMP_T1_X10       1000
/* 上电后先测一次温度并打印（便于确认 PT1000 接线） */
#define METER_TEMP_ON_BOOT      1

#endif /* USERINC_APPCONFIG_H_ */
