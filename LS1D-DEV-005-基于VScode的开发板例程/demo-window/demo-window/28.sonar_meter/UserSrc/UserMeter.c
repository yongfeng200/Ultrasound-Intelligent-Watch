/********************************************************************
 * 文件名：  UserMeter.c
 * 版本：    V2.0（2026-12-15）
 *
 * 说明：    水表整机功能（在 26.sonar_lcd_measure 的测量/流量之上加）：
 *
 *   ① 电压   Meter_VbatMilliVolt()   ADC 采样 + 分压换算
 *   ② 休眠   Meter_Idle()            CPU 等中断（默认 idle）或 PMU 休眠
 *   ③ 流量   UserFlow.c（沿用 26，本文件只负责按周期取累计量）
 *   ④ 存档   Meter_Task()            RTC 到点写 16 字节记录到片上 Flash
 *   ⑤ 温度   Meter_TempX10()         PT1000 + THSENS 单次测温，两点标定
 *
 *   Flash 记录（16 字节、环形）：
 *   +0 magic=0xA5  +1 year(2000起)  +2 mon  +3 day  +4 hour  +5 min
 *   +6 flags(bit0=温度有效)  +7 sum(其余15字节之和)
 *   +8 temp_x10(i16)  +10 vbat_mv(u16)  +12 total_ml(u32)
 *
 *   注意：驱动 FLASH_WritePage() 每次都会擦除整个 128 字节页并回写该页，
 *   每条记录都会消耗一次页擦除。记录周期按小时（60）设计；用 1 分钟
 *   调试会显著加快擦写次数，只建议短时间测试。
 ********************************************************************/

#include "Main.h"
#include "AppConfig.h"
#include "UserMeter.h"
#include "UserFlow.h"
#include "UserMeasure.h"
#include "../include/ls1d_std_cslreg.h"

/* start.S：idle 指令（等待中断） */
extern void cpu_wait(void);

/* 链接脚本：_sidata 是 .data 在 Flash 中的加载地址 */
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;

/* ==================================================================
 * 0. 编译期检查和常量
 * ================================================================== */

#if (METER_LOG_PERIOD_MIN < 1) || (METER_LOG_PERIOD_MIN > 60)
#error "METER_LOG_PERIOD_MIN 必须在 1~60 之间（60 = 按小时）"
#endif
#if (METER_LOG_BASE_OFFSET % 16u) != 0u
#error "METER_LOG_BASE_OFFSET 必须 16 字节对齐"
#endif
#if ((METER_LOG_BASE_OFFSET + METER_LOG_TOTAL_BYTES) > 0x00020000u)
#error "记录区超出片内 128KB Flash 的范围"
#endif
#if (METER_VBAT_DIV_DEN == 0)
#error "METER_VBAT_DIV_DEN 不能为 0"
#endif
#if (METER_TEMP_SAMPLE_NUM < 1)
#error "METER_TEMP_SAMPLE_NUM 至少为 1"
#endif

#define LOG_MAGIC             0xA5u
#define LOG_REC_SIZE          16u
/* 驱动 FLASH_ReadPage() 的上界是 0x1FFFF，最后 16 字节不参与环形区 */
#define LOG_TAIL_RESERVE      16u
#define LOG_CAPACITY          ((METER_LOG_TOTAL_BYTES - LOG_TAIL_RESERVE) / LOG_REC_SIZE)

#define LOG_FLAG_TEMP_VALID   0x01u

typedef struct
{
    uint8_t  magic;      /* 0xA5，空片/损坏记录直接判无效 */
    uint8_t  year;       /* 2000 起 */
    uint8_t  mon;
    uint8_t  day;
    uint8_t  hour;
    uint8_t  min;
    uint8_t  flags;      /* bit0 = temp_x10 有效 */
    uint8_t  sum;        /* 其余 15 字节的 8 位和 */
    int16_t  temp_x10;   /* 0.1℃ */
    uint16_t vbat_mv;
    uint32_t total_ml;   /* 累计流量，mL */
} MeterLogRecord;

