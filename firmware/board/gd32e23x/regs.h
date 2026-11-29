/* Minimal GD32E23x register map (GD32E23x User Manual). Only what board.c uses.
 * Verify against the user manual before first flash: every address/bit here is marked by
 * peripheral so it can be checked line by line. */
#ifndef REGS_H
#define REGS_H

#include <stdint.h>

#define REG32(a) (*(volatile uint32_t *)(a))

/* ---- RCU (reset & clock unit) 0x4002_1000 */
#define RCU_BASE        0x40021000u
#define RCU_CTL0        REG32(RCU_BASE + 0x00)
#define RCU_CFG0        REG32(RCU_BASE + 0x04)
#define RCU_AHBEN       REG32(RCU_BASE + 0x14)
#define RCU_APB2EN      REG32(RCU_BASE + 0x18)
#define RCU_APB1EN      REG32(RCU_BASE + 0x1C)
#define RCU_RSTSCK      REG32(RCU_BASE + 0x24)
#define RCU_CFG2        REG32(RCU_BASE + 0x30)

#define RCU_CTL0_IRC8MEN    (1u << 0)
#define RCU_CTL0_IRC8MSTB   (1u << 1)
#define RCU_CTL0_PLLEN      (1u << 24)
#define RCU_CTL0_PLLSTB     (1u << 25)
#define RCU_CFG0_SCS_MASK   (3u << 0)
#define RCU_CFG0_SCS_PLL    (2u << 0)
#define RCU_CFG0_SCSS_MASK  (3u << 2)
#define RCU_CFG0_SCSS_PLL   (2u << 2)
#define RCU_CFG0_ADCPSC_MASK (3u << 14)
#define RCU_CFG0_ADCPSC_DIV4 (1u << 14)
#define RCU_CFG0_PLLSEL     (1u << 16)          /* 0 = IRC8M/2 */
#define RCU_CFG0_PLLMF_MASK ((0xFu << 18) | (1u << 27))
#define RCU_CFG0_PLLMF(x)   (((uint32_t)(x) & 0xFu) << 18 | (((uint32_t)(x) >> 4) & 1u) << 27)
#define RCU_CFG2_ADCSEL     (1u << 8)           /* 1 = APB2 / ADCPSC */
#define RCU_RSTSCK_FWDGTRSTF (1u << 29)

#define RCU_AHBEN_PAEN      (1u << 17)
#define RCU_AHBEN_PBEN      (1u << 18)
#define RCU_APB2EN_ADCEN    (1u << 9)
#define RCU_APB2EN_USART0EN (1u << 14)
#define RCU_APB1EN_USART1EN (1u << 17)
#define RCU_APB1EN_TIMER2EN  (1u << 1)
#define RCU_APB1EN_TIMER13EN (1u << 8)

/* ---- FMC (flash) 0x4002_2000 */
#define FMC_BASE        0x40022000u
#define FMC_WS          REG32(FMC_BASE + 0x00)
#define FMC_KEY         REG32(FMC_BASE + 0x04)
#define FMC_STAT        REG32(FMC_BASE + 0x0C)
#define FMC_CTL         REG32(FMC_BASE + 0x10)
#define FMC_ADDR        REG32(FMC_BASE + 0x14)
#define FMC_WS_WSCNT_MASK   7u
#define FMC_STAT_BUSY       (1u << 0)
#define FMC_STAT_PGERR      (1u << 2)
#define FMC_STAT_WPERR      (1u << 4)
#define FMC_STAT_ENDF       (1u << 5)
#define FMC_CTL_PG          (1u << 0)
#define FMC_CTL_PER         (1u << 1)
#define FMC_CTL_START       (1u << 6)
#define FMC_CTL_LK          (1u << 7)
#define FMC_UNLOCK_KEY0     0x45670123u
#define FMC_UNLOCK_KEY1     0xCDEF89ABu

/* ---- GPIO */
#define GPIOA_BASE      0x48000000u
#define GPIOB_BASE      0x48000400u
#define GPIO_CTL(b)     REG32((b) + 0x00)     /* 2 bits/pin: 0 in, 1 out, 2 AF, 3 analog */
#define GPIO_OMODE(b)   REG32((b) + 0x04)
#define GPIO_OSPD(b)    REG32((b) + 0x08)
#define GPIO_PUD(b)     REG32((b) + 0x0C)     /* 2 bits/pin: 0 none, 1 up, 2 down */
#define GPIO_ISTAT(b)   REG32((b) + 0x10)
#define GPIO_BOP(b)     REG32((b) + 0x18)     /* write 1 to bit n: set pin n */
#define GPIO_BC(b)      REG32((b) + 0x28)     /* write 1 to bit n: clear pin n */
#define GPIO_AFSEL0(b)  REG32((b) + 0x20)     /* pins 0..7, 4 bits each */
#define GPIO_AFSEL1(b)  REG32((b) + 0x24)     /* pins 8..15 */

