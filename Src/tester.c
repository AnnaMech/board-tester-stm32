/*
 * tester.c
 *
 *  Created on: 03.08.2026
 *      Author: ANNA MECHLIS
 */

#include "tester.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "i2c.h"
#include <stdio.h>

#define UART_UNDETERMINED 0xFFFFFFFF   // UART: line active but baud not measurable

static uint32_t volatile *pPortAMode    = (uint32_t*) 0x48000000;  // GPIOA MODER
static uint32_t volatile *pPortA_PU_Reg = (uint32_t*) 0x4800000C;  // GPIOA PUPDR
static uint32_t volatile *pPortAIn      = (uint32_t*) 0x48000010;  // GPIOA IDR

static uint8_t found[128] = {0};        // I2C addresses found during a scan
static int found_count = 0;
static uint32_t uart_baud = 0;

uint32_t uart_detect(void);
uint32_t spi_detect(void);
extern void uart_send_string(const char *s);

typedef enum {
    STATE_MENU,
    STATE_SELECTED,
    STATE_SCANNING,
    STATE_RESULT
} State_t;

const char* menu[] = {
    "I2C Scanner",
    "UART Detect",
    "SPI Detect"
};

int menu_count = 3;
int selected = 0;
State_t state = STATE_MENU;

void tester_init(void)
{
    // PA0 -> input, for the push button
    *pPortAMode  &= ~(3 << 0);
    // PA0 -> pull-up (button pulls to GND when pressed)
    *pPortA_PU_Reg &= ~(3 << 0);
    *pPortA_PU_Reg |= (1 << 0);

    // PA8 -> output, for the buzzer
    *pPortAMode  &= ~(3 << 16);
    *pPortAMode  |= (1 << 16);

    // PA8 high by default (buzzer silent)
    uint32_t volatile *pPortAOut = (uint32_t*) 0x48000014;  // GPIOA ODR
    *pPortAOut |= (1 << 8);
}

// Button is active-low (pull-up + button to GND)
uint8_t button_pressed(void)
{
    return !(*pPortAIn & (1 << 0));
}

void draw_menu(void)
{
    ssd1306_Fill(Black);
    for (int i = 0; i < menu_count; i++)
    {
        ssd1306_SetCursor(10, i * 12);
        ssd1306_WriteString((char*)menu[i], Font_6x8, White);
        if (i == selected)
        {
            ssd1306_SetCursor(0, i * 12);
            ssd1306_WriteString(">", Font_6x8, White);   // cursor marker
        }
    }
    ssd1306_UpdateScreen();
}

