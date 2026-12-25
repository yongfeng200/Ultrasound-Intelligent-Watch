/********************************************************************
 * 文件名：  UserMeasure.h
 * 模块：    超声测量（传感层）
 *
 * 功能：
 *   1. 配置 LS1D 的 TOF 巡航测量（脉冲数 / 命中数 / 阈值 / 门控窗 / 间隔）；
 *   2. 芯片每完成一组测量，从结果寄存器里取出顺流、逆流各 12 个 hit；
 *   3. 丢掉首尾各 3 个，取中间 6 个的平均结束时刻，得到 Tf、Tr（ps）；
 *   4. 对逆流做整周期修正（周跳兜底），再对 Tf/Tr 各做 5 点中值滤波；
 *   5. 时差 ΔT = Tr − Tf。
 *
 * 数据流：
 *   Measure_Init()  →  芯片按 0.25 s 自动巡航
 *   （测量完成中断置 resvalid_flag）
 *   Measure_Poll()  →  MeasureSample{tf, tr, dtof, valid}
 ********************************************************************/

#ifndef USERINC_USERMEASURE_H_
#define USERINC_USERMEASURE_H_

#include "AppConfig.h"
#include "ls1d_std_measure.h"
#include "ls1d_std_printf.h"
#include "ls1d_std_power.h"

/* ---------------- 返回值 ---------------- */
#define MEASURE_NONE        0   /* 本轮还没有新数据（中断没来），出参不变 */
#define MEASURE_OK          1   /* 取到一组有效数据，出参已更新 */
#define MEASURE_REJECT      2   /* 收到数据但时间超量程（空管/丢波），出参是这次的真实值 */
#define MEASURE_PTR_ERR     3   /* 结果指针校验失败（超时/命中数不齐），出参不变 */
#define MEASURE_CAL_ERR     4   /* TDC 校准寄存器读取失败，出参不变 */

/* ---------------- 一组测量结果 ---------------- */
typedef struct
{
	uint32_t tf_ps;     /* 顺流飞行时间，ps（中间 6 hit 平均 + 中值滤波后） */
	uint32_t tr_ps;     /* 逆流飞行时间，ps（周跳修正 + 中值滤波后）       */
	int32_t  dtof_ps;   /* 时差 Tr − Tf，ps，有符号                        */
	uint8_t  valid;     /* 1 = 本组有效                                    */
} MeasureSample;

/* 芯片要求的命中数 / 硬件滤波档位（驱动 API 需要 uint8_t 变量，不是宏） */
extern const uint8_t hit_num;
extern const uint8_t flter_num;

/* 结果就绪标志：测量完成中断里置 1，Measure_Poll() 取走后清 0 */
extern volatile uint8_t resvalid_flag;

/**
 * @brief  初始化并启动芯片内部 TOF 巡航（调用一次即可，之后芯片自己测）
 * @note   调用前必须已完成 SystemClock()/UartInit()/GPIOInit()
 */
void Measure_Init(void);

/**
 * @brief  轮询取一组测量结果（主循环里反复调用，没有新数据时立刻返回）
 * @param  out  输出：本组结果；MEASURE_NONE 时保持原值
 * @return MEASURE_NONE / MEASURE_OK / MEASURE_REJECT / MEASURE_PTR_ERR
 */
uint32_t Measure_Poll(MeasureSample *out);

#endif /* USERINC_USERMEASURE_H_ */
