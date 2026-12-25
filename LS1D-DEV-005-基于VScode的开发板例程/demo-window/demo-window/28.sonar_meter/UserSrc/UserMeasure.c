/********************************************************************
 * 文件名：  UserMeasure.c
 * 模块：    超声测量（传感层）
 *
 * 一次测量的完整流程：
 *
 *   ① 芯片按 MEAS_CRUISE_TOF（0.25 s）自动启动一组测量
 *        正向：发 32 个脉冲 → 等回波 → 记录 12 个 hit 的结束时刻
 *        反向：同上
 *   ② 测完置结果就绪中断 → resvalid_flag = 1
 *   ③ 主循环 Measure_Poll() 发现标志 → 走下面 ④~⑦
 *   ④ 指针校验：正/反向各命中 12 个才算完整，否则判 PTR 错
 *   ⑤ 每个方向取中间 6 个 hit 的平均结束时刻 → Tf、Tr
 *   ⑥ 逆流周跳修正（整周期展开）→ 5 点中值滤波 → ΔT = Tr − Tf
 *   ⑦ 打包成 MeasureSample 交给应用层
 *
 * 为什么是"中间 6 个"：
 *   结果寄存器里 hit 按时间顺序排列，最前几个常常是半波或噪声提前触发，
 *   最后几个信噪比也差；丢掉首尾各 3 个，剩下的 6 个最稳。
 *   这比直接取 hit0 稳得多，也比驱动自带的 >>3 平均（按 8 个算，实际只有
 *   6 个有效）更准——那个会带来 4/3 的整数截断误差。
 ********************************************************************/

#include "UserMeasure.h"

extern uint32_t tdc2time(uint32_t *addr, uint32_t cal_c);
extern uint32_t cal_C(uint32_t cal1_addr, uint32_t cal2_addr);

volatile uint8_t resvalid_flag = 0;

const uint8_t hit_num    = MEAS_HIT_NUM;
const uint8_t flter_num  = MEAS_HW_FLT_RATE;

/* TDC 时基 门控/延迟的 1 个计数 = 125 ns（8 MHz），即 1 µs = 8 个计数 */
#define TDC_TICK_PER_US         ((uint32_t)8)

/* 换算时间用的参考时钟周期 */
#define TDC_TIME_UNIT_PS        ((uint32_t)125000)

/* 逆流周跳修正的参考基线 */
static int32_t  s_tr_ref       = 0;
static uint8_t  s_tr_ref_valid = 0;

/* ---------------- Tf/Tr 的 N 点中值滤波 ---------------- */
#if (MEAS_MEDIAN_N >= 3)
static uint32_t s_med_f[MEAS_MEDIAN_N];
static uint32_t s_med_b[MEAS_MEDIAN_N];
static uint32_t s_med_count = 0;    /* 填充个数，没填满时不做滤波 */
static uint32_t s_med_pos   = 0;    /* 环形缓冲写指针 */

static void median_reset(void)
{
	s_med_count = 0;
	s_med_pos   = 0;
}

static uint32_t median_u32(const uint32_t *src, uint32_t n)
{
	uint32_t tmp[MEAS_MEDIAN_N];
	uint32_t i, j, v;

	for(i = 0; i < n; i++)
	{
		tmp[i] = src[i];
	}
	for(i = 1; i < n; i++)
	{
		v = tmp[i];
		j = i;
		while((j > 0) && (tmp[j - 1] > v))
		{
			tmp[j] = tmp[j - 1];
			j--;
		}
		tmp[j] = v;
	}
	return tmp[n / 2];
}

/* 压入一帧 Tf/Tr，输出滤波后的值 */
static void median_push(uint32_t fwd, uint32_t bwd, uint32_t *fwd_out, uint32_t *bwd_out)
{
	s_med_f[s_med_pos] = fwd;
	s_med_b[s_med_pos] = bwd;

	s_med_pos++;
	if(s_med_pos >= MEAS_MEDIAN_N)
	{
		s_med_pos = 0;
	}
	if(s_med_count < MEAS_MEDIAN_N)
	{
		s_med_count++;
	}

	if(s_med_count < MEAS_MEDIAN_N)
	{
		*fwd_out = fwd;
		*bwd_out = bwd;
		return;
	}

	*fwd_out = median_u32(s_med_f, MEAS_MEDIAN_N);
	*bwd_out = median_u32(s_med_b, MEAS_MEDIAN_N);
}
#else
#define median_reset()              do { } while(0)
#define median_push(f, b, fo, bo)   do { *(fo) = (f); *(bo) = (b); } while(0)
#endif