/* 记录必须正好 16 字节，否则 Flash 记录会错位 */
typedef char meter_log_record_size_check[(sizeof(MeterLogRecord) == LOG_REC_SIZE) ? 1 : -1];
typedef char meter_log_capacity_check[((LOG_CAPACITY > 0u) &&
                                       (LOG_CAPACITY <= 0xFFFFu)) ? 1 : -1];

/* ---------------- SOC 状态 ---------------- */
static uint8_t  s_log_ready = 0;    /* 记录区可用 */
static uint16_t s_log_next  = 0;    /* 下一条写入槽位 */
static uint16_t s_log_count = 0;    /* 有效记录条数 */
static uint32_t s_last_key  = 0;    /* 上一个记录周期的 key */
static uint8_t  s_rtc_invalid = 0;  /* 上电时 RTC 无效 */
static uint8_t  s_have_newest = 0;  /* 记录区里有历史记录 */
static MeterLogRecord s_newest;     /* 扫描出的最新一条 */
static uint32_t s_last_vbat_report_sec = 0xFFFFFFFFu; /* 上次周期报电压的当日秒数 */

/* ==================================================================
 * 1. 记录校验与读写
 * ================================================================== */

static uint8_t meter_rec_sum(const uint8_t *p)
{
    uint8_t s = 0;
    uint8_t i;

    for(i = 0; i < LOG_REC_SIZE; i++)
    {
        if(i != 7u)
        {
            s = (uint8_t)(s + p[i]);
        }
    }
    return s;
}

static uint8_t meter_rec_valid(const MeterLogRecord *r)
{
    if(r->magic != LOG_MAGIC) return 0;
    if(r->year > 127u) return 0;
    if((r->mon < 1u) || (r->mon > 12u)) return 0;
    if((r->day < 1u) || (r->day > 31u)) return 0;
    if(r->hour > 23u) return 0;
    if(r->min > 59u) return 0;
    return (meter_rec_sum((const uint8_t *)r) == r->sum) ? 1 : 0;
}

static uint32_t meter_rec_time_key(const MeterLogRecord *r)
{
    return ((uint32_t)r->year << 24) | ((uint32_t)r->mon << 20) |
           ((uint32_t)r->day << 15) | ((uint32_t)r->hour << 10) |
           ((uint32_t)r->min << 4);
}

static uint32_t meter_flash_offset(uint16_t idx)
{
    return METER_LOG_BASE_OFFSET + (uint32_t)idx * LOG_REC_SIZE;
}

/*
 * 程序镜像在 Flash 里的结束偏移。
 * 注意不是 _etext：.rodata 之后的 .data 初值也放在 Flash 里，
 * 用 _sidata + (.data 长度) 才是整个 .bin 的结尾。
 */
static uint32_t meter_flash_image_end(void)
{
    uint32_t data_len = (uint32_t)&_edata - (uint32_t)&_sdata;
    return ((uint32_t)&_sidata - 0x1C000000u) + data_len;
}

/*
 * 扫描整个记录区，找时间最新的一条有效记录。
 * 环形区写满后会覆盖旧记录，长度固定，所以每次上电都扫一遍。
 * 扫描过程较慢（4095 条），每隔 128 条喂一次狗。
 */
