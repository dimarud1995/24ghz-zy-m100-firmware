/* GD32E230F8 board layer: clocks, UARTs (IRQ + ring buffers), ADC, flash page, watchdog,
 * and the main loop. Implements firmware/src/hal.h. Nothing in here blocks on a UART. */
#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "board.h"
#include "config.h"
#include "hal.h"

/* ------------------------------------------------------------------ ring buffers */

typedef struct {
    volatile uint16_t head, tail;   /* head written by producer, tail by consumer */
    uint16_t          mask;
    uint8_t          *buf;
} ring_t;

static bool ring_put(ring_t *r, uint8_t b)
{
    uint16_t h = r->head, n = (uint16_t)((h + 1) & r->mask);
    if (n == r->tail) return false;
    r->buf[h] = b;
    r->head = n;
    return true;
}

static bool ring_get(ring_t *r, uint8_t *b)
{
    uint16_t t = r->tail;
    if (t == r->head) return false;
    *b = r->buf[t];
    r->tail = (uint16_t)((t + 1) & r->mask);
    return true;
}

static uint8_t radar_rx_buf[256], radar_tx_buf[64], tuya_rx_buf[256], tuya_tx_buf[256];
static ring_t radar_rx = {0, 0, sizeof radar_rx_buf - 1, radar_rx_buf};
static ring_t radar_tx = {0, 0, sizeof radar_tx_buf - 1, radar_tx_buf};
static ring_t tuya_rx  = {0, 0, sizeof tuya_rx_buf - 1, tuya_rx_buf};
static ring_t tuya_tx  = {0, 0, sizeof tuya_tx_buf - 1, tuya_tx_buf};

static volatile uint32_t ms_ticks;
volatile uint32_t rx_dropped;   /* visible in debugger */

/* ------------------------------------------------------------------ clocks */

static void clock_init(void)
{
    RCU_CTL0 |= RCU_CTL0_IRC8MEN;
    while (!(RCU_CTL0 & RCU_CTL0_IRC8MSTB)) {}

    FMC_WS = (FMC_WS & ~FMC_WS_WSCNT_MASK) | FLASH_WAIT_STATES;

    /* PLL source IRC8M/2, ×12 → 48 MHz; AHB = APB1 = APB2 = /1 */
    RCU_CFG0 &= ~(RCU_CFG0_PLLSEL | RCU_CFG0_PLLMF_MASK);
    RCU_CFG0 |= RCU_CFG0_PLLMF(PLL_MULT_CODE);
    RCU_CTL0 |= RCU_CTL0_PLLEN;
    while (!(RCU_CTL0 & RCU_CTL0_PLLSTB)) {}
    RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_SCS_MASK) | RCU_CFG0_SCS_PLL;
    while ((RCU_CFG0 & RCU_CFG0_SCSS_MASK) != RCU_CFG0_SCSS_PLL) {}

    SYST_RVR = CORE_CLOCK_HZ / 1000u - 1u;
    SYST_CVR = 0;
    SYST_CSR = 7;   /* core clock, interrupt, enable */
}

void SysTick_Handler(void) { ms_ticks++; }

/* ------------------------------------------------------------------ gpio / usart */

static void gpio_af(uint32_t port, unsigned pin, uint32_t af, bool pullup)
{
    GPIO_CTL(port) = (GPIO_CTL(port) & ~(3u << (pin * 2))) | (2u << (pin * 2));
    GPIO_OSPD(port) |= 3u << (pin * 2);
    GPIO_PUD(port) = (GPIO_PUD(port) & ~(3u << (pin * 2))) | ((pullup ? 1u : 0u) << (pin * 2));
    if (pin < 8) GPIO_AFSEL0(port) = (GPIO_AFSEL0(port) & ~(0xFu << (pin * 4))) | (af << (pin * 4));
    else         GPIO_AFSEL1(port) = (GPIO_AFSEL1(port) & ~(0xFu << ((pin - 8) * 4))) | (af << ((pin - 8) * 4));
}

