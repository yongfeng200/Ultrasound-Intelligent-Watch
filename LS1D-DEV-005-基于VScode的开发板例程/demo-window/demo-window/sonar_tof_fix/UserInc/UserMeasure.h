/*
 * UserMeasure.h
 *
 *  Created on: 2021年10月27日
 *      Author: lixin
 */

#ifndef USERINC_USERMEASURE_H_
#define USERINC_USERMEASURE_H_

#include "ls1d_std_measure.h"
#include "ls1d_std_printf.h"
#include "ls1d_std_power.h"
#include "Filter.h"
//#include "tasks.h"
#define MeasureResultCaculateNummber	((uint32_t)32)//80
#define MaxPulseHitInterval			((int)0x112A88) 	//1.125us
#define MinPulseHitInterval			((int)0xd59F8)		//0.875us
#define HitIntervalDownRange		((int)(0 - 0xd59F8))		//0.875us
#define HitIntervalUpRange			((int)0xd59F8)		//0.875us
#define MaxDtofRange			  	((int)0x1C9C38)	    //1.875us
#define MinDtofRange			  	((int)(0 - 0x1C9C38))	    //1.875us
#define AMC_Threshold	   			12
int temper_shift;
typedef struct
{
    uint32_t money_current;			//本期购买的金额
    uint32_t money_total;			//累计金额
    uint32_t money_residual;		//本期购买的金额
}WaterMeterMoneyData;


typedef struct{
    uint32 nb_trigger;			/*NB发送数据触发时间间隔*/
    uint32 forward_cubage_interger;//水总累计容积，单位为毫升（1mL）
    uint32 backward_cubage_interger;//水总累计容积，单位为毫升（1mL）
    uint32_t battery_voltage;		/*电池电压*/
    uint32 capacity_purchased;		//购买的容积
    uint32 forward_total_cubage;	//水总累计容积，单位为升（1L）
    uint32 backward_total_cubage;	//水总累计容积，单位为升（1L）
    uint32 residual_cubage;		//剩余容积(单位L)
    uint32_t total_run_time; 	//系统运行累积时间(单位h)
    int32 water_speed;			//水流速(单位L)
    uint32_t upload_total;			//上传次数
    uint32_t upload_success_count;	//上传成功次数
    float forward_cubage_fraction;	//水总累计容积，单位为毫升（0.000001mL）
    float backward_cubage_fraction;//水总累计容积，单位为毫升（0.000001mL）
    uint16_t signal_gain;			/* 信号增益 */
    uint8_t balance_date;			/* 结算日 */
    uint8_t read_meter_date;		/* 抄表日 */
    int negative_cubage_count;
//	WaterMeterMoneyData money;
}pMeasureData;




typedef struct
{
    int fwd_pass_time;
    int bwd_pass_time;
    int dtof_time;
}SonarRecordData;

struct ZeroPositionMeasureStructure
{
    int  standard_value;//17.15数据格式时差值
    short shift_value;	//偏移量ps
    uint16_t step;			//零位测量的步骤
    int count;
}zero_position;


/**
 * @说明 测量初始化定义
 */
typedef struct
{
    int dtof_last;//dtof 上一次值
    int dtof_current;//dtof 当前值
    int delt;		//修正的脉冲的1个周期值
    uint16_t count;	//异常值累计
    uint16_t flag;
}DtofRepairStructure;


/**
 * @说明 测量初始化定义
 */
typedef struct
{
    uint8_t precal_enable;
    uint8_t pstcal_enable;
    uint8_t wave_wide_enable;
    uint8_t Cal_Neg_Edge;
}Sonar_Calibation_Ctrl;

typedef struct
{

    uint16_t count;
    uint16_t adc_value;
    uint16_t temprature;
    uint16_t temp_low_count;
    int temp_offset;
}Ntc_Measure_Ctrl;