static void meter_log_scan(void)
{
#if (METER_LOG_ENABLE != 0)
    MeterLogRecord r;
    MeterLogRecord best;
    uint32_t best_key = 0;
    uint32_t image_end;
    uint16_t best_idx = 0;
    uint8_t  found = 0;
    uint16_t idx;

    s_log_ready  = 0;
    s_log_next   = 0;
    s_log_count  = 0;
    s_have_newest = 0;

    image_end = meter_flash_image_end();
    if(image_end > METER_LOG_BASE_OFFSET)
    {
        /* 程序本体已经压到记录区：不扫描、不写，避免擦掉代码 */
        printf("METER_LOG,disabled=code_overlap,code_end=%x,log_base=%x\r\n",
               (unsigned)image_end, (unsigned)METER_LOG_BASE_OFFSET);
        return;
    }

    s_log_ready = 1;

    for(idx = 0; idx < (uint16_t)LOG_CAPACITY; idx++)
    {
        uint32_t key;

        if((idx & 0x7Fu) == 0u)
        {
            WDG_DogFeed();
        }

        if(FLASH_ReadPage(meter_flash_offset(idx), (uint8_t *)&r, LOG_REC_SIZE)
                != (int32)LOG_REC_SIZE)
        {
            break;
        }
        if(!meter_rec_valid(&r))
        {
            continue;
        }

        key = meter_rec_time_key(&r);
        s_log_count++;
        if(!found || (key >= best_key))
        {
            found    = 1;
            best     = r;
            best_key = key;
            best_idx = idx;
        }
    }

    if(found)
    {
        s_newest      = best;
        s_have_newest = 1;
        s_log_next    = (uint16_t)((best_idx + 1u) % LOG_CAPACITY);
    }
    else
    {
        s_log_next = 0;
    }
#endif
}

/*
 * 追加一条记录。
 * FLASH_WritePage() 成功时返回 pe_end(4)，不是 0；超时返回 FLASH_TIMEOUT(16)。
 * 写完后回读校验，只有逐字节一致才推进环形指针。
 */
static uint8_t meter_log_append(const RTC_time *t, int16_t temp_x10,
                                uint16_t vbat_mv, uint32_t total_ml)
{
#if (METER_LOG_ENABLE == 0)
    (void)t;
    (void)temp_x10;
    (void)vbat_mv;
    (void)total_ml;
    return 0;
#else
    MeterLogRecord r;
    MeterLogRecord chk;
    uint32_t off;
    uint8_t  st;
    uint16_t i;

    if(!s_log_ready)
    {
        return 0;
    }

    r.magic    = LOG_MAGIC;
    r.year     = t->year;
    r.mon      = t->mon;
    r.day      = t->day;
    r.hour     = t->hour;
    r.min      = t->min;
    r.flags    = (temp_x10 != METER_TEMP_INVALID) ? LOG_FLAG_TEMP_VALID : 0u;
    r.temp_x10 = temp_x10;
    r.vbat_mv  = vbat_mv;
    r.total_ml = total_ml;
    r.sum      = meter_rec_sum((const uint8_t *)&r);

    off = meter_flash_offset(s_log_next);
    st  = FLASH_WritePage(off, (uint8_t *)&r, LOG_REC_SIZE);
    if(st != (uint8_t)pe_end)
    {
        printf("METER_LOG,write_fail=1,status=%u,off=%x\r\n",
               (unsigned)st, (unsigned)off);
        return 0;
    }

    /* 回读校验：排除写命令成功但内容没落盘的情况 */
    if(FLASH_ReadPage(off, (uint8_t *)&chk, LOG_REC_SIZE) != (int32)LOG_REC_SIZE)
    {
        printf("METER_LOG,write_fail=1,verify=read_error,off=%x\r\n", (unsigned)off);
        return 0;
    }
    for(i = 0; i < LOG_REC_SIZE; i++)
    {
        if(((const uint8_t *)&chk)[i] != ((const uint8_t *)&r)[i])
        {
            printf("METER_LOG,write_fail=1,verify=0,off=%x\r\n", (unsigned)off);
            return 0;
        }
    }

    s_log_next = (uint16_t)((s_log_next + 1u) % LOG_CAPACITY);
    if(s_log_count < LOG_CAPACITY)
    {
        s_log_count++;
    }
    return 1;
#endif
}

