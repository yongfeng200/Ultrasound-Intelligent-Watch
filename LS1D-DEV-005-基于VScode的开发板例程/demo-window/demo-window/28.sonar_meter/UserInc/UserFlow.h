/********************************************************************
 * 文件名：  UserFlow.h
 * 模块：    流量计算（算法层）
 *
 * 职责：把 Tf、Tr 换算成流速和流量，并累积体积。纯计算，不碰硬件、
 *       不打印、不显示，方便单独测试和标定。
 *
 * 公式（时差法，单声道、反射式 U 型声路）：
 *
 *     Tf' = Tf − d − (zero < 0 ? |zero| : 0)     顺流"水里"的旅行时间
 *     Tr' = Tr − d − (zero > 0 ?  zero  : 0)     逆流"水里"的旅行时间
 *     v   = L / (2·cosθ) · (1/Tf' − 1/Tr')
 *     Q   = K · S · v ,  S = πD²/4
 *
 *   L     声路长度（本管段 62 mm，见 AppConfig.h）
 *   θ     声路与水流夹角（U 型轴向段与水流平行，cosθ = 1）
 *   d     固定延时（换能器+电路+竖直段，26.65 µs）
 *   zero  顺/逆流通道的零点差（静水时 Tr−Tf，由应用层上电测出）
 *   K     流速分布修正系数（层流 0.75 / 湍流 0.85~0.90，靠标定）
 *   D     计量段内径（φ12，不是 DN20）
 *
 * 为什么不用补偿声速：
 *   1/Tf' − 1/Tr' 里已经把声速 c 约掉了（Tf' ∝ 1/c），温度只通过
 *   d 里的竖直段、零点漂移和 K(Re) 影响结果，属于二阶量。
 *
 * 单位约定：
 *   Tf/Tr/dtof 全部用 ps（整数，芯片原生单位），内部转 float 计算；
 *   本工程按 -msingle-float 编译，**不能用 double**（会退化成软浮点）。
 ********************************************************************/

#ifndef USERINC_USERFLOW_H_
#define USERINC_USERFLOW_H_

#include "AppConfig.h"

/* 一次计算的输入：三个时间都用 ps */
typedef struct
{
	uint32_t tf_ps;     /* 顺流飞行时间 */
	uint32_t tr_ps;     /* 逆流飞行时间 */
	int32_t  dtof_ps;   /* 时差 Tr − Tf（未扣零点） */
} FlowInput;

/* 一次计算的结果 */
typedef struct
{
	uint8_t  valid;         /* 1 = 本次数据可用 */
	int32_t  dtof_ps;       /* 扣掉零点后的时差，ps */
	int32_t  velocity_mms;  /* 孔内流速，mm/s，带符号（正 = 正流） */
	int32_t  flow_mls;      /* 瞬时流量，mL/s，带符号 */
	long long total_ml;     /* 上电以来累积体积，mL，带符号（倒流会减） */
	uint32_t sample_cnt;    /* 累计有效帧数 */
} FlowResult;

/* 当前生效的几何/标定参数（调试、上电日志用） */
typedef struct
{
	float    path_mm;           /* 声路长度 L，mm        */
	float    cos_theta;         /* 声路与水流夹角余弦    */
	float    pipe_id_mm;        /* 计量段内径 D，mm      */
	float    profile_k;         /* 流速分布修正系数 K    */
	uint32_t tof_offset_ps;     /* 固定延时 d，ps        */
	int32_t  zero_dtof_ps;      /* 顺/逆流通道零点差，ps */
	int32_t  sign;              /* 流向系数 +1 / −1      */
} FlowConfig;

/**
 * @brief  初始化流量模块（装载 AppConfig.h 里的几何参数）
 */
void Flow_Init(void);

/**
 * @brief  设置静水零点（顺/逆流通道的固定延时差，ps）
 * @note   由应用层在上电静水时测出；同时作用于分子（时差）和分母（逆流时间）
 */
void Flow_SetZero(int32_t zero_dtof_ps);

/**
 * @brief  从 Flash 记录恢复累计体积（mL）
 * @note   重启后调用，避免累计量从 0 重新开始（记录里保存的是 32 位）
 */
void Flow_RestoreTotal(uint32_t total_ml);

/**
 * @brief  读回当前配置（几何参数、d、K、零点），上电日志用
 */
void Flow_GetConfig(FlowConfig *out);

/**
 * @brief  喂一帧数据，换算流速/流量并累积体积
 * @param  in      Tf/Tr/dtof（ps）
 * @param  dt_ms   距上一帧的时间间隔（ms），用于累积体积
 * @return 1 = 本帧有效；0 = 被合理性检查剔除
 */
uint8_t Flow_Update(const FlowInput *in, uint32_t dt_ms);

/**
 * @brief  取最近一次结果（副本）
 */
void Flow_GetResult(FlowResult *out);

#endif /* USERINC_USERFLOW_H_ */