// Main UI loop: MENU -> SELECTED -> SCANNING -> RESULT
void tester_run(void)
{
    switch(state)
    {
    static uint8_t need_redraw = 1;
    static uint32_t spi_freq = 0;

    case STATE_MENU:
        if (need_redraw)
        {
            draw_menu();
            need_redraw = 0;
        }
        if (button_pressed())
        {
            while (button_pressed());
            for (volatile int i = 0; i < 50000; i++);   // debounce delay

            // long press (still held) = confirm, short press = next item
            if (button_pressed())
            {
                while (button_pressed());
                state = STATE_SELECTED;
                need_redraw = 1;
            }
            else
            {
                selected = (selected + 1) % menu_count;
                need_redraw = 1;
            }
        }
        break;

    case STATE_SELECTED:
    {
        static uint8_t selected_drawn = 0;
        if (!selected_drawn)
        {
            // Show probe wiring instructions for the chosen mode
            ssd1306_Fill(Black);
            ssd1306_SetCursor(0, 0);
            ssd1306_WriteString(menu[selected], Font_6x8, White);
            if (selected == 0)  // I2C
            {
                ssd1306_SetCursor(0, 16);
                ssd1306_WriteString("RED  -> SCL", Font_6x8, White);
                ssd1306_SetCursor(0, 28);
                ssd1306_WriteString("BLACK-> SDA", Font_6x8, White);
                ssd1306_SetCursor(0, 40);
                ssd1306_WriteString("GND  -> GND", Font_6x8, White);
                ssd1306_SetCursor(0, 52);
                ssd1306_WriteString("Press btn", Font_6x8, White);
            }
            else if (selected == 1)  // UART
            {
                ssd1306_SetCursor(0, 16);
                ssd1306_WriteString("BLACK -> TX", Font_6x8, White);
                ssd1306_SetCursor(0, 28);
                ssd1306_WriteString("GND -> GND", Font_6x8, White);
                ssd1306_SetCursor(0, 40);
                ssd1306_WriteString("Press btn", Font_6x8, White);
            }
            else if (selected == 2)  // SPI
            {
                ssd1306_SetCursor(0, 16);
                ssd1306_WriteString("RED  -> SCK", Font_6x8, White);
                ssd1306_SetCursor(0, 28);
                ssd1306_WriteString("GND  -> GND", Font_6x8, White);
                ssd1306_SetCursor(0, 40);
                ssd1306_WriteString("Press btn", Font_6x8, White);
            }
            ssd1306_UpdateScreen();
            selected_drawn = 1;
        }

        if (button_pressed())
        {
            while (button_pressed());
            state = STATE_SCANNING;
            selected_drawn = 0;
        }

        ssd1306_UpdateScreen();                       // keep display refreshed
        for (volatile int i = 0; i < 100000; i++);
        break;
    }

    case STATE_SCANNING:
    {
        ssd1306_Fill(Black);
        ssd1306_SetCursor(0, 0);
        ssd1306_WriteString("Scanning...", Font_6x8, White);
        ssd1306_UpdateScreen();

        found_count = 0;

        if (selected == 0)  // I2C
        {
            i2c_switch_to_probes();       // move I2C from OLED pins to probe pins
            i2c_scan(found, &found_count);
            i2c_switch_to_oled();         // restore I2C to the OLED
        }
        else if (selected == 1)  // UART
        {
            uart_baud = uart_detect();
            found[0] = (uart_baud > 0) ? 1 : 0;
            found_count = (uart_baud > 0) ? 1 : 0;
        }
        else if (selected == 2)  // SPI
        {
            spi_freq = spi_detect();
            found_count = (spi_freq > 0) ? 1 : 0;
            found[0]    = (spi_freq > 0) ? 1 : 0;
        }

        state = STATE_RESULT;
        break;
    }

    case STATE_RESULT:
    {
        static uint8_t buzzed = 0;
        static uint8_t result_drawn = 0;

        if (!result_drawn)
        {
            ssd1306_Fill(Black);
            ssd1306_SetCursor(0, 0);

            if (found_count == 0)
            {
                ssd1306_WriteString("Not found!", Font_7x10, White);
            }
            else
            {
                if (selected == 0)  // I2C: list found addresses
                {
                    for (int i = 0; i < found_count; i++)
                    {
                        char buf[32];
                        sprintf(buf, "0x%02X", found[i]);
                        ssd1306_SetCursor(0, i * 12);
                        ssd1306_WriteString(buf, Font_7x10, White);
                    }
                }
                else if (selected == 1)  // UART: baud or unknown
                {
                    if (uart_baud == 0)
                        ssd1306_WriteString("UART: net", Font_6x8, White);
                    else if (uart_baud == UART_UNDETERMINED)
                        ssd1306_WriteString("UART: signal ?", Font_6x8, White);
                    else
                    {
                        char buf[24];
                        sprintf(buf, "UART: %lu", uart_baud);
                        ssd1306_WriteString(buf, Font_6x8, White);
                    }
                }
                else if (selected == 2)  // SPI: SCK frequency
                {
                    if (spi_freq == 0)
                        ssd1306_WriteString("SPI: No signal", Font_7x10, White);
                    else
                    {
                        char buf[24];
                        sprintf(buf, "SPI: %lukHz", spi_freq);
                        ssd1306_WriteString(buf, Font_7x10, White);
                    }
                }
            }
            ssd1306_UpdateScreen();
            result_drawn = 1;
        }

        // Short buzzer beep once when something was found
        if (!buzzed && found_count > 0)
        {
            uint32_t volatile *pPortAOut = (uint32_t*) 0x48000014;
            *pPortAOut &= ~(1 << 8);                     // buzzer on
            for (volatile int i = 0; i < 500000; i++);
            *pPortAOut |= (1 << 8);                      // buzzer off
            buzzed = 1;
        }

        if (button_pressed())
        {
            while (button_pressed());
            state = STATE_MENU;
            need_redraw = 1;
            buzzed = 0;
            result_drawn = 0;
        }
        break;
    }
   }
}


