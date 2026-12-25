/********************************************************************
 * 文件名：  main.c
 * 版本：    V3.0（2026-12-15）
 *
 * 说明：    sonar_meter —— 超声波水表固件（整机五项）
 *
 *     ① 测 Tf / Tr            → UserMeasure.c  （传感层）
 *     ② 算流速 / 流量          → UserFlow.c     （算法层）
 *     ③ 零点、上报、显示       → UserApp.c      （应用层）
 *     ④ 电压/休眠/存档/温度    → UserMeter.c    （整机层）
 *     ⑤ 板级初始化和主循环     → 本文件
 *
 *   主流程：
 *     SystemClock/GPIO/UART/LCD 初始化
 *       → App_Init()       打印上电日志、初始化流量模块
 *       → Measure_Init()   芯片进入 0.25 s 巡航测量
 *       → Meter_Init()     RTC / ADC / Flash 记录区 / 上电温度
 *       → while(1) { App_Task(); Meter_Task(); 喂狗; Meter_Idle(); }
 *
 *   所有可调参数都在 UserInc/AppConfig.h 里
 ********************************************************************/

#include "Main.h"
#include "AppConfig.h"
#include "UserApp.h"
#include "UserLcd.h"
#include "UserMeasure.h"
#include "UserMeter.h"

/* SDK 的按键中断文件里有一句 extern uint32_t key_mode;
   这里保留定义，避免以后接按键时链接报未定义 */
uint32_t key_mode;

int main(void)
{
	/* 看门狗拉到最长，喂狗在主循环里 */
	WDG_SetWatchDog(0x80007fff);

	/* ---------- 板级初始化 ---------- */
	SystemClock();                  /* 8M 主频 + 32K 低速时钟（LSE）      */
	GPIOInit();                     /* GPIO，含段码屏引脚复用             */
	UartInit(115200, 2400);         /* UART0=115200 调试/上位机，UART1=2400 */
	LCD_Init(5);                    /* 段码屏：刷新率 5，上电全亮 1 s     */

	/* ---------- 应用初始化 ---------- */
	App_Init();                     /* 上电日志 + 流量模块配置            */
	Measure_Init();                 /* 芯片进入 TOF 巡航模式              */
	EXTI_EnableInt();               /* 打开中断：测量完成会置 resvalid_flag */

	/* ---------- 整机五项：RTC / ADC / Flash 记录区 / 上电温度 ---------- */
	WDG_DogFeed();
	Meter_Init();

	/* 先给屏一个 0 值画面，避免上电后一直是全灭 */
	Screen_BothTofPage(0, 0);

	/* ---------- 主循环 ---------- */
	while(1)
	{
		App_Task();                 /* 有新数据就处理，没有就立刻返回     */
		Meter_Task();               /* 到点存档（小时/分钟）+ 测温 + 测电压 */
		WDG_DogFeed();              /* 喂狗                              */
		Meter_Idle();               /* 休眠（METER_SLEEP_ENABLE）或短暂延时 */
	}

	return 0;
}
