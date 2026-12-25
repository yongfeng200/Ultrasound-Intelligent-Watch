/********************************************************************
 * 文件名：  UserMeter.h
 * 版本：    V2.0（2026-12-15）
 *
 * 说明：    水表整机功能：
 *            ① 电池电压        Meter_VbatMilliVolt()
 *            ② 休眠            Meter_Idle()        由主循环调用
 *            ③ 流量（上游已有） UserFlow.c
 *            ④ 定时存档        Meter_Task() 自动完成
 *            ⑤ 温度            Meter_TempX10()
 *
 *          本模块只做“整机功能”，不碰测量时序：
 *            测量/零点/流量 仍走 UserMeasure.c → UserFlow.c → UserApp.c
 ********************************************************************/

#ifndef USERINC_USERMETER_H_
#define USERINC_USERMETER_H_

#include "AppConfig.h"

/* 温度无效时的返回值（0.1℃ 单位） */
#define METER_TEMP_INVALID      ((int16_t)-32768)

/**
 * @brief  初始化：ADC、RTC、片上 Flash 记录区扫描、恢复累计流量
 * @note   必须在上电打印日志之后、主循环之前调用
 */
void Meter_Init(void);

/**
 * @brief  周期任务：到点后测温/测电压并写一条 Flash 记录
 * @note   主循环每圈调一次；内部用 RTC 判断是否到点，平时立即返回
 */
void Meter_Task(void);

/**
 * @brief  空闲：等测量完成中断（METER_SLEEP_ENABLE/MODE）
 * @note   主循环每圈末尾调用
 */
void Meter_Idle(void);

/**
 * @brief  读一次电池电压（mV），失败或关闭时返回 0
 */
uint16_t Meter_VbatMilliVolt(void);

/**
 * @brief  测一次温度（0.1℃），失败/未标定返回 METER_TEMP_INVALID
 * @note   会临时打断声波巡航，结束后自动恢复
 */
int16_t Meter_TempX10(void);

/**
 * @brief  打印最近 n 条存档记录（n=0 表示全部）
 */
void Meter_LogDump(uint16_t n);

/**
 * @brief  当前扫描到的有效存档条数
 */
uint16_t Meter_LogCount(void);

/**
 * @brief  存档区容量（条）
 */
uint32_t Meter_LogCapacity(void);

#endif /* USERINC_USERMETER_H_ */
