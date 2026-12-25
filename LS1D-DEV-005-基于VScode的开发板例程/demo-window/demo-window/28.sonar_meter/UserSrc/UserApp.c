/********************************************************************
 * 文件名：  UserApp.c
 * 模块：    应用层
 *
 * 把测量（UserMeasure）、流量（UserFlow）、上报（UART）、显示（UserLcd）
 * 串成一条完整的线：
 *
 *   主循环每 50 ms 调一次 App_Task()
 *     │
 *     ├─ Measure_Poll() = NONE ─────► 芯片没测完，直接返回
 *     ├─ Measure_Poll() = OK ───────► ① 帧号 +1，先上报原始 Tf/Tr
 *     │                                ② 前 20 帧：收集 ΔT 做静水零点（中值）
 *     │                                ③ 之后：算流量，上报 SONAR_FLOW
 *     │                                ④ 刷新段码屏
 *     ├─ Measure_Poll() = REJECT ───► 打印被剔除的原始时间
 *     └─ PTR / CAL 错误 ────────────► 打印错误码
 *
 ********************************************************************/

#include "Main.h"
#include "AppConfig.h"
#include "UserMeasure.h"
#include "UserFlow.h"
#include "UserApp.h"
#include "UserLcd.h"

/* ---------------- 运行状态 ---------------- */
static uint32_t      s_seq       = 0;   /* 有效帧计数（也是上报里的序号） */
static uint32_t      s_last_seq  = 0;   /* 上一帧的序号，用来算时间间隔   */
static MeasureSample s_sample;          /* 最近一帧测量结果               */

/* 上电静水零点标定的采样缓冲 */
static int32_t  s_zero_buf[APP_ZERO_FRAMES];
static uint32_t s_zero_n    = 0;
static uint8_t  s_zero_done = 0;

/* ==================================================================
 * 上电日志
 * ================================================================== */
static void app_print_boot_log(void)
{
	FlowConfig cfg;

	printf("SONAR_READY,baud=115200,format=SONAR,v2\r\n");
	printf("SONAR_RESET,source=%x\r\n", (unsigned)POWER_GetResetSource());

	printf("SONAR_CLOCK,inte8m=%d,osc32k=%x,timing=%x\r\n",
			(int)inte8m, (unsigned)inte32K, (unsigned)*(volatile uint32_t *)0x1feb0000);

	if(CLOCK_GetFlagStatus(CLOCK_HSE_FAIL) != RESET)
	{
		printf("SONAR_CLOCK_STATUS,HSE_FAIL\r\n");
	}
	if(CLOCK_GetFlagStatus(CLOCK_HSE_SELECT_STATUS) == RESET)
	{
		printf("SONAR_CLOCK_STATUS,HSE_NOT_SELECTED\r\n");
	}
	if(CLOCK_GetFlagStatus(CLOCK_LSE_FAIL) != RESET)
	{
		printf("SONAR_CLOCK_STATUS,LSE_FAIL\r\n");
	}
	if(CLOCK_GetFlagStatus(CLOCK_LSE_SELECT_STATUS) == RESET)
	{
		printf("SONAR_CLOCK_WARNING,32K source not selected; measurement may be unavailable\r\n");
		/* 等 20 s 让 32K 起振；必须分段喂狗，否则一定被看门狗复位 */
		{
			uint32_t i;
			for(i = 0; i < 200u; i++)
			{
				WDG_DogFeed();
				CLOCK_DelayMs(100);
			}
		}
	}

	printf("SONAR_HEADER,seq,dtof_ps,forward_ps,backward_ps\r\n");
	printf("SONAR_LCD,layout=Tf3-Tr3,unit=0.1us,start_fix=%u\r\n",
			(unsigned)MEAS_FIX_START_TIME);

	Flow_GetConfig(&cfg);
	printf("SONAR_FLOWCFG,L_mm10=%u,D_mm10=%u,d_us100=%u,K_milli=%u\r\n",
			(unsigned)(cfg.path_mm * 10.0f),
			(unsigned)(cfg.pipe_id_mm * 10.0f),
			(unsigned)(cfg.tof_offset_ps / 10000),
			(unsigned)(cfg.profile_k * 1000.0f));
}

/* ==================================================================
 * 静水零点标定
 * ================================================================== */

static int32_t app_zero_median(void)
{
	int32_t  tmp[APP_ZERO_FRAMES];
	int32_t  key;
	uint32_t i, j;

	for(i = 0; i < APP_ZERO_FRAMES; i++)
	{
		tmp[i] = s_zero_buf[i];
	}
	for(i = 1; i < APP_ZERO_FRAMES; i++)
	{
		key = tmp[i];
		j = i;
		while((j > 0) && (tmp[j - 1] > key))
		{
			tmp[j] = tmp[j - 1];
			j--;
		}
		tmp[j] = key;
	}
	return tmp[APP_ZERO_FRAMES / 2];
}

