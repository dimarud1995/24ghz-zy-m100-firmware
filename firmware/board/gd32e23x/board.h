/* Board wiring of ZY-M100-V1.4-24G around U3 (GD32E230F8P6, TSSOP20).
 * U5/U6 taken from the stock firmware dump; continuity test (phase 2) double-checks.
 * TSSOP20 pins: 6 PA0 · 7 PA1 · 8 PA2 · 9 PA3 · 10 PA4 · 11 PA5 · 12 PA6 · 13 PA7 · 14 PB1 ·
 *               17 PA9 · 18 PA10 · 19 PA13 SWDIO · 20 PA14 SWCLK */
#ifndef BOARD_H
#define BOARD_H

#include "regs.h"

#define CORE_CLOCK_HZ       48000000u   /* IRC8M/2 × 12 */
#define PLL_MULT_CODE       10u         /* PLLMF code for ×12 (code = mult - 2) */
#define FLASH_WAIT_STATES   1u          /* 24 < f ≤ 48 MHz */

/* U5 (confirmed from the stock dump: USART0 RX ISR hunts radar headers F4/FD,
 * pin table at 0x08005EA8 = USART0+USART1 on GPIOA AF1). */

/* Radar link: USART0 PA9 TX → radar RX, PA10 RX ← radar TX */
#define RADAR_USART         USART0_BASE
#define RADAR_IRQn          USART0_IRQn
#define RADAR_IRQ_HANDLER   USART0_IRQHandler
#define RADAR_TX_PORT       GPIOA_BASE
#define RADAR_TX_PIN        9
#define RADAR_RX_PORT       GPIOA_BASE
#define RADAR_RX_PIN        10
#define RADAR_AF            1u

/* Tuya module link (ZT3L): USART1 PA2 TX, PA3 RX */
#define TUYA_USART          USART1_BASE
#define TUYA_IRQn           USART1_IRQn
#define TUYA_IRQ_HANDLER    USART1_IRQHandler
#define TUYA_TX_PORT        GPIOA_BASE
#define TUYA_TX_PIN         2
#define TUYA_RX_PORT        GPIOA_BASE
#define TUYA_RX_PIN         3
#define TUYA_AF             1u

/* U6: light sensor. Stock sets PA5 to analog mode (only analog pin) → ADC_IN5. */
#define ILLUM_PORT          GPIOA_BASE
#define ILLUM_PIN           5
#define ILLUM_ADC_CHANNEL   5u
#define ILLUM_OVERSAMPLE    8u

/* PA7: stock sets it push-pull output HIGH ~100 ms after boot and never clears it
 * (only GPIOA_BOP write in the dump, 0x080024A6). Likely radar power/enable; mirror it. */
#define AUX_EN_PORT         GPIOA_BASE
#define AUX_EN_PIN          7
#define AUX_EN_DELAY_MS     100u

/* Status LED PA0 (active high), buttons PA1 / PB1 (input, pull-down, active high),
 * PWM LEDs PA4 = TIMER13 CH0 (AF4), PA6 = TIMER2 CH0 (AF1). From the stock dump (see ui.c). */
#define LED_PORT            GPIOA_BASE
#define LED_PIN             0
#define BTN0_PORT           GPIOA_BASE
#define BTN0_PIN            1
#define BTN1_PORT           GPIOB_BASE
#define BTN1_PIN            1
#define PWM0_PORT           GPIOA_BASE
#define PWM0_PIN            4
#define PWM0_AF             4u
#define PWM0_TIMER          TIMER13_BASE
#define PWM1_PORT           GPIOA_BASE
#define PWM1_PIN            6
#define PWM1_AF             1u
#define PWM1_TIMER          TIMER2_BASE
#define PWM_TIMER_HZ        1000000u    /* 1 MHz tick, period 1000 → 1 kHz PWM */
#define PWM_PERIOD          1000u

/* Settings page: last 1 KB page of the 64 KB flash (linker keeps it out of .text). */
#define SETTINGS_PAGE_ADDR  0x0800FC00u

/* FWDGT: IRC40K / 64 = 625 Hz, reload 1250 → ~2 s timeout. */
#define FWDGT_PSC_DIV64     4u
#define FWDGT_RELOAD        1250u

/* DBG_CTL0 (0x40015804) bit 8 FWDGT_HOLD: freeze the watchdog while a debugger halts the core. */
#define DBG_CTL0            REG32(0x40015804u)
#define DBG_CTL0_FWDGT_HOLD (1u << 8)

#endif
