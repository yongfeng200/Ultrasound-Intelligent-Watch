/* The SDK startup references all vectors even in this polling-only image.
   A stray interrupt must not enter a meter demo ISR. Let the watchdog reset. */
void unexpected_irq(void)
{
    for (;;) { }
}

#define IRQ(name) void name##_IRQHandler(void) __attribute__((alias("unexpected_irq")))
IRQ(Soft0); IRQ(Soft1); IRQ(Wake); IRQ(ResValid); IRQ(BatFail);
IRQ(C32kFail); IRQ(C8mFail); IRQ(Key); IRQ(Ring); IRQ(Rtc); IRQ(Exint);
IRQ(CpuTimer); IRQ(TIMER); IRQ(I2C); IRQ(UART1); IRQ(UART0);
IRQ(FLASH); IRQ(SPI); IRQ(ADC);
#define GPIO_PAIR(n) IRQ(ExtGpioA##n); IRQ(ExtGpioB##n)
GPIO_PAIR(0); GPIO_PAIR(1); GPIO_PAIR(2); GPIO_PAIR(3);
GPIO_PAIR(4); GPIO_PAIR(5); GPIO_PAIR(6); GPIO_PAIR(7);
GPIO_PAIR(8); GPIO_PAIR(9); GPIO_PAIR(10); GPIO_PAIR(11);
GPIO_PAIR(12); GPIO_PAIR(13); GPIO_PAIR(15);
IRQ(ExtGpioA14); IRQ(ExtGpio14); /* spelling in 28.sonar_meter/target/start.S */
