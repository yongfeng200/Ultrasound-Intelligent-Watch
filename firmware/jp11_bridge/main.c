#include "ls1d_std_clock.h"
#include "ls1d_std_gpio.h"
#include "ls1d_std_uart.h"
#include "ls1d_std_wdg.h"
#include "bridge.h"

static Bridge bridge;

static int external_clock_ok(unsigned selected, unsigned failed)
{
    return (PMU->TIMING & (selected | failed)) == selected;
}

static void meter_init(unsigned bus_hz)
{
    UART_InitTypeDef config;
    UART_StructInit(&config);
    config.UART_BaudRate = bridge.baud;
    if (bridge.even) {
        config.UART_Parity_Control = UART_Parity_En;
        config.UART_Parity = UART_Parity_Even;
    }
    MBUS->FSM_CTRL0 = 0; /* no frame filter */
    if (bridge.baud == 115200) {
        /* LS1D100 manual 13.3.6/10/11: bus clock, 8 samples per bit,
           integer + Q8 fraction. The SDK uses 32768 Hz on UART1, too slow here. */
        unsigned scale = 8u * bridge.baud;
        unsigned div = (bus_hz * 256u + scale / 2u) / scale;
        MBUS->TFCNT = 0x40; /* bit 6 selects bus clock, loopback off */
        MBUS->SAMPLE_CTRL = 0x38;
        MBUS->LCR = UART_Word_Length_8b | UART_Lab_En;
        MBUS->IIR_FCR_DL_D = (unsigned char)div;
        MBUS->DAT_DL_L = (unsigned char)(div >> 8);
        MBUS->IER_DL_H = (unsigned char)(div >> 16);
        MBUS->LCR = UART_Word_Length_8b | config.UART_Parity_Control | config.UART_Parity;
        MBUS->IER_DL_H = 0;
    } else {
        MBUS->TFCNT = 0;
        UART_Init(UART1, &config);
    }
    CLOCK_DelayUs(200);
    UART1->IIR_FCR_DL_D = UART_FIFO_RX_RST | UART_FIFO_TX_RST;
}

int main(void)
{
    CLOCK_InitTypeDef clocks;
    UART_InitTypeDef pc;
    WDG_SetWatchDog(0x80007fff);
    CLOCK_StructInit(&clocks);
    CLOCK_Init(&clocks);
    unsigned bus_hz = external_clock_ok(CLOCK_HSE_SELECT_STATUS, CLOCK_HSE_FAIL)
                      ? 8000000u : CLOCK_GetClocksFreq();

    GPIO_PinRemapConfig(GPIO01_Remap_UART0, DISABLE);
    GPIO_PinRemapConfig(GPIO_Remap_UART0 & GPIO_Remap_UART1, ENABLE);
    UART_StructInit(&pc);
    pc.Clock_Freq = bus_hz;
    pc.UART_BaudRate = 115200;
    UART_Init(UART0, &pc);
    CLOCK_DelayUs(200);
    UART0->IIR_FCR_DL_D = UART_FIFO_RX_RST | UART_FIFO_TX_RST;
    bridge_init(&bridge);
    meter_init(bus_hz);

    /* Leave global interrupts disabled as in the vendor startup. No printf,
       LCD, sleep or flash operations on the receive path. */
    for (;;) {
        unsigned char meter = UART1->LSR;
        if (meter & 0x1f) {
            unsigned char byte = (meter & UART_LSR_FLAG_RXNE) ? UART1->DAT_DL_L : 0;
            bridge_receive(&bridge, meter, byte);
        }
        unsigned char host = UART0->LSR;
        if (host & UART_LSR_FLAG_RXNE) {
            unsigned char cmd = UART0->DAT_DL_L;
            if (!(host & 0x1e)) {
                if (cmd == '?')
                    bridge_status(&bridge, external_clock_ok(CLOCK_LSE_SELECT_STATUS, CLOCK_LSE_FAIL));
                else if (bridge_command(&bridge, cmd))
                    meter_init(bus_hz);
            }
        }
        if (host & UART_LSR_FLAG_TFE) {
            int byte = bridge_pop(&bridge);
            if (byte >= 0) UART0->DAT_DL_L = (unsigned char)byte;
        }
        WDG_DogFeed();
    }
}