/* ==================================================================
 * 初始化
 * ================================================================== */
void Measure_Init(void)
{
	/* 门控窗 1：回波搜索窗 */
	MeasureGate_InitTypeDef gate1 =
	{
		0,
		MEAS_GATE1_START_US * TDC_TICK_PER_US,
		0,
		MEAS_GATE1_WIDTH_US * TDC_TICK_PER_US,
		0,
		0
	};

	/* 门控窗 2 */
	MeasureGate_InitTypeDef gate2 =
	{
		1,
		7 * TDC_TICK_PER_US - 1,
		0,
		1,
		0,
		1
	};

	/* 1) 驱动默认值 声纳模块上电 */
	MEASURE_DefaultInit();
	POWER_SonarOffConfig(RESET);

	/* 2) 巡航间隔 */
	MEASURE_SetCruiseTOF(MEAS_CRUISE_TOF);
	median_reset();
	s_tr_ref_valid = 0;                 /* 重新起步，周跳基准不沿用旧值 */

	/* 3) 发射/接收参数 */
	MEASURE_SetPulseWaveFireNum(MEAS_FIRE_NUM);        /* 每组发 32 个脉冲   */
	MEASURE_SetPulseWaveHitNum(hit_num);               /* 每方向要求 12 个命中 */
	MEASURE_SetPulseFirstWaveThreshold(MEAS_THRESHOLD);/* 首波触发阈值       */

	/* 4) 由软件取中间 6 个 hit 平均 */
	MEASURE_SetAutoCalculateMode(DISABLE);
	MEASURE_SetAutoCalculateHitNum(hit_num - 1);
	MEASURE_SetAutoCalculateFltRate(flter_num);

	/* 5) 发射包长度 */
	MEASURE_SetPulseWaveTailEnd(MEAS_FIRE_NUM + 1);
	MEASURE_SetPulseWaveWaitEnd(MEAS_FIRE_NUM + 6);

	/* 6) 两个门控窗 */
	MEASURE_TdcSetWindow(&gate1);
	MEASURE_TdcSetWindow(&gate2);

	/* 7) TDC 校准：测量后自动重算 */
	MEASURE_SetTdcAutoCalPre(DISABLE);
	MEASURE_SetTdcAutoCalPst(ENABLE);

	/* 8) 波形模式：不开宽脉冲/波峰模式，开首波模式 */
	MEASURE_SetPulseWaveWideMode(DISABLE);
	MEASURE_SetFirstPulseWaveMode(ENABLE);
	MEASURE_SetPulseWaveHitIgnNum(0);

	/* 9) 清历史结果、中断 */
	MEASURE_ClearTdcResReg();
	MEASURE_ClearTdcCalReg();
	MEASURE_ClearResPtrReg();
	MEASURE_ITConfig(MEASURE_INT_RES_READ, ENABLE);
	MEASURE_ClearResITAndReadFlag();
	MEASURE_SetWatchDog(ENABLE);

	resvalid_flag = 0;

	/* 10) 巡航模式：后全靠芯片自己定时启动 */
	MEASURE_SetCruiseMode(MEASURE_CRUISE_MODE_TOF);
}

/* ==================================================================
 * 取一个方向中间 6 个 hit 的平均结束时刻（ps）
 * ================================================================== */
static uint32_t mean_hit_ps(const MeasureTdcCal_StateTypeDef *cal,
                            MeasureDirection_StateTypeDef dir)
{
	uint32_t sum = 0;
	uint32_t i;
	uint32_t n = (uint32_t)hit_num - 2u * (uint32_t)MEAS_HIT_TRIM;

	for(i = (uint32_t)MEAS_HIT_TRIM;
	    i < ((uint32_t)hit_num - (uint32_t)MEAS_HIT_TRIM);
	    i++)
	{
		/* 取第 i 个 hit 的原始计数 按校准常数换算成 ps */
		sum += MEASURE_GetDtofConvertPsValue(
				MEASURE_GetResData(cal, (MeasureResIndex_StateTypedef)i, dir),
				TDC_TIME_UNIT_PS);
	}

	return sum / n;
}

/* ==================================================================
 * 逆流整周期展开
 * ================================================================== */
#if MEAS_CYCLE_REPAIR
static int32_t snap_to_period(int32_t value_ps, int32_t ref_ps)
{
	const int32_t period = MEAS_SOUND_CYCLE_PS;
	int32_t diff = value_ps - ref_ps;
	int32_t k;

	if(diff >= 0)
	{
		k = (diff + period / 2) / period;
	}
	else
	{
		k = -(((-diff) + period / 2) / period);
	}

	return value_ps - k * period;
}

