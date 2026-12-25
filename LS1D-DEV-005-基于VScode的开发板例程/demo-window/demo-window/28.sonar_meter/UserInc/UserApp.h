/********************************************************************
 * 文件名：  UserApp.h
 * 模块：    应用层（把各模块串成一条线）
 *
 * 职责：
 *   1. 上电日志与模块初始化；
 *   2. 上电静水零点标定（顺/逆流通道的固定延时差）；
 *   3. 每帧：测量 → 流量 → 串口上报 → 段码屏；
 *   4. 错误帧的上报（PTR / TDC 校准 / 超量程）。
 *
 * 调用方式：
 *   main() 里 App_Init() 一次，然后 while(1) 里反复 App_Task()。
 *   App_Task() 自己会判断"有没有新数据"，没有就立刻返回，不阻塞。
 ********************************************************************/

#ifndef USERINC_USERAPP_H_
#define USERINC_USERAPP_H_

/**
 * @brief  应用层初始化（打印上电日志、初始化流量模块、清零点状态）
 * @note   调用前必须已完成 SystemClock()/GPIOInit()/UartInit()/LCD_Init()
 */
void App_Init(void);

/**
 * @brief  应用层主任务（主循环里反复调用，建议 50 ms 一次）
 */
void App_Task(void);

#endif /* USERINC_USERAPP_H_ */