void Meter_LogDump(uint16_t n)
{
#if (METER_LOG_ENABLE != 0)
    MeterLogRecord r;
    uint16_t i, idx;
    uint16_t cap = (uint16_t)LOG_CAPACITY;

    if(!s_log_ready)
    {
        return;
    }
    if((n == 0u) || (n > s_log_count))
    {
        n = s_log_count;
    }
    if(n == 0u)
    {
        return;
    }

    for(i = 0; i < n; i++)
    {
        idx = (uint16_t)((s_log_next + cap - n + i) % cap);
        if(FLASH_ReadPage(meter_flash_offset(idx), (uint8_t *)&r, LOG_REC_SIZE)
                != (int32)LOG_REC_SIZE)
        {
            break;
        }
        if(!meter_rec_valid(&r))
        {
            continue;
        }

        printf("METER_LOG,%u,%04u-%02u-%02u %02u:%02u,total_ml=%u,vbat_mv=%u,temp_x10=%d\r\n",
               (unsigned)idx,
               (unsigned)(2000u + r.year), (unsigned)r.mon, (unsigned)r.day,
               (unsigned)r.hour, (unsigned)r.min,
               (unsigned)r.total_ml, (unsigned)r.vbat_mv,
               (int)((r.flags & LOG_FLAG_TEMP_VALID) ? r.temp_x10 : METER_TEMP_INVALID));
    }
#endif
}

uint16_t Meter_LogCount(void)
{
    return s_log_count;
}

uint32_t Meter_LogCapacity(void)
{
    return (uint32_t)LOG_CAPACITY;
}

/* ==================================================================
 * 2. RTC：有效性、默认时间、记录周期
 * ================================================================== */

static uint8_t meter_rtc_valid(const RTC_time *t)
{
    if(t->year == 0u) return 0;     /* 2000 年通常是 RTC 掉电后的值 */
    if((t->mon < 1u) || (t->mon > 12u)) return 0;
    if((t->day < 1u) || (t->day > 31u)) return 0;
    if(t->hour > 23u) return 0;
    if(t->min > 59u) return 0;
    if(t->sec > 59u) return 0;
    return 1;
}

static void meter_rtc_init(void)
{
    RTC_InitTypeDef init;
    RTC_time t;

    RTC_GetDateTime(&t);
    if(meter_rtc_valid(&t))
    {
        s_rtc_invalid = 0;
        return;
    }

    /* 没有时钟电池、RTC 上电是乱值：先给一个确定的时间 */
    init.Freq = (32768u >> 4);
    init.usec = 0;
    init.sec  = 0;
    init.min  = 0;
    init.hour = 0;
    init.day  = METER_RTC_DEFAULT_DAY;
    init.mon  = METER_RTC_DEFAULT_MON;
    init.year = METER_RTC_DEFAULT_YEAR;
    RTC_Init(&init);
    RTC_ITConfig(DISABLE);

    s_rtc_invalid = 1;
    printf("METER_RTC,set_default=1\r\n");
}

static void meter_rtc_restore_from_log(const MeterLogRecord *r)
{
    RTC_time rt;

    rt.usec = 0;
    rt.sec  = 0;
    rt.min  = r->min;
    rt.hour = r->hour;
    rt.day  = r->day;
    rt.mon  = r->mon;
    rt.year = r->year;
    RTC_SetDateTime(&rt);
    RTC_ITConfig(DISABLE);

    printf("METER_RTC,restore_from_log=1\r\n");
}

/*
 * 记录周期 key：只要这个 key 变化，就说明进入了一个新的记录周期。
 *   60 分钟：按小时，忽略分钟；
 *   1~59 分钟：按分钟分档。
 */