extern pMeasureData MeasureRecord;
extern MedianFilterStructData dtof_filter;
extern MedianFilterStructData fwd_filter;
extern MedianFilterStructData bwd_filter;
extern SonarRecordData measure_rawdata[MeasureResultCaculateNummber + 1];
extern DtofRepairStructure Dtof_Repair_Data;
extern uint32_t caculate_index;
extern uint32_t transducer_state;
extern const uint32_t Threshold_default;
extern const uint8_t hit_num  ;
extern const uint8_t flter_num  ;
extern Sonar_Calibation_Ctrl calib_ctrl;
extern Ntc_Measure_Ctrl NTC_measure;
extern uint16_t MeasureDataIRQProcess(SonarRecordData *record);
extern float WaterVolumeMoneyCalculate(uint32_t fwd_fly_time,uint32_t bwd_fly_time,int dtof,uint8 work_mode);
extern ErrorStatus SonarExpectResPtr(void);
extern ErrorStatus SonarGetTdcCal(MeasureTdcCal_StateTypeDef *cal);
ErrorStatus Dtof_Repair(DtofRepairStructure *repair_structure);
//extern void PrintfSonarRegister(void);
extern uint16_t MEASURE_GetManualTempValue(uint8 work_mode);
extern int MEASURE_GetManualTempComValue(int dtof);
extern void StandardMeasureInit(void);
extern void StandardMeasureInit(void);
extern uint32_t MeasureTempOnce(uint32_t *raw_out);
/* 声波时差 → 瞬时流量（单位 0.001 m³/h） */
extern uint8_t  SonarFlowCalibrated(void);
extern int32_t  SonarDtofToFlowMilli(uint32_t dtof);
extern void     MeasureTempScan(void);
extern int      MeasureTempToC_x10(uint32_t raw);
extern void     MeasureTempShow(void);
/* 返回：0=本次没有新结果；1=有效数据；2=收到结果但被剔除（飞行时间超范围/指针错误） */
extern uint32_t MeasureDataProcess(uint32_t *fwd_fly_time,
                                   uint32_t *bwd_fly_time,
                                   int32_t *dtof);
extern uint32_t SonarFrameSequence(void);
extern uint32_t SonarFrameFlags(void);
/* Compatibility identity function; no cycle folding. */
extern int32_t  SonarRepairDtof(int32_t dtof);
/* ΔT 滤波：量程/野值/变化率检查 + 5 点中值；返回 1 有效，0 剔除 */
extern uint8_t  SonarFilterDtof(int32_t raw, int32_t *out);
/* 清空滤波窗口（测温重新初始化声波后调用） */
extern void     SonarFilterReset(void);
/* 用滤波后的 ΔT 计算流速/流量 */
extern void     SonarFlowCalc(uint32_t fwd_ps, uint32_t bwd_ps, int32_t dtof_ps,
                              int32_t *v_mms, int32_t *q_milli);
/* 累计体积（mL），dt_ms 为采样间隔 */
extern void     SonarFlowAccumulate(int32_t q_milli, uint32_t dt_ms);
extern uint32_t SonarFlowTotalMl(void);
extern void     SonarFlowResetTotal(void);
/* 信号强度 / 信号质量 */
typedef struct
{
    uint8_t  sq_f;      /* 顺流信号质量 0~100 */
    uint8_t  sq_b;      /* 逆流信号质量 0~100 */
    uint8_t  hit_f;     /* 顺流命中个数 0~hit_num */
    uint8_t  hit_b;     /* 逆流命中个数 0~hit_num */
    int32_t  pp_f;      /* 顺流 12 个 hit 的极差，ps */
    int32_t  pp_b;      /* 逆流 12 个 hit 的极差，ps */
    uint32_t w_f;       /* 顺流首波脉宽（粗衡量信号强弱） */
    uint32_t w_b;       /* 逆流首波脉宽 */
} SonarQuality_t;

/* 诊断：逐 hit 打印顺逆流时差，单位 ps */
extern void     MeasureHitDump(void);
extern uint8_t  MeasureQuality(SonarQuality_t *q);

#endif