static void usart_init(uint32_t u, uint32_t baud, int irqn)
{
    USART_CTL0(u) = 0;
    USART_BAUD(u) = (CORE_CLOCK_HZ + baud / 2u) / baud;   /* 16× oversampling */
    USART_CTL0(u) = USART_CTL0_TEN | USART_CTL0_REN | USART_CTL0_RBNEIE | USART_CTL0_UEN;
    NVIC_ISER0 = 1u << irqn;
}

static void usart_isr(uint32_t u, ring_t *rx, ring_t *tx)
{
    uint32_t st = USART_STAT(u);
    if (st & (USART_STAT_ORERR | USART_STAT_FERR | USART_STAT_NERR | USART_STAT_PERR))
        USART_INTC(u) = USART_INTC_ERRS;
    if (st & USART_STAT_RBNE) {
        uint8_t b = (uint8_t)USART_RDATA(u);
        if (!ring_put(rx, b)) rx_dropped++;
    }
    if ((USART_CTL0(u) & USART_CTL0_TBEIE) && (st & USART_STAT_TBE)) {
        uint8_t b;
        if (ring_get(tx, &b)) USART_TDATA(u) = b;
        else USART_CTL0(u) &= ~USART_CTL0_TBEIE;
    }
}

void RADAR_IRQ_HANDLER(void) { usart_isr(RADAR_USART, &radar_rx, &radar_tx); }
void TUYA_IRQ_HANDLER(void)  { usart_isr(TUYA_USART, &tuya_rx, &tuya_tx); }

static void uart_write(uint32_t u, ring_t *tx, const uint8_t *d, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++)
        if (!ring_put(tx, d[i])) break;          /* drop on overflow, never block */
    USART_CTL0(u) |= USART_CTL0_TBEIE;
}

void hal_radar_write(const uint8_t *d, uint16_t n) { uart_write(RADAR_USART, &radar_tx, d, n); }
void hal_tuya_write(const uint8_t *d, uint16_t n)  { uart_write(TUYA_USART, &tuya_tx, d, n); }

/* ------------------------------------------------------------------ adc */

static void adc_init(void)
{
    RCU_CFG2 |= RCU_CFG2_ADCSEL;
    RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_ADCPSC_MASK) | RCU_CFG0_ADCPSC_DIV4;   /* 12 MHz */
    RCU_APB2EN |= RCU_APB2EN_ADCEN;

    GPIO_CTL(ILLUM_PORT) |= 3u << (ILLUM_PIN * 2);                           /* analog */

    ADC_SAMPT1 = (ADC_SAMPT1 & ~(7u << (ILLUM_ADC_CHANNEL * 3))) | (7u << (ILLUM_ADC_CHANNEL * 3)); /* 239.5 cyc */
    ADC_RSQ0 &= ~(0xFu << 20);                                               /* 1 conversion */
    ADC_RSQ2 = ILLUM_ADC_CHANNEL;
    ADC_CTL1 = ADC_CTL1_ETSRC_SW | ADC_CTL1_ETERC;
    ADC_CTL1 |= ADC_CTL1_ADCON;
    for (volatile int i = 0; i < 1000; i++) {}
    ADC_CTL1 |= ADC_CTL1_RSTCLB;
    while (ADC_CTL1 & ADC_CTL1_RSTCLB) {}
    ADC_CTL1 |= ADC_CTL1_CLB;
    while (ADC_CTL1 & ADC_CTL1_CLB) {}
}

uint16_t hal_illuminance_raw(void)
{
    uint32_t sum = 0;
    for (unsigned i = 0; i < ILLUM_OVERSAMPLE; i++) {
        ADC_STAT = 0;
        ADC_CTL1 |= ADC_CTL1_SWRCST;
        uint32_t guard = 100000;
        while (!(ADC_STAT & ADC_STAT_EOC) && --guard) {}
        sum += ADC_RDATA & 0xFFFu;
    }
    return (uint16_t)(sum / ILLUM_OVERSAMPLE);
}

