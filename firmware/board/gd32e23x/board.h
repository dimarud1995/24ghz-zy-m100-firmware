/* Board wiring of ZY-M100-V1.4-24G around U3 (GD32E230F8P6, TSSOP20).
 * Everything tagged U5/U6 is a GUESS until the continuity test (phase 2) confirms it.
 * TSSOP20 pins: 6 PA0 · 7 PA1 · 8 PA2 · 9 PA3 · 10 PA4 · 11 PA5 · 12 PA6 · 13 PA7 · 14 PB1 ·
 *               17 PA9 · 18 PA10 · 19 PA13 SWDIO · 20 PA14 SWCLK */
#ifndef BOARD_H
#define BOARD_H

#include "regs.h"

#define CORE_CLOCK_HZ       48000000u   /* IRC8M/2 × 12 */
#define PLL_MULT_CODE       10u         /* PLLMF code for ×12 (code = mult - 2) */
#define FLASH_WAIT_STATES   1u          /* 24 < f ≤ 48 MHz */

/* U5: Tuya module link (ZT3L pin 15 RXD / 16 TXD) */
#define TUYA_USART          USART0_BASE
#define TUYA_IRQn           USART0_IRQn
#define TUYA_TX_PORT        GPIOA_BASE
#define TUYA_TX_PIN         9
#define TUYA_RX_PORT        GPIOA_BASE
#define TUYA_RX_PIN         10
#define TUYA_AF             1u

/* U5: radar link (J1 pin 5 O_T2 = radar TX → our RX, J1 pin 4 RX ← our TX) */
#define RADAR_USART         USART1_BASE
#define RADAR_IRQn          USART1_IRQn
#define RADAR_TX_PORT       GPIOA_BASE
#define RADAR_TX_PIN        2
#define RADAR_RX_PORT       GPIOA_BASE
#define RADAR_RX_PIN        3
#define RADAR_AF            1u

/* U6: light sensor on an ADC input (PA0..PA7 = ADC_IN0..7) */
#define ILLUM_PORT          GPIOA_BASE
#define ILLUM_PIN           4
#define ILLUM_ADC_CHANNEL   4u
#define ILLUM_OVERSAMPLE    8u

/* Settings page: last 1 KB page of the 64 KB flash (linker keeps it out of .text). */
#define SETTINGS_PAGE_ADDR  0x0800FC00u

/* FWDGT: IRC40K / 64 = 625 Hz, reload 1250 → ~2 s timeout. */
#define FWDGT_PSC_DIV64     4u
#define FWDGT_RELOAD        1250u

#endif