/* 收集一帧 ΔT */
static void app_zero_push(int32_t dtof_ps)
{
	int32_t zero_ps;

	s_zero_buf[s_zero_n] = dtof_ps;
	s_zero_n++;

	if(s_zero_n < APP_ZERO_FRAMES)
	{
		return;
	}

	zero_ps = app_zero_median();

	/* 上电时如果管里有水在流，或者通道异常，直接放弃 */
	if(zero_ps > APP_ZERO_LIMIT_PS || zero_ps < -APP_ZERO_LIMIT_PS)
	{
		printf("SONAR_ZERO,applied=0,reason=out_of_range\r\n");
		zero_ps = 0;
	}
	else
	{
		printf("SONAR_ZERO,applied=1,zero_ps=%d\r\n", (int)zero_ps);
	}

	Flow_SetZero(zero_ps);
	s_zero_done = 1;
	s_last_seq  = s_seq;
}

/* ==================================================================
 * 一帧有效数据的处理
 * ================================================================== */
static void app_on_sample(void)
{
	FlowInput in;
	FlowResult flow;
	uint32_t   dt_ms;
	uint32_t   gap;

	s_seq++;

#if APP_REPORT_FRAME
	printf("SONAR_DATA,%u,%d,%u,%u\r\n",
			(unsigned)s_seq,
			(int)s_sample.dtof_ps,
			(unsigned)s_sample.tf_ps,
			(unsigned)s_sample.tr_ps);
#endif

#if APP_REPORT_LEGACY_TOF
#if APP_REPORT_FRAME
	printf("tof_f =%u , tof_b =%u\r\n",
			(unsigned)s_sample.tf_ps, (unsigned)s_sample.tr_ps);
#endif
#endif

	if(s_zero_done == 0)
	{
		app_zero_push(s_sample.dtof_ps);
#if APP_REPORT_FRAME
		printf("SONAR_FLOW,%u,2,0,0,0,0\r\n", (unsigned)s_seq);
#endif
	}
	else
	{
		/* ③ 时间间隔：正常一帧一个 APP_FRAME_MS */
		gap = 1;
		if((s_last_seq != 0) && (s_seq > s_last_seq) && ((s_seq - s_last_seq) < 240))
		{
			gap = s_seq - s_last_seq;
		}
		dt_ms = gap * APP_FRAME_MS;
		s_last_seq = s_seq;

		/* ④ 算流量 */
		in.tf_ps   = s_sample.tf_ps;
		in.tr_ps   = s_sample.tr_ps;
		in.dtof_ps = s_sample.dtof_ps;

#if APP_REPORT_FLOW
#if APP_REPORT_FRAME
		/* SONAR_FLOW,<序号>,<1 有效/0 剔除>,<ΔT ps>,<v mm/s>,<q mL/s>,<累积 mL> */
		if(Flow_Update(&in, dt_ms) != 0)
		{
			Flow_GetResult(&flow);
			printf("SONAR_FLOW,%u,1,%d,%d,%d,%u\r\n",
					(unsigned)s_seq,
					(int)flow.dtof_ps,
					(int)flow.velocity_mms,
					(int)flow.flow_mls,
					(unsigned)flow.total_ml);
		}
		else
		{
			printf("SONAR_FLOW,%u,0,0,0,0,0\r\n", (unsigned)s_seq);
		}
#else
		(void)Flow_Update(&in, dt_ms);
#endif
#else
		(void)Flow_Update(&in, dt_ms);
#endif
	}

	/* ⑤ 段码屏：左 3 位 Tf、右 3 位 Tr（单位 0.1 µs） */
#if APP_LCD_SHOW_TOF
	Screen_BothTofPage(s_sample.tf_ps, s_sample.tr_ps);
#endif
}

void App_Init(void)
{
	/* 流量模块初始化 */
	Flow_Init();

	s_seq        = 0;
	s_last_seq   = 0;
	s_zero_n     = 0;
	s_zero_done  = 0;
	s_sample.tf_ps   = 0;
	s_sample.tr_ps   = 0;
	s_sample.dtof_ps = 0;
	s_sample.valid   = 0;

	app_print_boot_log();
}

void App_Task(void)
{
	uint32_t ret = Measure_Poll(&s_sample);

	switch(ret)
	{
	case MEASURE_OK:
		app_on_sample();
		break;

	case MEASURE_REJECT:
		/* 时间超出 10~500 µs：空管、丢波、换能器异常。*/
#if APP_REPORT_FRAME
		printf("SONAR_REJECT,%u,%u\r\n",
				(unsigned)s_sample.tf_ps, (unsigned)s_sample.tr_ps);
#endif
		break;

	case MEASURE_PTR_ERR:
#if APP_REPORT_FRAME
		printf("SONAR_PTR_ERR\r\n");
#endif
		break;

	case MEASURE_CAL_ERR:
#if APP_REPORT_FRAME
		printf("SONAR_TDCCAL_ERR\r\n");
#endif
		break;

	default:
		break;
	}
}