/* ------------------------------------------------------------------ led / buttons / pwm */

static void gpio_mode(uint32_t port, unsigned pin, uint32_t mode, uint32_t pud)
{
    GPIO_PUD(port) = (GPIO_PUD(port) & ~(3u << (pin * 2))) | (pud << (pin * 2));
    GPIO_CTL(port) = (GPIO_CTL(port) & ~(3u << (pin * 2))) | (mode << (pin * 2));
}

static void pwm_timer_init(uint32_t t)
{
    TIMER_CTL0(t) = 0;
    TIMER_PSC(t) = CORE_CLOCK_HZ / PWM_TIMER_HZ - 1u;
    TIMER_CAR(t) = PWM_PERIOD - 1u;
    TIMER_CH0CV(t) = 0;
    TIMER_CHCTL0(t) = TIMER_CH0_PWM0 | TIMER_CH0COMSEN;
    TIMER_CHCTL2(t) = TIMER_CHCTL2_CH0EN;
    TIMER_SWEVG(t) = TIMER_SWEVG_UPG;
    TIMER_CTL0(t) = TIMER_CTL0_ARSE | TIMER_CTL0_CEN;
}

static void ui_hw_init(void)
{
    RCU_APB1EN |= RCU_APB1EN_TIMER2EN | RCU_APB1EN_TIMER13EN;
    GPIO_BC(LED_PORT) = 1u << LED_PIN;                              /* off before output */
    GPIO_OMODE(LED_PORT) &= ~(1u << LED_PIN);
    gpio_mode(LED_PORT, LED_PIN, 1u, 0u);
    gpio_mode(BTN0_PORT, BTN0_PIN, 0u, 2u);                         /* input, pull-down */
    gpio_mode(BTN1_PORT, BTN1_PIN, 0u, 2u);
    pwm_timer_init(PWM0_TIMER);
    pwm_timer_init(PWM1_TIMER);
    gpio_af(PWM0_PORT, PWM0_PIN, PWM0_AF, false);
    gpio_af(PWM1_PORT, PWM1_PIN, PWM1_AF, false);
}

void hal_status_led(bool on)
{
    if (on) GPIO_BOP(LED_PORT) = 1u << LED_PIN;
    else    GPIO_BC(LED_PORT) = 1u << LED_PIN;
}

void hal_pwm(uint8_t ch, uint16_t duty)
{
    if (duty > PWM_PERIOD - 1u) duty = PWM_PERIOD - 1u;
    TIMER_CH0CV(ch ? PWM1_TIMER : PWM0_TIMER) = duty;
}

uint8_t hal_buttons(void)
{
    return (uint8_t)(((GPIO_ISTAT(BTN0_PORT) >> BTN0_PIN) & 1u) |
                     (((GPIO_ISTAT(BTN1_PORT) >> BTN1_PIN) & 1u) << 1));
}

/* ------------------------------------------------------------------ settings flash page */

bool hal_settings_load(uint8_t *buf, uint16_t len)
{
    const uint8_t *src = (const uint8_t *)SETTINGS_PAGE_ADDR;
    for (uint16_t i = 0; i < len; i++) buf[i] = src[i];
    return true;    /* validity is decided by settings_deserialize (magic + CRC) */
}

static bool fmc_wait(void)
{
    while (FMC_STAT & FMC_STAT_BUSY) {}
    bool ok = !(FMC_STAT & (FMC_STAT_PGERR | FMC_STAT_WPERR));
    FMC_STAT = FMC_STAT_ENDF | FMC_STAT_PGERR | FMC_STAT_WPERR;
    return ok;
}

