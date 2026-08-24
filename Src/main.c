#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "i2c.h"
#include "tester.h"
#include <stdio.h>
#include <stdint.h>

// Send a string over USART2 — used for debug output to a serial terminal
void uart_send_string(const char *s)
{
    uint32_t volatile *pUsart2Isr = (uint32_t*) 0x4000441C;   // USART2 ISR
    uint32_t volatile *pUsart2Tdr = (uint32_t*) 0x40004428;   // USART2 TX data register
    while (*s) {
        while (!(*pUsart2Isr & (1 << 7)));                    // wait for TXE (transmit register empty)
        *pUsart2Tdr = *s++;
    }
}

int main(void)
{
    // --- USART2: debug output, pins PA2/PA3 ---
    uint32_t volatile *pApb1Enr     = (uint32_t*) 0x58000058;   // RCC APB1ENR1
    uint32_t volatile *pClkctrlreg  = (uint32_t*) 0x5800004C;	// RCC AHB2ENR (GPIO)
    uint32_t volatile *pPortAMode   = (uint32_t*) 0x48000000;	// GPIOA MODER
    uint32_t volatile *pPortAAfMode = (uint32_t*) 0x48000020;	// GPIOA AFRL
    uint32_t volatile *pUsart2CR1   = (uint32_t*) 0x40004400;	// USART2 CR1
    uint32_t volatile *pUsart2BRR   = (uint32_t*) 0x4000440C;	// USART2 BRR

    *pApb1Enr     |= (1 << 17);									// enable USART2 clock
    *pClkctrlreg  |= (1 << 0);									// enable GPIOA clock

    *pPortAMode   &= ~(3 << 4);									// PA2 -> alternate function
    *pPortAMode   |=  (2 << 4);
    *pPortAAfMode &= ~(0xF << 8);								// PA2 -> AF7 (USART2_TX)
    *pPortAAfMode |=  (7 << 8);

    *pUsart2BRR    = 0x22;										// baud divider for 115200 @ 4 MHz (0x22 = 34)
    *pUsart2CR1   |= (1 << 3);									// TE — enable transmitter
    *pUsart2CR1   |= (1 << 0);									// UE — enable USART

    // Tester peripherals
    i2c_init();													// I2C1 (probe bus + OLED)
    ssd1306_Init();												// display init
    tester_init();												// button, buzzer, GPIO


    while(1)
    {
        tester_run();											// main loop: menu -> select -> scan -> result
    }
}