static uint32_t meter_period_key(const RTC_time *t)
{
#if (METER_LOG_PERIOD_MIN >= 60)
    return ((uint32_t)t->year << 24) | ((uint32_t)t->mon << 16) |
           ((uint32_t)t->day << 8) | (uint32_t)t->hour;
#else
    return ((uint32_t)t->year << 24) | ((uint32_t)t->mon << 20) |
           ((uint32_t)t->day << 15) | ((uint32_t)t->hour << 10) |
           ((uint32_t)(t->min / METER_LOG_PERIOD_MIN) << 4);
#endif
}

/* ==================================================================
 * 3. 电池电压（ADC）
 * ================================================================== */

/* 上电扫描 ADC0/ADC1：用万用表对比后确认电池到底接在哪一路 */
static void meter_vbat_boot_scan(void)
{
#if (METER_VBAT_ENABLE != 0) && (METER_VBAT_BOOT_SCAN != 0)
    uint16_t raw0;
    uint16_t raw1;

    raw0 = ADC_DetectPower(ADC_CHANNEL_ADC0);
    raw1 = ADC_DetectPower(ADC_CHANNEL_ADC1);
    printf("METER_VBAT,ADC0,raw=%u,adc_mv=%u\r\n",
           (unsigned)raw0, (unsigned)ADC_Mv(raw0));
    printf("METER_VBAT,ADC1,raw=%u,adc_mv=%u\r\n",
           (unsigned)raw1, (unsigned)ADC_Mv(raw1));
#endif
}

uint16_t Meter_VbatMilliVolt(void)
{
#if (METER_VBAT_ENABLE != 0)
    uint32_t mv;
    uint16_t vadc;

    vadc = ADC_Mv(ADC_DetectPower(METER_VBAT_ADC_CHANNEL));
    mv = (uint32_t)vadc * METER_VBAT_DIV_NUM / METER_VBAT_DIV_DEN;
    if(mv > 65535u)
    {
        mv = 65535u;
    }
    return (uint16_t)mv;
#else
    return 0;
#endif
}

/* ==================================================================
 * 4. 温度（PT1000 + THSENS 单次测温任务）
 * ================================================================== */

#define TEMP_RD(addr)        (*(volatile uint32_t *)(addr))

static uint32_t temp_build_ctrl(uint32_t port, uint32_t dir,
                                uint32_t load, uint32_t unload)
{
    uint32_t ctrl;

    ctrl  = ((port   & 1u) << 1);   /* bit1：端口 */
    ctrl |= ((dir    & 1u) << 2);   /* bit2：方向 */
    ctrl |= ((load   & 3u) << 4);   /* bit4~5：充电档 */
    ctrl |= ((unload & 3u) << 6);   /* bit6~7：放电档 */
    return ctrl;
}

/* 跑一次温度任务；成功返回 1，raw_out = 结束时刻 − 起始时刻 */
static uint8_t temp_measure_raw(uint32_t *raw_out)
{
    uint32_t i;
    uint32_t sts_f, sts_b, res_f, res_b;
    uint32_t raw;

    *raw_out = 0;

    THSENS->THSENS_CTRL = temp_build_ctrl(METER_TEMP_PORT_NUM,
                                          METER_TEMP_PORT_DIR,
                                          METER_TEMP_TIME_LOAD,
                                          METER_TEMP_TIME_UNLOAD);

    MEASURE_SetTdcAutoCalPst(ENABLE);
    MEASURE_ClearTdcResReg();
    MEASURE_ClearTdcCalReg();
    MEASURE_ClearResPtrReg();
    MEASURE_ITConfig(MEASURE_INT_RES_READ, ENABLE);
    MEASURE_ClearResITAndReadFlag();
    resvalid_flag = 0;
    MEASURE_SetTaskToStart(MEASURE_MOP_ONCE_TEMP);

    for(i = 0; i < 500u; i++)
    {
        if(resvalid_flag)
        {
            break;
        }
        if((i % 50u) == 0u)
        {
            WDG_DogFeed();      /* 等待期间也要喂狗 */
        }
        CLOCK_DelayMs(1);
    }
    if(!resvalid_flag)
    {
        return 0;
    }
    resvalid_flag = 0;

    sts_f = TEMP_RD(StsFwd);
    sts_b = TEMP_RD(StsBwd);
    res_f = TEMP_RD(ResFwd);
    res_b = TEMP_RD(ResBwd);
    MEASURE_ClearResITAndReadFlag();

    /* 方向 0 的数据在 Bwd，方向 1 的数据在 Fwd（与驱动取值分支一致） */
    if(METER_TEMP_PORT_DIR)
    {
        if(res_f <= sts_f)
        {
            return 0;
        }
        raw = res_f - sts_f;
    }
    else
    {
        if(res_b <= sts_b)
        {
            return 0;
        }
        raw = res_b - sts_b;
    }

    *raw_out = raw;
    return 1;
}

