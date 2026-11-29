/* ui.c: status LED, buttons, PWM fade — timings from the stock dump. */
#include "config.h"
#include "fake_hal.h"
#include "minitest.h"
#include "ui.h"

static ui_t U;
static uint32_t T;
static uint8_t EV;

static void run_ms(uint32_t ms)
{
    for (uint32_t e = 0; e < ms; e += 10) { T += 10; EV |= ui_poll(&U, T); }
}

static void start(void)
{
    fake_hal_reset();
    T = 5000; EV = 0;
    ui_init(&U, T);
}

static void test_boot_flash(void)
{
    start();
    CHECK(fh.status_led);
    run_ms(240);
    CHECK(fh.status_led);
    run_ms(20);
    CHECK(!fh.status_led);
    run_ms(2000);
    CHECK(!fh.status_led);
    CHECK_EQ(U.blink, UI_BLINK_OFF);
}

static void test_blink_forever_times_out(void)
{
    start();
    run_ms(300);
    ui_blink_forever(&U, T);
    int toggles = fh.status_led_writes;
    run_ms(10000);
    CHECK_EQ(fh.status_led_writes - toggles, 40);        /* 250 ms period */
    run_ms(UI_BLINK_TIMEOUT_MS);
    CHECK_EQ(U.blink, UI_BLINK_OFF);
    CHECK(!fh.status_led);
}

static void test_short_press_toggles_switch(void)
{
    start();
    fh.buttons = 1;  run_ms(500);  fh.buttons = 0; run_ms(50);
    CHECK_EQ(EV, UI_EV_SW0);
    CHECK(U.sw[0]); CHECK(!U.sw[1]);
    EV = 0;
    fh.buttons = 2;  run_ms(500);  fh.buttons = 0; run_ms(50);
    CHECK_EQ(EV, UI_EV_SW1);
    CHECK(U.sw[1]);
    EV = 0;
    fh.buttons = 1;  run_ms(50);   fh.buttons = 0; run_ms(50);   /* < 0.1 s: bounce, ignored */
    CHECK_EQ(EV, 0);
    fh.buttons = 1;  run_ms(3000); fh.buttons = 0; run_ms(50);   /* 2..6 s: nothing */
    CHECK_EQ(EV, 0);
    CHECK(U.sw[0]);
}

static void test_long_press_pairs(void)
{
    start();
    run_ms(300);
    fh.buttons = 1;
    run_ms(5900);
    CHECK_EQ(U.blink, UI_BLINK_OFF);
    run_ms(200);
    CHECK_EQ(U.blink, UI_BLINK_FOREVER);                  /* blink starts while still held */
    CHECK_EQ(EV, 0);
    fh.buttons = 0; run_ms(50);
    CHECK_EQ(EV, UI_EV_PAIR);                             /* pairing request on release */
    CHECK(!U.sw[0]);
}

static void test_pwm_fade(void)
{
    start();
    CHECK_EQ(fh.pwm[0], 0); CHECK_EQ(fh.pwm[1], 0);
    ui_set_pwm(&U, 0, 5000);                              /* clamped like stock */
    ui_set_pwm(&U, 1, 100);
    run_ms(500);                                          /* 50 steps of 2 */
    CHECK_EQ(fh.pwm[0], 100);
    CHECK_EQ(fh.pwm[1], 100);
    run_ms(6000);
    CHECK_EQ(fh.pwm[0], 998);                             /* stops within one step of 999 */
    ui_set_pwm(&U, 0, -5);
    run_ms(6000);
    CHECK_EQ(fh.pwm[0], 0);
}

void test_ui(void)
{
    RUN(test_boot_flash);
    RUN(test_blink_forever_times_out);
    RUN(test_short_press_toggles_switch);
    RUN(test_long_press_pairs);
    RUN(test_pwm_fade);
}
