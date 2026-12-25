/*
 * UserLcd.c
 *
 *  Created on: 2021年11月29日
 *      Author: Administrator
 */

#include "UserLcd.h"


//#define LCD_ON()		   {GPIO_WriteBit(GPIOA_BIT,GPIO_Pin_0,Bit_SET);\
//							GPIO_WriteBit(GPIOA_BIT,GPIO_Pin_1,Bit_SET);\
//							GPIO_WriteBit(GPIOA_BIT,GPIO_Pin_2,Bit_SET);\
//							CLOCK_DelayMs(1);\
//							CLEAR_BIT(CHIPCTRL, PMU_CHIPCTRL_LCDGPIO);\
//							WRITE_REG(LCD->RFR, 5);}
//
//#define LCD_OFF()	       {LCD_Dis_Cls();\
//							CLOCK_DelayMs(1);\
//							GPIO_WriteBit(GPIOA_BIT,GPIO_Pin_0,Bit_RESET);\
//							GPIO_WriteBit(GPIOA_BIT,GPIO_Pin_1,Bit_RESET);\
//							GPIO_WriteBit(GPIOA_BIT,GPIO_Pin_2,Bit_RESET);}

void LCD_Init(uint32_t refresh_rate)
{
    uint32_t i;

    CLEAR_BIT(CHIPCTRL, PMU_CHIPCTRL_LCDGPIO);
    WRITE_REG(LCD->RFR, refresh_rate);

    LCD_Dis_Init();
    /* 原来直接 DelayMs(1000)：看门狗超时前没有喂狗，扫描/测温还没开始就复位了。
     * 这里分段延时并喂狗，总时长仍为 1 s。 */
    for(i = 0; i < 10u; i++)
    {
        WDG_DogFeed();
        CLOCK_DelayMs(100);
    }

    LCD_Dis_Cls();
    WDG_DogFeed();
    CLOCK_DelayMs(100);
}




#ifdef OLD_LCD
/**
 * @Description: 流量界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num 流量值（实际值的1000倍，最后显示转化为带3位小数的数字）
 */
void Screen_LiuLiang(uint32_t num)
{
    LCD_Dis_Cls();

    Num2LcdNum(num,DOT_NUM_LIULIANG);

#ifdef OLD_LCD
    LCD_SET(LCD_LIFANGMI);
    LCD_SET(LCD_FENDUAN);
#else
    LCD_SET(LCD_Current);
    LCD_SET(LCD_CubicHour);
#endif
    LCD_Disp();
}
#endif


/**
 * @Description: 累积流量界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num 累积流量值（实际值的1000倍，最后显示转化为带3位小数的数字）
 */
void Screen_TotalCubic(uint32_t num)
{
    LCD_Dis_Cls();
    Num2LcdNum(num,DOT_NUM_LIULIANG);

#ifdef OLD_LCD
    LCD_SET(LCD_LIFANGMI);
    LCD_SET(LCD_LEIJI);
#else
    LCD_SET(LCD_Total);
    LCD_SET(LCD_Cubic);
#endif

    LCD_Disp();
}


#ifdef OLD_LCD
/**
 * @Description: 剩余流量界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num 剩余流量值（实际值的1000倍，最后显示转化为带3位小数的数字）
 */
void Screen_ShengYu(uint32_t num)
{


	LCD_Dis_Cls();

    Num2LcdNum(num,DOT_NUM_LIULIANG);

    LCD_SET(LCD_LIFANGMI);
    LCD_SET(LCD_SHENGYU);

    LCD_Disp();


}

#endif
/**
 * @Description: 表号界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num  显示表的号码
 */
void Screen_MeterNummber(uint8_t *buf)
{
//    LCD_Dis_Cls();
//    Num2LcdNum(num,NO_DOT_NUM);
//    LCD_SET(LCD_MeterNumber);
//    LCD_Disp();

    uint8_t tmp=0;
    int i  = 0;
    LCD_Dis_Cls();
    for(i=0;i < 8;i++)
    {
    	 tmp = buf[i]%10;
    	 LCD_Conver_Num(tmp,&g_seg_num[7 - i]);   //将表号显示出来
    }
//    LCD_SET(LCD_MeterNumber);

    LCD_Disp();
}

/**
 * @Description: 信号界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num  显示信号质量数
 */