static uint32_t temp_median(uint32_t *buf, uint32_t n)
{
    uint32_t i, j, key;

    for(i = 1; i < n; i++)
    {
        key = buf[i];
        j = i;
        while((j > 0u) && (buf[j - 1u] > key))
        {
            buf[j] = buf[j - 1u];
            j--;
        }
        buf[j] = key;
    }

    if((n & 1u) != 0u)
    {
        return buf[n / 2u];
    }
    /* 偶数个样本：取中间两个的平均，避免总是偏向上中位数 */
    return (buf[(n / 2u) - 1u] + buf[n / 2u]) / 2u;
}

/* 两点线性标定，单位 0.1℃，纯 32 位整数，避免 (raw-RAW0)*1000 溢出 */
static int32_t temp_raw_to_x10(uint32_t raw)
{
    int32_t span_raw;
    int32_t span_t;
    int32_t per_unit;
    int32_t half;
    int32_t a;

    if(METER_TEMP_RAW1 == METER_TEMP_RAW0)
    {
        return (int32_t)METER_TEMP_INVALID;     /* 还没标定 */
    }

    span_raw = (int32_t)METER_TEMP_RAW1 - (int32_t)METER_TEMP_RAW0;
    span_t   = (int32_t)METER_TEMP_T1_X10 - (int32_t)METER_TEMP_T0_X10;
    if((span_raw == 0) || (span_t == 0))
    {
        return (int32_t)METER_TEMP_INVALID;
    }

    per_unit = span_raw / span_t;               /* 每 0.1℃ 对应的计数 */
    if(per_unit == 0)
    {
        return (int32_t)METER_TEMP_INVALID;     /* 标定跨度太小 */
    }

    a = (int32_t)raw - (int32_t)METER_TEMP_RAW0;
    half = per_unit / 2;
    if(half < 0)
    {
        half = -half;
    }
    if(a >= 0)
    {
        a += half;                              /* 四舍五入 */
    }
    else
    {
        a -= half;
    }

    return (int32_t)METER_TEMP_T0_X10 + a / per_unit;
}

