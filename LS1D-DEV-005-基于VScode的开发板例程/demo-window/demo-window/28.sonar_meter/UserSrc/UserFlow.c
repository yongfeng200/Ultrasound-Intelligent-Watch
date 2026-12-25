/********************************************************************
 * 文件名：  UserFlow.c
 * 模块：    流量计算（算法层）
 *
 * 实现要点：
 *   1. 时差先用整数算（ps，精确），只做一次乘除；若先求两个倒数再相减，
 *      单精度在 4×10⁴ 附近的舍入会把小流速算飞。
 *   2. 全程 float —— 本工程用 -msingle-float 编译，double 会退化成软浮点。
 *   3. 不引用 math.h/cosf()：cosθ 直接由 AppConfig.h 给常量，省掉 libm。
 *   4. 累积体积用 32 位中间量，避免 64 位除法把 __divdi3 拉进来。
 ********************************************************************/

#include "UserFlow.h"

/* ---------------- 内部状态 ---------------- */
static FlowConfig s_cfg;    /* 当前生效的几何/标定参数 */
static FlowResult s_res;    /* 最近一次结果           */

/* 4 舍 5 入到整数（正负都按远离 0 取整，保证倒流对称） */
static int32_t flow_round(float v)
{
	if(v >= 0.0f)
	{
		return (int32_t)(v + 0.5f);
	}
	return (int32_t)(v - 0.5f);
}

/* ------------------------------------------------------------------
 * 核心公式：v = L/(2cosθ) · ΔT / (Tf'·Tr')
 *
 * 分母里的 Tf'、Tr' 是"水里"的旅行时间 = 原始时间 − 固定延时 d；
 * 顺/逆流通道的零点差 zero 按"谁慢扣谁"的原则一并扣掉，
 * 这样静水时 Tf' = Tr'、v 正好为 0，分子分母口径一致。
 *
 * 注意 ΔT 必须已经扣过零点（调用方传入扣好的 dt_ps）。
 * ------------------------------------------------------------------ */
static float flow_velocity_f(const FlowInput *in, int32_t dt_ps)
{
	int32_t tf_ps;
	int32_t tr_ps;
	float   tf;
	float   tr;
	float   ratio;

	if(s_cfg.cos_theta < 0.001f)
	{
		return 0.0f;                        /* 参数非法，避免除 0 */
	}

	tf_ps = (int32_t)in->tf_ps - (int32_t)s_cfg.tof_offset_ps;
	tr_ps = (int32_t)in->tr_ps - (int32_t)s_cfg.tof_offset_ps;

	if(s_cfg.zero_dtof_ps > 0)
	{
		tr_ps -= s_cfg.zero_dtof_ps;        /* 逆流慢：从 Tr 扣 */
	}
	else
	{
		tf_ps += s_cfg.zero_dtof_ps;        /* 顺流慢：从 Tf 扣（zero 为负） */
	}

	if(tf_ps <= 0 || tr_ps <= 0)
	{
		return 0.0f;                        /* d 填得比飞行时间还大，宁可不出数 */
	}

	tf = (float)tf_ps;
	tr = (float)tr_ps;

	/* ΔT/(Tf'·Tr') 单位 1/ps，×1e12 换成 1/s */
	ratio  = (float)dt_ps / (tf * tr);
	ratio *= 1.0e12f;

	/* L 由 mm 换成 m：×0.001 */
	return (s_cfg.path_mm * 0.001f) / (2.0f * s_cfg.cos_theta) * ratio * s_cfg.profile_k;
}

/* ------------------------------------------------------------------
 * 流速 → 瞬时流量
 *   A = πD²/4 (mm²)
 *   v(mm/s) × A(mm²) = mm³/s，÷1000 = mL/s
 * ------------------------------------------------------------------ */
static int32_t flow_from_velocity(int32_t velocity_mms)
{
	float area_mm2;

	area_mm2 = 3.14159265f * s_cfg.pipe_id_mm * s_cfg.pipe_id_mm * 0.25f;
	return flow_round((float)velocity_mms * area_mm2 * 0.001f);
}

/* ==================================================================
 * 对外接口
 * ================================================================== */

void Flow_Init(void)
{
	s_cfg.path_mm       = FLOW_PATH_MM;
	s_cfg.cos_theta     = FLOW_COS_THETA;
	s_cfg.pipe_id_mm    = FLOW_PIPE_ID_MM;
	s_cfg.profile_k     = FLOW_PROFILE_K;
	s_cfg.tof_offset_ps = FLOW_TOF_OFFSET_PS;
	s_cfg.zero_dtof_ps  = 0;            /* 等应用层上电标定 */
	s_cfg.sign          = FLOW_SIGN;

	s_res.valid        = 0;
	s_res.dtof_ps      = 0;
	s_res.velocity_mms = 0;
	s_res.flow_mls     = 0;
	s_res.total_ml     = 0;
	s_res.sample_cnt   = 0;
}

void Flow_SetZero(int32_t zero_dtof_ps)
{
	s_cfg.zero_dtof_ps = zero_dtof_ps;
}

void Flow_RestoreTotal(uint32_t total_ml)
{
	/* 上电从 Flash 最后一条记录恢复累计量，避免每次重启从 0 重新累计 */
	s_res.total_ml = (long long)total_ml;
}

void Flow_GetConfig(FlowConfig *out)
{
	if(out != 0)
	{
		*out = s_cfg;
	}
}

void Flow_GetResult(FlowResult *out)
{
	if(out != 0)
	{
		*out = s_res;
	}
}

uint8_t Flow_Update(const FlowInput *in, uint32_t dt_ms)
{
	int32_t dt_ps;
	int32_t v_mms;
	int32_t q_mls;
	float   v;

	s_res.valid = 0;

	if((in == 0) || (in->tf_ps == 0) || (in->tr_ps == 0))
	{
		return 0;                           /* 没抓到回波 */
	}

	/* 1) 扣零点、定方向 */
	dt_ps = (in->dtof_ps - s_cfg.zero_dtof_ps) * s_cfg.sign;

	/* 2) 换算流速（分母同样扣掉 d 和零点） */
	v     = flow_velocity_f(in, dt_ps);
	v_mms = flow_round(v * 1000.0f);

	/* 3) 合理性检查：空管/失配时长时差会算出离谱的流速 */
	if(v_mms > FLOW_V_LIMIT_MMS || v_mms < -FLOW_V_LIMIT_MMS)
	{
		return 0;
	}

	q_mls = flow_from_velocity(v_mms);

	/* 4) 存结果 */
	s_res.dtof_ps      = dt_ps;
	s_res.velocity_mms = v_mms;
	s_res.flow_mls     = q_mls;
	s_res.valid        = 1;
	s_res.sample_cnt++;

	/* 5) 累积体积：mL/s × ms ÷ 1000 = mL
	      用 32 位中间量：|q| 最大约 1130 mL/s，×60000 也才 6.8e7，不会溢出；
	      总累积量本身仍是 64 位，只做加法，不需要 64 位除法。 */
	if(dt_ms > 0 && dt_ms < 60000)
	{
		s_res.total_ml += (int32_t)((q_mls * (int32_t)dt_ms) / 1000);
	}

	return 1;
}
