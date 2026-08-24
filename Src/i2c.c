/*
 * i2c.c
 *
 *  Created on: 03.08.2026
 *      Author: ANNA MECHLIS
 */

#include "i2c.h"
#include "ssd1306_fonts.h"
#include <stdio.h>

// --- I2C1 registers ---
static uint32_t volatile *pI2C1CR1      = (uint32_t*) 0x40005400;	// CR1
static uint32_t volatile *pI2C1CR2      = (uint32_t*) 0x40005404;	// CR2
static uint32_t volatile *pI2C1ISR      = (uint32_t*) 0x40005418;	// interrupt & status
static uint32_t volatile *pI2C1ICR      = (uint32_t*) 0x4000541C;	// interrupt clear
static uint32_t volatile *pI2C_TimingR  = (uint32_t*) 0x40005410;	// TIMINGR
static uint32_t volatile *pI2C1_TXDR    = (uint32_t*) 0x40005428;	// TX data
static uint32_t volatile *pI2C1_RXDR    = (uint32_t*) 0x40005424;	// RX data

// --- RCC / GPIO registers ---
static uint32_t volatile *pApb1Enr      = (uint32_t*) 0x58000058;	// RCC APB1ENR1
static uint32_t volatile *pClkctrlreg   = (uint32_t*) 0x5800004C;	// RCC AHB2ENR (GPIO)
static uint32_t volatile *pPortBMode    = (uint32_t*) 0x48000400;	// GPIOB MODER
static uint32_t volatile *pPortBAfMode  = (uint32_t*) 0x48000420;	// GPIOB AFRL
static uint32_t volatile *pPortBOType   = (uint32_t*) 0x48000404;	// GPIOB OTYPER
static uint32_t volatile *pPortAMode    = (uint32_t*) 0x48000000;	// GPIOA MODER
static uint32_t volatile *pPortAAfMode_H= (uint32_t*) 0x48000024;	// GPIOA AFRH (pins 8..15)
static uint32_t volatile *pPortAOType   = (uint32_t*) 0x48000004;	// GPIOA OTYPER


// Bring up I2C1 with the OLED on PB6/PB7 (default routing)
void i2c_init(void)
{

	 *pApb1Enr     |= (1 << 17);	// enable USART2 clock (shared APB1 setup)
	 *pClkctrlreg  |= (1 << 1);		// enable GPIOB clock

	 *pPortBMode   &= ~(3 << 12);	// PB6 -> alternate function
     *pPortBMode   |=  (2 << 12);

	 *pPortBAfMode &= ~(0xF << 24);	// PB6 -> AF4 (I2C1_SCL)
	 *pPortBAfMode |=  (4 << 24);

	 *pPortBMode   &= ~(3 << 14);	// PB7 -> alternate function
	 *pPortBMode   |=  (2 << 14);

	 *pPortBAfMode &= ~(0xF << 28);	// PB7 -> AF4 (I2C1_SDA)
	 *pPortBAfMode |=  (4 << 28);

	 *pPortBOType  |= (1 << 6);  	// PB6 open-drain (required for I2C)
	 *pPortBOType  |= (1 << 7);  	// PB7 open-drain

	 *pApb1Enr     |= (1 << 21);	// enable I2C1 clock

	 *pI2C1CR1     &= ~(1 << 0);	// PE=0: disable before configuring
	 *pI2C_TimingR = 0x00004F4F;	// timing for ~100 kHz at this clock
	 *pI2C1CR1     |= (1 << 0);     // PE=1: enable peripheral

}

// Write: send register address followed by len data bytes
void i2c_write(uint8_t addr, uint8_t reg, uint8_t* data, size_t len)
{
    *pI2C1CR2 = 0;
    *pI2C1CR2 |= (addr << 1);		// 7-bit slave address
    *pI2C1CR2 |= ((len + 1) << 16); // NBYTES = reg + data
    *pI2C1CR2 |= (1 << 25);         // AUTOEND
    *pI2C1CR2 |= (1 << 13);         // START

    // send reg
    while (!(*pI2C1ISR & (1<<1)));   // wait TXE
    *pI2C1_TXDR = reg;

    // send data bytes
    for (size_t i = 0; i < len; i++)
    {
        while (!(*pI2C1ISR & (1<<1)));  // wait TXE
        *pI2C1_TXDR = data[i];
    }

    while (!(*pI2C1ISR & (1<<5)));	   // wait STOP
    *pI2C1ICR |= (1 << 5);             // clear STOPF
}

