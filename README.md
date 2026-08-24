# board-tester-stm32

A small handheld probe tool for identifying what's on an unknown board's header.
You clip two probes onto the pins, pick a mode with the button, and it reports
back on the OLED: which I2C addresses respond, what baud rate a UART line is
running, or how fast an SPI clock is going.

It runs on a Nucleo-WL55. I wrote it to get properly comfortable with bare-metal
STM32, so the firmware talks to the peripherals directly through their registers
(clocks, GPIO, I2C, and the timers) rather than through HAL.

## Features

- **I2C scanner** — walks addresses 0x01–0x7F and lists the ones that ACK. The
  display's own address (0x3C) is skipped so it isn't reported as a device.
- **UART detector** — measures the baud rate of a TX line with no prior knowledge
  of its speed and rounds it to the nearest standard rate. Reliable from 1200 to
  115200.
- **SPI detector** — measures an SPI master's SCK frequency, from about 15 kHz up
  to 1 MHz.

Each result is shown on the OLED, with a short buzzer beep when something is
found.

## How it works

The UART and SPI detectors both use TIM1 in input-capture mode. The timer latches
its counter on each edge of the probed pin, in hardware, so the measurement
doesn't depend on loop timing. Capturing on both edges and taking the smallest
interval gives one bit period for UART (baud = 1e6 / bit) and one half clock
period for SPI.

For UART the test signal is 0x55 ('U'), whose alternating bit pattern produces an
edge every bit and gives the cleanest possible measurement; this is the same
character auto-baud schemes use. A stream with no bit-to-bit transitions (e.g.
0x00) has no single-bit edge to measure, so the detector reports the line as
active but the rate as unknown rather than printing a wrong value.

Each mode was checked against a known source rather than a self-loopback: an
MCP23017 GPIO expander on the I2C bus, and a Nucleo-L496ZG generating UART and SPI
at configured rates.

The measurement ceiling comes from the timer resolution at the WL55's default
4 MHz clock; past ~1 MHz the SPI half-period approaches a single timer tick and
readings are no longer meaningful.

## Hardware

- Nucleo-WL55 (STM32WL55)
- SSD1306 128x64 OLED, I2C
- Push button and a buzzer
- Two probe wires and a ground clip

| Signal         | Pin       |
|----------------|-----------|
| OLED SCL / SDA | PB6 / PB7 |
| Probe (red)    | PA9       |
| Probe (black)  | PA10      |
| Ground         | GND       |
| Button         | PA0       |
| Buzzer         | PA8       |

The probes stay on PA9 and PA10; their meaning depends on the mode (PA9 is I2C SCL
or SPI SCK, PA10 is I2C SDA or UART TX), and the screen shows which probe goes
where before each scan.

## Repository layout

This is the tester source on its own. It was developed inside an STM32CubeIDE
project (started from an ST WL55 example template); the files here are the parts I
wrote plus the OLED library, without the generated project skeleton.

    Src/   main.c, tester.c, i2c.c   — tester logic
           ssd1306.c, ssd1306_fonts.c
    Inc/   tester.h, i2c.h
           ssd1306.h, ssd1306_fonts.h, ssd1306_conf.h

## Acknowledgements

The OLED is driven by the SSD1306 library by Aleksander Alekseev (afiskon), here
adapted to bare-metal register-level I2C. It is MIT-licensed and itself based on
the ssd1306-stm32HAL library by Olivier Van den Eede (@4ilo). Its license text is
kept in `LICENSE-ssd1306`.

https://github.com/afiskon/stm32-ssd1306