/* Stock UI behaviour, reimplemented from a stock flash dump (addresses below are in that image):
 *  - status LED PA0, active high. Blink = on, then toggle every 250 ms (0x080028C0);
 *    n blinks = 2n-1 toggles, 0xFF = forever. Boot: one 250 ms flash (0x08002B78).
 *    Stop = LED off (0x08002910). Pairing blink stops after 180 s (0x080016AC).
 *  - buttons PA1 / PB1, active high, pulled down, sampled every 10 ms (0x080026A8):
 *    held 6 s → pairing blink; released after 0.1..2 s → toggle DP 1 / DP 2;
 *    released after ≥ 6 s → pairing request (cmd 0x03).
 *  - PWM LEDs: PA4 ← DP 102, PA6 ← DP 103, duty 0..999, fade ±2 every 10 ms (0x08004ADC).
 *  - DP 1 / DP 2 only flip flags in RAM here: stock also writes PA13 / PA14, which are the
 *    SWD pins and stay in debug mode, so that write never reaches a pin. */
#include "ui.h"

#include "config.h"
#include "hal.h"

static void led(ui_t *u, bool on)
{
    u->led = on;
    hal_status_led(on);
}

void ui_init(ui_t *u, uint32_t now)
{
    uint8_t *raw = (uint8_t *)u;
    for (unsigned i = 0; i < sizeof(*u); i++) raw[i] = 0;
    u->t_btn = now;
    u->t_fade = now;
    for (uint8_t ch = 0; ch < 2; ch++) hal_pwm(ch, 0);
    led(u, true);                      /* boot: 1 blink = on, one toggle after 250 ms */
    u->blink = UI_BLINK_COUNTED;
    u->toggles_left = 1;
    u->t_toggle = now;
}

void ui_blink_forever(ui_t *u, uint32_t now)
{
    led(u, true);
    u->blink = UI_BLINK_FOREVER;
    u->t_toggle = now;
    u->blink_since = now;
}

void ui_blink_stop(ui_t *u)
{
    u->blink = UI_BLINK_OFF;
    led(u, false);
}

void ui_set_pwm(ui_t *u, uint8_t ch, int32_t v)
{
    if (ch > 1) return;
    if (v < 0) v = 0;
    if (v > (int32_t)UI_PWM_MAX) v = UI_PWM_MAX;
    u->pwm_target[ch] = (uint16_t)v;
}

static void blink_poll(ui_t *u, uint32_t now)
{
    if (u->blink == UI_BLINK_FOREVER && now - u->blink_since >= UI_BLINK_TIMEOUT_MS) {
        ui_blink_stop(u);
        return;
    }
    if (u->blink == UI_BLINK_OFF || now - u->t_toggle < UI_BLINK_MS) return;
    u->t_toggle = now;
    led(u, !u->led);
    if (u->blink == UI_BLINK_COUNTED && --u->toggles_left == 0) u->blink = UI_BLINK_OFF;
}

static uint8_t buttons_poll(ui_t *u, uint32_t now)
{
    if (now - u->t_btn < UI_BTN_SAMPLE_MS) return 0;
    u->t_btn = now;
    uint8_t lv = hal_buttons(), ev = 0;
    for (uint8_t i = 0; i < 2; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if ((lv ^ u->btn_prev) & bit) continue;          /* changed: wait for a stable sample */
        if (lv & bit) {
            if (u->btn_hold[i] < 0xFFFF) u->btn_hold[i]++;
            if (u->btn_hold[i] == UI_BTN_LONG) ui_blink_forever(u, now);
            continue;
        }
        uint16_t h = u->btn_hold[i];
        if (h >= UI_BTN_SHORT_MIN && h <= UI_BTN_SHORT_MAX) {
            u->sw[i] = !u->sw[i];
            ev |= i ? UI_EV_SW1 : UI_EV_SW0;
        } else if (h >= UI_BTN_LONG) {
            ev |= UI_EV_PAIR;
        }
        u->btn_hold[i] = 0;
    }
    u->btn_prev = lv;
    return ev;
}

static void fade_poll(ui_t *u, uint32_t now)
{
    if (now - u->t_fade < UI_FADE_MS) return;
    u->t_fade = now;
    for (uint8_t ch = 0; ch < 2; ch++) {
        uint16_t c = u->pwm_cur[ch], t = u->pwm_target[ch];
        if (c > t && (unsigned)(c - t) >= UI_PWM_STEP)      c = (uint16_t)(c - UI_PWM_STEP);
        else if (t > c && (unsigned)(t - c) >= UI_PWM_STEP) c = (uint16_t)(c + UI_PWM_STEP);
        else continue;                          /* within one step: stock stops here too */
        u->pwm_cur[ch] = c;
        hal_pwm(ch, c);
    }
}

uint8_t ui_poll(ui_t *u, uint32_t now)
{
    blink_poll(u, now);
    fade_poll(u, now);
    return buttons_poll(u, now);
}