/* ---- USART (GD32E23x / GD32F3x0 layout) */
#define USART0_BASE     0x40013800u
#define USART1_BASE     0x40004400u
#define USART_CTL0(b)   REG32((b) + 0x00)
#define USART_CTL1(b)   REG32((b) + 0x04)
#define USART_CTL2(b)   REG32((b) + 0x08)
#define USART_BAUD(b)   REG32((b) + 0x0C)
#define USART_STAT(b)   REG32((b) + 0x1C)
#define USART_INTC(b)   REG32((b) + 0x20)
#define USART_RDATA(b)  REG32((b) + 0x24)
#define USART_TDATA(b)  REG32((b) + 0x28)
#define USART_CTL0_UEN      (1u << 0)
#define USART_CTL0_REN      (1u << 2)
#define USART_CTL0_TEN      (1u << 3)
#define USART_CTL0_RBNEIE   (1u << 5)
#define USART_CTL0_TBEIE    (1u << 7)
#define USART_CTL2_OVRD     (1u << 12)          /* overrun detection disable */
#define USART_STAT_PERR     (1u << 0)
#define USART_STAT_FERR     (1u << 1)
#define USART_STAT_NERR     (1u << 2)
#define USART_STAT_ORERR    (1u << 3)
#define USART_STAT_RBNE     (1u << 5)
#define USART_STAT_TBE      (1u << 7)
#define USART_INTC_ERRS     0x0Fu               /* PEC | FEC | NEC | OREC */

/* ---- ADC 0x4001_2400 */
#define ADC_BASE        0x40012400u
#define ADC_STAT        REG32(ADC_BASE + 0x00)
#define ADC_CTL0        REG32(ADC_BASE + 0x04)
#define ADC_CTL1        REG32(ADC_BASE + 0x08)
#define ADC_SAMPT1      REG32(ADC_BASE + 0x10)  /* channels 0..9, 3 bits each */
#define ADC_RSQ0        REG32(ADC_BASE + 0x2C)
#define ADC_RSQ2        REG32(ADC_BASE + 0x34)
#define ADC_RDATA       REG32(ADC_BASE + 0x4C)
#define ADC_STAT_EOC        (1u << 1)
#define ADC_CTL1_ADCON      (1u << 0)
#define ADC_CTL1_CLB        (1u << 2)
#define ADC_CTL1_RSTCLB     (1u << 3)
#define ADC_CTL1_ETSRC_SW   (7u << 17)
#define ADC_CTL1_ETERC      (1u << 20)
#define ADC_CTL1_SWRCST     (1u << 22)

/* ---- General timers (TIMER2 0x4000_0400, TIMER13 0x4000_2000): only CH0 PWM is used */
#define TIMER2_BASE     0x40000400u
#define TIMER13_BASE    0x40002000u
#define TIMER_CTL0(b)   REG32((b) + 0x00)
#define TIMER_SWEVG(b)  REG32((b) + 0x14)
#define TIMER_CHCTL0(b) REG32((b) + 0x18)
#define TIMER_CHCTL2(b) REG32((b) + 0x20)
#define TIMER_PSC(b)    REG32((b) + 0x28)
#define TIMER_CAR(b)    REG32((b) + 0x2C)
#define TIMER_CH0CV(b)  REG32((b) + 0x34)
#define TIMER_CTL0_CEN      (1u << 0)
#define TIMER_CTL0_ARSE     (1u << 7)
#define TIMER_SWEVG_UPG     (1u << 0)
#define TIMER_CH0COMSEN     (1u << 3)           /* CH0CV shadow */
#define TIMER_CH0_PWM0      (6u << 4)           /* high while CNT < CH0CV */
#define TIMER_CHCTL2_CH0EN  (1u << 0)

/* ---- FWDGT (free watchdog, IRC40K) 0x4000_3000 */
#define FWDGT_BASE      0x40003000u
#define FWDGT_CTL       REG32(FWDGT_BASE + 0x00)
#define FWDGT_PSC       REG32(FWDGT_BASE + 0x04)
#define FWDGT_RLD       REG32(FWDGT_BASE + 0x08)
#define FWDGT_STAT      REG32(FWDGT_BASE + 0x0C)

/* ---- Cortex-M23 core */
#define SYST_CSR        REG32(0xE000E010u)
#define SYST_RVR        REG32(0xE000E014u)
#define SYST_CVR        REG32(0xE000E018u)
#define NVIC_ISER0      REG32(0xE000E100u)

/* IRQ numbers (vector index - 16) */
#define USART0_IRQn     27
#define USART1_IRQn     28

#endif