void Screen_Signal(uint32_t num)
{
    LCD_Dis_Cls();

//    LCD_SET(LCD_Signal);
    if(1)
    {
    	LCD_Conver_Symbol('O',&g_seg_num[0]);
    	LCD_Conver_Symbol('F',&g_seg_num[1]);
    	LCD_Conver_Symbol('F',&g_seg_num[2]);
    	Num2LcdNum(99,NO_DOT_NUM);
    }else{
    	LCD_Conver_Symbol('O',&g_seg_num[0]);
    	LCD_Conver_Symbol('N',&g_seg_num[1]);
    	Num2LcdNum(num,NO_DOT_NUM);
    }
    LCD_Disp();
}


/**
 * @Description: 电池电量界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num  电池电量质量数
 */
void Screen_BatteryPower(uint32_t num)
{
    LCD_Dis_Cls();
    Num2LcdNum(num,NO_DOT_NUM);
    LCD_SET(LCD_LowPower);
    LCD_Disp();
}

/**
 * @Description: 电池电量界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num  电池电量质量数
 */
void Screen_Temperature(uint32_t num)
{
    LCD_Dis_Cls();
    Num2LcdNum(num,DOT_NUM_TEMP);
    LCD_SET(LCD_Degree);
    LCD_SET(LCD_Temperature);
    LCD_Disp();
}
/**
 * @Description: 剩余流速界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num 流速值（实际值的1000倍，最后显示转化为带3位小数的数字）
 */
void Screen_FlowSpeed(int num)
{
    LCD_Dis_Cls();
    Num2LcdNum(num,DOT_NUM_LIULIANG);
#ifdef OLD_LCD
    LCD_SET(LCD_LIFANGMI);
    LCD_SET(LCD_FENDUAN);
#else
    LCD_SET(LCD_Current);
//    LCD_SET(LCD_CubicHour);
    LCD_SET(LCD_Cubic);
    LCD_SET(LCD_QuaqueHour);
#endif

    LCD_Disp();
}

/**
 * @Description: 实际界面 显示格式 年-月-日
 * @Input: 日期数据缓冲 16进制数据格式
 * @Output: 无
 * @return {*}无
 * @param {uint8_t} *buf 日期数据缓冲 日：buf[0];月：buf[1];年：buf[2]；
 */
void Screen_Time(uint8_t *buf)
{
    uint8_t tmp=0;

    LCD_Dis_Cls();

    tmp = buf[0]%10;
    LCD_Conver_Num(tmp,&g_seg_num[7]);   //日期 日

    tmp = buf[0]/10;
    tmp = tmp>9?(tmp%10):tmp;
    LCD_Conver_Num(tmp,&g_seg_num[6]);
    LCD_Conver_Symbol('-',&g_seg_num[5]);  //"-"

    tmp = buf[1]%10;
    LCD_Conver_Num(tmp,&g_seg_num[4]);   //日期 月
    tmp = buf[1]/10;
    tmp = tmp>9?(tmp%10):tmp;
    LCD_Conver_Num(tmp,&g_seg_num[3]);
    LCD_Conver_Symbol('-',&g_seg_num[2]);  //"-"

    tmp = buf[2]%10;
    LCD_Conver_Num(tmp,&g_seg_num[1]);   //日期 年
    tmp = buf[2]/10;
    tmp = tmp>9?(tmp%10):tmp;
    LCD_Conver_Num(tmp,&g_seg_num[0]);

    LCD_SET(LCD_Time);

    LCD_Disp();
}

#ifdef OLD_LCD
/**
 * @Description: 剩余金额
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num 剩余流量值（实际值的1000倍，最后显示转化为带3位小数的数字）
 */
void Screen_Money(uint32_t num)
{
    LCD_Dis_Cls();

    Num2LcdNum(num,DOT_NUM_LIULIANG);

    LCD_SET(LCD_YUAN);
    LCD_SET(LCD_BENQI);
    LCD_SET(LCD_SHENGYU);

    LCD_Disp();
}
#endif
/**
 * @Description: 检定模式下显示累积体积界面
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param {uint32_t} num 累积流量值（实际值的100000倍，最后显示转化为带5位小数的数字）
 */
void Screen_VerificationTotalCubic(uint32_t num)
{
    LCD_Dis_Cls();
    Num2LcdNum(num,DOT_NUM_TURBOLIULIANG);

    LCD_SET(LCD_Verification);
    LCD_SET(LCD_Total);
    LCD_SET(LCD_Cubic);
    LCD_Disp();
}