int16_t Meter_TempX10(void)
{
#if (METER_TEMP_ENABLE == 0)
    return METER_TEMP_INVALID;
#else
    uint32_t buf[METER_TEMP_SAMPLE_NUM];
    uint32_t i;
    uint32_t raw;
    uint32_t spread;
    uint32_t lo, hi;
    int32_t  x10;
    int16_t  out = METER_TEMP_INVALID;
    uint8_t  ok = 1;

    WDG_DogFeed();

    /* 测温使用 PT1/PT2，和超声回波通路冲突：先停巡航，进入模拟前端 */
    MEASURE_SetCruiseMode(MEASURE_CRUISE_MODE_CLOSE);
    CLOCK_DelayMs(100);

    GPIO_PinRemapConfig(GPIO_Remap_PT12, ENABLE);
    CLOCK_DelayMs(METER_TEMP_SETTLE_MS);

    for(i = 0; i < METER_TEMP_SAMPLE_NUM; i++)
    {
        if(!temp_measure_raw(&raw))
        {
            ok = 0;
            break;
        }
        buf[i] = raw;
        WDG_DogFeed();
        CLOCK_DelayMs(METER_TEMP_GAP_MS);
    }

    if(ok)
    {
        lo = buf[0];
        hi = buf[0];
        for(i = 1; i < METER_TEMP_SAMPLE_NUM; i++)
        {
            if(buf[i] < lo) lo = buf[i];
            if(buf[i] > hi) hi = buf[i];
        }
        spread = hi - lo;

        raw = temp_median(buf, METER_TEMP_SAMPLE_NUM);
        x10 = temp_raw_to_x10(raw);

        if(x10 == (int32_t)METER_TEMP_INVALID)
        {
            /* 没有标定：只输出原始值，不要拿假温度去存记录 */
            printf("METER_TEMP,raw=%u,spread=%u,uncalibrated=1\r\n",
                   (unsigned)raw, (unsigned)spread);
        }
        else
        {
            if(x10 > 32767)
            {
                x10 = 32767;
            }
            else if(x10 < -32767)
            {
                x10 = -32767;
            }
            out = (int16_t)x10;
            printf("METER_TEMP,raw=%u,x10=%d,spread=%u\r\n",
                   (unsigned)raw, (int)x10, (unsigned)spread);
        }
    }
    else
    {
        printf("METER_TEMP,timeout=1\r\n");
    }

    /* 还原超声通路：先摘 PT1/PT2，再关温度通道，最后重启 TOF 巡航 */
    GPIO_PinRemapConfig(GPIO_Remap_PT12, DISABLE);
    THSENS->THSENS_CTRL = 0;
    MEASURE_SetTask(MEASURE_MOP_ONCE_TOF);
    Measure_Init();
    WDG_DogFeed();

    return out;
#endif
}

/* ==================================================================
 * 5. 定时存档
 * ================================================================== */

static void meter_save_period(const RTC_time *t)
{
    FlowResult flow;
    uint16_t vbat;
    int16_t  temp;
    uint32_t total;

    /* 先测温（会短暂停超声），再测电压，最后写记录 */
    temp = Meter_TempX10();
    vbat = Meter_VbatMilliVolt();

    Flow_GetResult(&flow);
    total = (uint32_t)flow.total_ml;

    if(meter_log_append(t, temp, vbat, total))
    {
        printf("METER_LOG,%04u-%02u-%02u %02u:%02u,total_ml=%u,vbat_mv=%u,temp_x10=%d\r\n",
               (unsigned)(2000u + t->year), (unsigned)t->mon, (unsigned)t->day,
               (unsigned)t->hour, (unsigned)t->min,
               (unsigned)total, (unsigned)vbat, (int)temp);
    }
}

void Meter_Task(void)
{
    RTC_time t;
#if (METER_LOG_ENABLE != 0)
    uint32_t key;
#endif

#if ((METER_LOG_ENABLE != 0) || ((METER_VBAT_ENABLE != 0) && (METER_VBAT_REPORT_SEC > 0)))
    RTC_GetDateTime(&t);
#endif

#if (METER_VBAT_ENABLE != 0) && (METER_VBAT_REPORT_SEC > 0)
    if(meter_rtc_valid(&t))
    {
        uint32_t now_sec;

        now_sec = (uint32_t)t.hour * 3600u + (uint32_t)t.min * 60u + t.sec;
        if(s_last_vbat_report_sec == 0xFFFFFFFFu)
        {
            s_last_vbat_report_sec = now_sec;
        }
        else if((uint32_t)(now_sec - s_last_vbat_report_sec) >= (uint32_t)METER_VBAT_REPORT_SEC)
        {
            uint16_t vbat;

            s_last_vbat_report_sec = now_sec;
            vbat = Meter_VbatMilliVolt();
            printf("METER_VBAT,vbat_mv=%u\r\n", (unsigned)vbat);
        }
    }
#endif

#if (METER_LOG_ENABLE != 0)
    if(!s_log_ready)
    {
        return;
    }

    if(!meter_rtc_valid(&t))
    {
        return;
    }

    key = meter_period_key(&t);
    if(key == s_last_key)
    {
        return;
    }
    s_last_key = key;

    meter_save_period(&t);
#endif
}