bool hal_settings_store(const uint8_t *buf, uint16_t len)
{
    if (len % 4 || len > 1024) return false;
    FMC_KEY = FMC_UNLOCK_KEY0;
    FMC_KEY = FMC_UNLOCK_KEY1;

    FMC_CTL |= FMC_CTL_PER;
    FMC_ADDR = SETTINGS_PAGE_ADDR;
    FMC_CTL |= FMC_CTL_START;
    bool ok = fmc_wait();
    FMC_CTL &= ~FMC_CTL_PER;

    for (uint16_t i = 0; ok && i < len; i += 4) {
        uint32_t w = (uint32_t)buf[i] | (uint32_t)buf[i + 1] << 8 | (uint32_t)buf[i + 2] << 16 |
                     (uint32_t)buf[i + 3] << 24;
        FMC_CTL |= FMC_CTL_PG;
        REG32(SETTINGS_PAGE_ADDR + i) = w;
        ok = fmc_wait();
        FMC_CTL &= ~FMC_CTL_PG;
    }
    FMC_CTL |= FMC_CTL_LK;
    return ok;
}

/* ------------------------------------------------------------------ watchdog */

static void watchdog_init(void)
{
    DBG_CTL0 |= DBG_CTL0_FWDGT_HOLD;   /* SWD halt/flash never trips the watchdog */
    FWDGT_CTL = 0xCCCC;     /* start (also starts IRC40K) */
    FWDGT_CTL = 0x5555;     /* unlock PSC/RLD */
    FWDGT_PSC = FWDGT_PSC_DIV64;
    FWDGT_RLD = FWDGT_RELOAD;
    while (FWDGT_STAT & 3u) {}
    FWDGT_CTL = 0xAAAA;
}

static void watchdog_kick(void) { FWDGT_CTL = 0xAAAA; }

/* ------------------------------------------------------------------ main */

static app_t app;

int main(void)
{
    clock_init();
    watchdog_init();

    RCU_AHBEN  |= RCU_AHBEN_PAEN | RCU_AHBEN_PBEN;
    RCU_APB2EN |= RCU_APB2EN_USART0EN;
    RCU_APB1EN |= RCU_APB1EN_USART1EN;

    /* Same order as stock: wait 100 ms, then drive PA7 high (see board.h). */
    while (ms_ticks < AUX_EN_DELAY_MS) watchdog_kick();
    GPIO_BOP(AUX_EN_PORT) = 1u << AUX_EN_PIN;                       /* level first, no glitch */
    GPIO_OMODE(AUX_EN_PORT) &= ~(1u << AUX_EN_PIN);                 /* push-pull */
    GPIO_CTL(AUX_EN_PORT) = (GPIO_CTL(AUX_EN_PORT) & ~(3u << (AUX_EN_PIN * 2))) | (1u << (AUX_EN_PIN * 2));

    gpio_af(TUYA_TX_PORT, TUYA_TX_PIN, TUYA_AF, false);
    gpio_af(TUYA_RX_PORT, TUYA_RX_PIN, TUYA_AF, true);
    gpio_af(RADAR_TX_PORT, RADAR_TX_PIN, RADAR_AF, false);
    gpio_af(RADAR_RX_PORT, RADAR_RX_PIN, RADAR_AF, true);
    usart_init(TUYA_USART, TUYA_BAUD, TUYA_IRQn);
    usart_init(RADAR_USART, RADAR_BAUD, RADAR_IRQn);
    adc_init();
    ui_hw_init();

    app_init(&app, ms_ticks);

    for (;;) {
        uint32_t now = ms_ticks;
        uint8_t b;
        for (int i = 0; i < 64 && ring_get(&radar_rx, &b); i++) app_radar_byte(&app, b, now);
        for (int i = 0; i < 64 && ring_get(&tuya_rx, &b); i++) app_tuya_byte(&app, b, now);
        app_poll(&app, now);
        watchdog_kick();
    }
}