// Measure UART baud rate on PA10 (TIM1_CH3) using edge capture.
// Both edges are captured; the smallest interval is one bit period.
uint32_t uart_detect(void)
{
    uint32_t volatile *pAhb2Enr   = (uint32_t*) 0x5800004C;  // RCC AHB2ENR (GPIO)
    uint32_t volatile *pApb2Enr   = (uint32_t*) 0x58000060;  // RCC APB2ENR (TIM1)
    uint32_t volatile *pGpioAMode = (uint32_t*) 0x48000000;  // GPIOA MODER
    uint32_t volatile *pGpioAAfrh = (uint32_t*) 0x48000024;  // GPIOA AFRH
    uint32_t volatile *pTIM1CR1   = (uint32_t*) 0x40012C00;
    uint32_t volatile *pTIM1EGR   = (uint32_t*) 0x40012C14;
    uint32_t volatile *pTIM1SR    = (uint32_t*) 0x40012C10;
    uint32_t volatile *pTIM1CCMR2 = (uint32_t*) 0x40012C1C;  // channels 3/4
    uint32_t volatile *pTIM1CCER  = (uint32_t*) 0x40012C20;
    uint32_t volatile *pTIM1CNT   = (uint32_t*) 0x40012C24;
    uint32_t volatile *pTIM1PSC   = (uint32_t*) 0x40012C28;
    uint32_t volatile *pTIM1ARR   = (uint32_t*) 0x40012C2C;
    uint32_t volatile *pTIM1CCR3  = (uint32_t*) 0x40012C3C;  // capture, channel 3

    *pAhb2Enr |= (1 << 0);            // GPIOA clock
    *pApb2Enr |= (1 << 11);           // TIM1 clock

    *pGpioAMode &= ~(3u << 20);       // PA10 -> alternate function
    *pGpioAMode |=  (2u << 20);
    *pGpioAAfrh &= ~(0xFu << 8);      // PA10 -> AF1 (TIM1_CH3)
    *pGpioAAfrh |=  (1u << 8);

    *pTIM1CR1 &= ~(1 << 0);           // timer off while configuring
    *pTIM1PSC  = 3;                   // tick = 1 us (4 MHz / 4)
    *pTIM1ARR  = 0xFFFF;
    *pTIM1CNT  = 0;
    *pTIM1EGR |= (1 << 0);            // UG: load the prescaler now

    *pTIM1CCMR2 &= ~0xFF;
    *pTIM1CCMR2 |=  (1 << 0);         // CC3S = 01: channel 3 as input on TI3
    *pTIM1CCMR2 |=  (3 << 4);         // IC3F: input filter (reject glitches)
    *pTIM1CCER &= ~((1<<9) | (1<<11));
    *pTIM1CCER |=  (1<<9) | (1<<11);  // CC3P + CC3NP: capture on both edges
    *pTIM1CCER |=  (1<<8);            // CC3E: enable capture

    *pTIM1SR &= ~(1 << 3);            // clear CC3IF
    *pTIM1CR1 |= (1 << 0);            // start timer

    uint32_t deltas[100];
    uint32_t got = 0, prev = 0;
    uint32_t timeout;

    timeout = 500000;                                   // wait ~0.5s for first edge
    while (!(*pTIM1SR & (1 << 3)) && timeout-- > 0);

    if (timeout > 0)
    {
        prev = *pTIM1CCR3;
        for (int i = 0; i < 100; i++)
        {
            timeout = 50000;
            while (!(*pTIM1SR & (1 << 3)) && timeout-- > 0);
            if (timeout == 0) break;
            uint32_t cap = *pTIM1CCR3;
            uint32_t d = (cap - prev) & 0xFFFF;         // 16-bit counter wrap-safe
            prev = cap;
            if (d >= 3) deltas[got++] = d;
        }
    }
    *pTIM1CR1 &= ~(1 << 0);           // stop timer

    // Case 1: almost no edges -> line is idle
    if (got < 5)
        return 0;

    // Smallest interval is the candidate for one bit
    uint32_t min_delta = 0xFFFFFFFF;
    for (uint32_t i = 0; i < got; i++)
        if (deltas[i] < min_delta) min_delta = deltas[i];

    // How many samples agree closely with the minimum (within +15%)
    uint32_t tight = 0;
    uint32_t limit = min_delta + (min_delta * 15) / 100;
    for (uint32_t i = 0; i < got; i++)
        if (deltas[i] <= limit) tight++;

    // Case 2: minimum isn't confirmed -> degenerate stream (e.g. 0x00)
    if (tight < 5)
        return UART_UNDETERMINED;

    // Case 3: measurement is solid -> compute baud
    uint32_t baud = 1000000 / min_delta;

    uint32_t standard_baud;
    if      (baud > 90000 && baud < 140000) standard_baud = 115200;
    else if (baud > 45000 && baud < 70000)  standard_baud = 57600;
    else if (baud > 30000 && baud < 45000)  standard_baud = 38400;
    else if (baud > 15000 && baud < 24000)  standard_baud = 19200;
    else if (baud > 7000  && baud < 12000)  standard_baud = 9600;
    else return UART_UNDETERMINED;    // not a standard rate -> don't trust it

    return standard_baud;
}