/**
 * @Description:阀开
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param 无
 */
void Screen_ExValueOpen(void)
{
    LCD_SET(LCD_OpenValve);
    LCD_Disp();
}

/**
 * @Description: 阀关
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param 无
 */
void Screen_ExValueClose()
{
    LCD_SET(LCD_CloseValve);
    LCD_Disp();
}


///**
// * @Description: 非满管
// * @Input: 无
// * @Output: 无
// * @return {*}
// * @param 无
// */
//void Screen_ExNotFullPipe()
//{
//    LCD_SET(LCD_NotFullPipe);
//    LCD_Disp();
//}


/**
 * @Description: 显示无电标志符号
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param 无
 */
void Screen_ExLowPower(void)
{
    LCD_SET(LCD_LowPower);
    LCD_Disp();
}

void Screen_ForwardWater(void)
{
    LCD_SET(LCD_ForwardWater);
    LCD_Disp();
}
void Screen_BackwardWater(void)
{
    LCD_SET(LCD_BackwardWater);
    LCD_Disp();
}

void Screen_ExVerificationMode(void)
{
    LCD_SET(LCD_Verification);
    LCD_SET(LCD_Cubic);
    LCD_Disp();
}

#if OLD_LCD
/**
 * @Description: 请充值充值
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param 无
 */
void Screen_exNeedCharge(void)
{
    LCD_SET(LCD_QINGCHONGZHI);
    LCD_Disp();
}

/**
 * @Description: 请充值充值
 * @Input: 无
 * @Output: 无
 * @return {*}
 * @param 无
 */
void Screen_exFinishCharge(void)
{
    LCD_SET(LCD_YICHONGZHI);
    LCD_Disp();
}

#endif

void Screen_ParameterInfo(void)
{
    LCD_Dis_Cls();
	LCD_Conver_Symbol('[',&g_seg_num[2]);
	LCD_Conver_Symbol('P',&g_seg_num[4]);
	LCD_Conver_Symbol(']',&g_seg_num[6]);
	LCD_Disp();
}

void Screen_HistoryInfo(void)
{
    LCD_Dis_Cls();
	LCD_Conver_Symbol('[',&g_seg_num[2]);
	LCD_Conver_Symbol('H',&g_seg_num[4]);
	LCD_Conver_Symbol(']',&g_seg_num[6]);
	LCD_Disp();
}

void Screen_SystemStateInfo(void)
{
    LCD_Dis_Cls();
	LCD_Conver_Symbol('[',&g_seg_num[2]);
	LCD_Conver_Symbol('S',&g_seg_num[4]);
	LCD_Conver_Symbol(']',&g_seg_num[6]);
	LCD_Disp();
}
void Screen_ErrorInfo(void)
{
    LCD_Dis_Cls();
	LCD_Conver_Symbol('[',&g_seg_num[2]);
	LCD_Conver_Symbol('E',&g_seg_num[4]);
	LCD_Conver_Symbol(']',&g_seg_num[6]);
	LCD_Disp();
}

void Screen_GoBack(void)
{
    LCD_Dis_Cls();
	LCD_Conver_Symbol('[',&g_seg_num[2]);
	LCD_Conver_Symbol('B',&g_seg_num[4]);
	LCD_Conver_Symbol(']',&g_seg_num[6]);
	LCD_Disp();
}

void Screen_SoftReset(void)
{
    LCD_Dis_Cls();
	LCD_Conver_Symbol('R',&g_seg_num[1]);
	LCD_Conver_Symbol('E',&g_seg_num[2]);
	LCD_Conver_Symbol('B',&g_seg_num[3]);
	LCD_Conver_Symbol('O',&g_seg_num[4]);
	LCD_Conver_Symbol('O',&g_seg_num[5]);
	LCD_Conver_Symbol('T',&g_seg_num[6]);
	LCD_Disp();
}