static uint32_t repair_cycle(uint32_t tr_ps)
{
	if(s_tr_ref_valid == 0)
	{
		/* 第一帧：以标称基线为准选分支 */
		s_tr_ref = snap_to_period((int32_t)tr_ps, MEAS_TR_NOMINAL_PS);
		s_tr_ref_valid = 1;
		return (uint32_t)s_tr_ref;
	}

	/* 以上一帧修正后的值为参考，跟着水流走 */
	s_tr_ref = snap_to_period((int32_t)tr_ps, s_tr_ref);
	return (uint32_t)s_tr_ref;
}
#endif

/* ==================================================================
 * 轮询取一组结果
 * ================================================================== */
uint32_t Measure_Poll(MeasureSample *out)
{
	MeasureTdcCal_StateTypeDef tdc_cal;
	uint32_t end_f_ps, end_b_ps;
	uint32_t tof_f, tof_b;
	uint32_t med_f, med_b;

#if MEAS_FIX_START_TIME
	uint32_t start_f, start_b;
	uint32_t start_f_ps, start_b_ps;
#endif

	/* 中断标志 */
	if(resvalid_flag == 0)
	{
		return MEASURE_NONE;
	}
	resvalid_flag = 0;

	/* ① 指针校验：超时、某个方向命中数不足 12 个
	 *    信号弱/换能器耦合差报错 */
	if(MEASURE_ExpectResPtr() == ERROR)
	{
		return MEASURE_PTR_ERR;
	}

	/* ② 读回本次的 TDC 校准常数 */
	if(MEASURE_GetTdcCal(&tdc_cal) != SUCCESS)
	{
		return MEASURE_CAL_ERR;
	}

	/* ③ 补齐逆流方向的校准常数 */
	tdc_cal.BackwardCal_C = cal_C(StsBwd + 4, StsBwd + 8);
	MEASURE_WriteTdcCalToReg(&tdc_cal);

	/* ④ 起始沿时刻（只有 MEAS_FIX_START_TIME = 1 时参与计算） */
#if MEAS_FIX_START_TIME
	start_f    = tdc2time((uint32_t *)StsFwd, tdc_cal.ForwardCal_C);
	start_b    = tdc2time((uint32_t *)StsBwd, tdc_cal.BackwardCal_C);
	start_f_ps = MEASURE_GetDtofConvertPsValue(start_f, TDC_TIME_UNIT_PS);
	start_b_ps = MEASURE_GetDtofConvertPsValue(start_b, TDC_TIME_UNIT_PS);
#endif

	/* ⑤ 每个方向中间 6 个 hit 的平均结束时刻 */
	end_f_ps = mean_hit_ps(&tdc_cal, ForwardDirction);
	end_b_ps = mean_hit_ps(&tdc_cal, BackwardDirction);

#if MEAS_FIX_START_TIME
	tof_f = (end_f_ps > start_f_ps) ? (end_f_ps - start_f_ps) : 0;
	tof_b = (end_b_ps > start_b_ps) ? (end_b_ps - start_b_ps) : 0;
#else
	tof_f = end_f_ps;
	tof_b = end_b_ps;
#endif

	/* ⑥ 量程检查：空管、换能器未接、起始沿丢失会得到 0 值 */
	if((tof_f < MEAS_TOF_MIN_PS) || (tof_f > MEAS_TOF_MAX_PS) ||
	   (tof_b < MEAS_TOF_MIN_PS) || (tof_b > MEAS_TOF_MAX_PS))
	{
		out->tf_ps   = tof_f;
		out->tr_ps   = tof_b;
		out->dtof_ps = 0;
		out->valid   = 0;
		return MEASURE_REJECT;
	}

	/* ⑦ 逆流周跳修正 */
#if MEAS_CYCLE_REPAIR
	tof_b = repair_cycle(tof_b);
#endif

	/* ⑧ Tf/Tr 各做一次中值滤波，抑制单帧尖峰 */
	median_push(tof_f, tof_b, &med_f, &med_b);
	tof_f = med_f;
	tof_b = med_b;

	/* ⑨ 输出。时差用滤波后的两个时间相减，保证串口、屏、流量三处一致 */
	out->tf_ps   = tof_f;
	out->tr_ps   = tof_b;
	out->dtof_ps = (int32_t)tof_b - (int32_t)tof_f;
	out->valid   = 1;
	return MEASURE_OK;
}
