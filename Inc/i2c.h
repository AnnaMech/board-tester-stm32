/*
 * i2c.h
 *
 *  Created on: 03.08.2026
 *      Author: ANNA MECHLIS
 */

#ifndef I2C_H
#define I2C_H

#include <stdint.h>
#include <stddef.h>

void i2c_init(void);
void i2c_write(uint8_t addr, uint8_t reg, uint8_t* data, size_t len);
void i2c_scan(uint8_t* found, int* found_count);
void i2c_switch_to_probes(void);
void i2c_switch_to_oled(void);

void i2c_read(uint8_t addr, uint8_t reg, uint8_t* data, size_t len);

#endif