void Screen_ClearCapacity(uint32_t flag)
{
    LCD_Dis_Cls();
	LCD_Conver_Symbol('[',&g_seg_num[0]);
	LCD_Conver_Symbol('L',&g_seg_num[1]);
	LCD_Conver_Symbol('R',&g_seg_num[2]);
	LCD_Conver_Symbol('-',&g_seg_num[3]);
    if(!flag)
    {
    	LCD_Conver_Symbol('O',&g_seg_num[5]);
    	LCD_Conver_Symbol('F',&g_seg_num[6]);
    	LCD_Conver_Symbol('F',&g_seg_num[7]);
    }else{
    	LCD_Conver_Symbol('O',&g_seg_num[6]);
    	LCD_Conver_Symbol('N',&g_seg_num[7]);
    }

	LCD_Disp();
}
void Screen_TotalTime(uint32_t num)
{
    LCD_Dis_Cls();
    Num2LcdNum(num,NO_DOT_NUM);
    LCD_Disp();
}

/*==============================================================================
 * 26.sonar_lcd_measure：顺流/逆流飞行时间同屏显示
 *
 * 段码屏共 8 位数码管，从左到右编号 1~8：
 *     位 1~3：顺流 Tf，3 位，单位 0.1 µs（右对齐）
 *     位 4  ：分隔符 '-'
 *     位 5~7：逆流 Tr，3 位，单位 0.1 µs（右对齐）
 *     位 8  ：留空（预留给后续单位/状态图标）
 *
 * 位 2、位 6 的小数点常亮，所以 685 读作 68.5、687 读作 68.7：
 *     68.5-68.7
 *
 * ps -> 0.1µs 用四舍五入（+50000 再 /100000），最大显示 99.9µs，
 * 超出时饱和到 999（99.9），需要看大数请直接看串口原始 ps 值。
 *============================================================================*/
#define TOF_SHOW_UNIT_PS        100000u     /* 一个显示单位 = 0.1 µs */
#define TOF_SHOW_ROUND_PS       50000u      /* 0.05 µs，四舍五入 */
#define TOF_SHOW_MAX            999u        /* 3 位数码管上限 */

/* g_seg_dot[] 顺序为 DP7..DP1，即 g_seg_dot[n] 对应第 (7-n) 位的小数点 */
#define LCD_DOT_DIGIT2          g_seg_dot[5]    /* 第 2 位后的小数点：68.5 */
#define LCD_DOT_DIGIT6          g_seg_dot[1]    /* 第 6 位后的小数点：69.7 */

/**
 * @Description: 在指定位开始连续写 3 位十进制数（右对齐、高位补 0）
 * @param {uint32_t} value 0~999，超过 999 饱和为 999
 * @param {uint8_t}  start 起始位下标（0 = 第 1 位数码管）
 */
static void lcd_put_num3(uint32_t value, uint8_t start)
{
    if(value > TOF_SHOW_MAX)
    {
        value = TOF_SHOW_MAX;
    }

    LCD_Conver_Num((uint8_t)((value / 100u) % 10u), &g_seg_num[start]);
    LCD_Conver_Num((uint8_t)((value / 10u) % 10u),  &g_seg_num[start + 1]);
    LCD_Conver_Num((uint8_t)(value % 10u),         &g_seg_num[start + 2]);
}

/**
 * @Description: 顺流/逆流飞行时间同屏显示
 * @param {uint32_t} fwd_ps 顺流飞行时间，单位 ps
 * @param {uint32_t} bwd_ps 逆流飞行时间，单位 ps
 * @note  只清一次显示缓存、最后统一 LCD_Disp()，避免每帧两次刷新造成闪烁
 */
void Screen_BothTofPage(uint32_t fwd_ps, uint32_t bwd_ps)
{
    uint32_t fwd_show = (fwd_ps + TOF_SHOW_ROUND_PS) / TOF_SHOW_UNIT_PS;
    uint32_t bwd_show = (bwd_ps + TOF_SHOW_ROUND_PS) / TOF_SHOW_UNIT_PS;
    uint8_t i;

    for(i = 0; i < 12; i++)
    {
        g_FBn_Buff[i] = 0;
    }

    lcd_put_num3(fwd_show, 0);                  /* 第 1~3 位：顺流 Tf */
    LCD_Conver_Symbol('-', &g_seg_num[3]);      /* 第 4 位：分隔符 */
    lcd_put_num3(bwd_show, 4);                  /* 第 5~7 位：逆流 Tr */

    LCD_Dot(LCD_DOT_DIGIT2);                    /* 68.5 */
    LCD_Dot(LCD_DOT_DIGIT6);                    /* 68.7 */

    LCD_Disp();
}