// Measure SPI SCK frequency on PA9 (TIM1_CH2) using edge capture.
// Smallest interval between edges is half the clock period.
uint32_t spi_detect(void)
{
    uart_send_string("spi_detect start\r\n");   // debug

    uint32_t volatile *pAhb2Enr   = (uint32_t*) 0x5800004C;  // RCC AHB2ENR (GPIO)
    uint32_t volatile *pApb2Enr   = (uint32_t*) 0x58000060;  // RCC APB2ENR (TIM1)
    uint32_t volatile *pGpioAMode = (uint32_t*) 0x48000000;  // GPIOA MODER
    uint32_t volatile *pGpioAAfrh = (uint32_t*) 0x48000024;  // GPIOA AFRH
    uint32_t volatile *pTIM1CR1   = (uint32_t*) 0x40012C00;
    uint32_t volatile *pTIM1EGR   = (uint32_t*) 0x40012C14;
    uint32_t volatile *pTIM1SR    = (uint32_t*) 0x40012C10;
    uint32_t volatile *pTIM1CCMR1 = (uint32_t*) 0x40012C18;  // channels 1/2
    uint32_t volatile *pTIM1CCER  = (uint32_t*) 0x40012C20;
    uint32_t volatile *pTIM1CNT   = (uint32_t*) 0x40012C24;
    uint32_t volatile *pTIM1PSC   = (uint32_t*) 0x40012C28;
    uint32_t volatile *pTIM1ARR   = (uint32_t*) 0x40012C2C;
    uint32_t volatile *pTIM1CCR2  = (uint32_t*) 0x40012C38;  // capture, channel 2

    *pAhb2Enr |= (1 << 0);            // GPIOA clock
    *pApb2Enr |= (1 << 11);           // TIM1 clock

    *pGpioAMode &= ~(3u << 18);       // PA9 -> alternate function
    *pGpioAMode |=  (2u << 18);
    *pGpioAAfrh &= ~(0xFu << 4);      // PA9 -> AF1 (TIM1_CH2)
    *pGpioAAfrh |=  (1u << 4);

    *pTIM1CR1 &= ~(1 << 0);           // timer off while configuring
    *pTIM1PSC  = 0;                   // tick = 0.25 us (full 4 MHz), for higher ceiling
    *pTIM1ARR  = 0xFFFF;
    *pTIM1CNT  = 0;
    *pTIM1EGR |= (1 << 0);            // UG: load the prescaler now

    *pTIM1CCMR1 &= ~(0xFF << 8);      // clear channel-2 bits (high byte of CCMR1)
    *pTIM1CCMR1 |=  (1 << 8);         // CC2S = 01: channel 2 as input on TI2
    *pTIM1CCMR1 |=  (0 << 12);        // IC2F = 0: filter off (SCK edges are fast)
    *pTIM1CCER &= ~((1<<5) | (1<<7));
    *pTIM1CCER |=  (1<<5) | (1<<7);   // CC2P + CC2NP: capture on both edges
    *pTIM1CCER |=  (1<<4);            // CC2E: enable capture

    *pTIM1SR &= ~(1 << 2);            // clear CC2IF
    *pTIM1CR1 |= (1 << 0);            // start timer

    uint32_t deltas[100];
    uint32_t got = 0, prev = 0;
    uint32_t timeout;

    timeout = 500000;
    while (!(*pTIM1SR & (1 << 2)) && timeout-- > 0);

    if (timeout > 0)
    {
        prev = *pTIM1CCR2;
        for (int i = 0; i < 100; i++)
        {
            timeout = 50000;
            while (!(*pTIM1SR & (1 << 2)) && timeout-- > 0);
            if (timeout == 0) break;
            uint32_t cap = *pTIM1CCR2;
            uint32_t d = (cap - prev) & 0xFFFF;         // 16-bit counter wrap-safe
            prev = cap;
            if (d >= 2) deltas[got++] = d;
        }
    }
    *pTIM1CR1 &= ~(1 << 0);           // stop timer

    char buf[40];
    sprintf(buf, "got:%lu\r\n", got);
    uart_send_string(buf);            // debug

    if (got < 5)
        return 0;                     // no activity

    // Smallest interval between edges = half of the SCK period
    uint32_t min_delta = 0xFFFFFFFF;
    for (uint32_t i = 0; i < got; i++)
        if (deltas[i] < min_delta) min_delta = deltas[i];

    // full period = 2 * min_delta; tick = 0.25 us, so 4 ticks per microsecond
    uint32_t freq_khz = 4000 / (2 * min_delta);

    sprintf(buf, "SCK min:%lu f:%lukHz\r\n", min_delta, freq_khz);
    uart_send_string(buf);            // debug

    return freq_khz;
}