// Probe every 7-bit address; an address that ACKs (STOP without NACK) is a device
void i2c_scan(uint8_t* found, int* found_count)
{
    *found_count = 0;

    for (int addr = 1; addr < 128; addr++)
    {
        *pI2C1CR2 = 0;
        *pI2C1CR2 |= (addr << 1);	// address to probe
        *pI2C1CR2 |= (1 << 13);		// START
        *pI2C1CR2 |= (1 << 25);		// AUTOEND

        int32_t timeout = 1000000;
        // wait for STOP (bit 5) or NACK (bit 4)
        while (!(*pI2C1ISR & (1<<5)) && !(*pI2C1ISR & (1<<4)) && timeout-- > 0);
        for (volatile int i = 0; i < 100; i++);

        // STOP set and no NACK => the device acknowledged
        if ((*pI2C1ISR & (1<<5)) && !(*pI2C1ISR & (1<<4)))
        {
            if (addr != 0x3C)  	  // skip the on-board OLED
            {
                found[(*found_count)++] = addr;
            }
        }

        *pI2C1ICR |= (1 << 4);	// clear NACKF
        *pI2C1ICR |= (1 << 5);	// clear STOPF
        for (volatile int i = 0; i < 1000; i++);
    }
}

// Reroute I2C1 from the OLED pins (PB6/PB7) to the external probes (PA9/PA10)
void i2c_switch_to_probes(void)
{
    *pPortBMode &= ~(3 << 12);       // release PB6 (back to input)
    *pPortBMode &= ~(3 << 14);       // release PB7

    *pPortAMode &= ~(3 << 18);       // PA9 -> alternate function
    *pPortAMode |=  (2 << 18);
    *pPortAAfMode_H &= ~(0xF << 4);  // PA9 -> AF4 (I2C1_SCL)
    *pPortAAfMode_H |=  (4 << 4);

    *pPortAMode &= ~(3 << 20);       // PA10 -> alternate function
    *pPortAMode |=  (2 << 20);
    *pPortAAfMode_H &= ~(0xF << 8);  // PA10 -> AF4 (I2C1_SDA)
    *pPortAAfMode_H |=  (4 << 8);

    *pPortAOType |= (1 << 9);        // PA9 open-drain
    *pPortAOType |= (1 << 10);       // PA10 open-drain

    *pI2C1CR1 &= ~(1 << 0);          // restart I2C1 on the new pins
    *pI2C_TimingR = 0x00004F4F;
    *pI2C1CR1 |= (1 << 0);
}

// Reroute I2C1 back to the OLED pins (PB6/PB7)
void i2c_switch_to_oled(void)
{
    *pPortAMode &= ~(3 << 18);       // release PA9
    *pPortAMode &= ~(3 << 20);       // release PA10

    *pPortBMode &= ~(3 << 12);       // PB6 -> alternate function
    *pPortBMode |=  (2 << 12);       // (AF4 already set in i2c_init)

    *pPortBMode &= ~(3 << 14);       // PB7 -> alternate function
    *pPortBMode |=  (2 << 14);

    *pI2C1CR1 &= ~(1 << 0);          // restart I2C1 on the OLED pins
    *pI2C_TimingR = 0x00004F4F;
    *pI2C1CR1 |= (1 << 0);
}


// Read: write register address, then read len bytes back
void i2c_read(uint8_t addr, uint8_t reg, uint8_t* data, size_t len)
{
    // Phase 1: write the register address
    *pI2C1CR2 = 0;
    *pI2C1CR2 |= (addr << 1);
    *pI2C1CR2 |= (1 << 16);   // NBYTES = 1
    *pI2C1CR2 |= (1 << 25);   // AUTOEND
    *pI2C1CR2 |= (1 << 13);   // START

    while (!(*pI2C1ISR & (1<<1)));  // wait TXE
    *pI2C1_TXDR = reg;

    while (!(*pI2C1ISR & (1<<5)));  // wait STOP
    *pI2C1ICR |= (1 << 5);          // clear STOPF

    // Phase 2: read the data
    *pI2C1CR2 = 0;
    *pI2C1CR2 |= (addr << 1);
    *pI2C1CR2 |= (1 << 10);   // RD_WRN = read
    *pI2C1CR2 |= (len << 16); // NBYTES
    *pI2C1CR2 |= (1 << 25);   // AUTOEND
    *pI2C1CR2 |= (1 << 13);   // START

    for (size_t i = 0; i < len; i++)
    {
        while (!(*pI2C1ISR & (1<<2)));  // wait RXNE
        data[i] = *pI2C1_RXDR;
    }

    while (!(*pI2C1ISR & (1<<5)));  // wait STOP
    *pI2C1ICR |= (1 << 5);          // clear STOPF
}