/* ==================================================================
 * 6. 休眠
 * ================================================================== */

void Meter_Idle(void)
{
#if (METER_SLEEP_ENABLE != 0)
    /* 32K 没起振就没有巡航测量中断，此时不能真的睡，否则只能等看门狗复位 */
    if(CLOCK_GetFlagStatus(CLOCK_LSE_SELECT_STATUS) == RESET)
    {
        CLOCK_DelayMs(10);
        return;
    }

    /* 有测量结果还没取走就先不睡，下一圈 App_Task 会处理 */
    if(resvalid_flag != 0u)
    {
        return;
    }

    WDG_DogFeed();

#if (METER_SLEEP_MODE == 1)
    /* 默认：idle 指令等中断（测量完成约 0.25 s 一次） */
    cpu_wait();
#elif (METER_SLEEP_MODE == 2)
    /* 可选：PMU 休眠；需要硬件实测唤醒是否可靠 */
    if(MEASURE_CanCpuSleep() == SET)
    {
        POWER_SleepCPU();
    }
    else
    {
        cpu_wait();
    }
#else
    CLOCK_DelayMs(10);
#endif
#else
    CLOCK_DelayMs(10);
#endif
}

/* ==================================================================
 * 7. 初始化
 * ================================================================== */

void Meter_Init(void)
{
    RTC_time t;
    uint16_t vbat;

    s_log_ready   = 0;
    s_log_next    = 0;
    s_log_count   = 0;
    s_last_key    = 0;
    s_rtc_invalid = 0;
    s_have_newest = 0;

    WDG_DogFeed();

    if(METER_VBAT_ENABLE != 0)
    {
        ADC_Init();
        meter_vbat_boot_scan();
    }

    meter_rtc_init();
    WDG_DogFeed();

    meter_log_scan();

    /* 记录区里有历史记录：恢复流量累计量；RTC 掉电时用最新记录的时标接上 */
    if(s_have_newest)
    {
        Flow_RestoreTotal((uint32_t)s_newest.total_ml);
        printf("METER_FLOW,restore_total_ml=%u\r\n",
               (unsigned)(uint32_t)s_newest.total_ml);

        if(s_rtc_invalid)
        {
            meter_rtc_restore_from_log(&s_newest);
        }
    }

    RTC_GetDateTime(&t);
    s_last_key = meter_period_key(&t);

    vbat = Meter_VbatMilliVolt();

    printf("METER_READY,vbat_mv=%u,period_min=%u,log_cap=%u,log_count=%u,"
           "log_next=%u,log_ready=%u,sleep=%u,sleep_mode=%u,"
           "rtc=%04u-%02u-%02u %02u:%02u:%02u\r\n",
           (unsigned)vbat, (unsigned)METER_LOG_PERIOD_MIN,
           (unsigned)Meter_LogCapacity(), (unsigned)s_log_count,
           (unsigned)s_log_next, (unsigned)s_log_ready,
           (unsigned)METER_SLEEP_ENABLE, (unsigned)METER_SLEEP_MODE,
           (unsigned)(2000u + t.year), (unsigned)t.mon, (unsigned)t.day,
           (unsigned)t.hour, (unsigned)t.min, (unsigned)t.sec);

    /* 上电回放最近 3 条，方便核对“掉电不丢数” */
    Meter_LogDump(3);

#if (METER_TEMP_ON_BOOT != 0)
    (void)Meter_TempX10();
#endif

    WDG_DogFeed();
}
