/* Stock "UI" mirror: status LED (PA0), two buttons (PA1, PB1), two PWM LED channels (PA4, PA6)
 * and the DP 1/2 switch flags. Behaviour and timings copied from the stock dump (see ui.c). */
#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>

enum { UI_BLINK_OFF = 0, UI_BLINK_COUNTED, UI_BLINK_FOREVER };

/* ui_poll events */
enum { UI_EV_PAIR = 1u << 0,    /* long press released: ask the module to pair (cmd 0x03) */
       UI_EV_SW0  = 1u << 1,    /* short press on button 0 toggled DP 1 */
       UI_EV_SW1  = 1u << 2 };  /* short press on button 1 toggled DP 2 */

typedef struct {
    /* status LED */
    bool     led;
    uint8_t  blink;          /* UI_BLINK_* */
    uint8_t  toggles_left;   /* UI_BLINK_COUNTED */
    uint32_t t_toggle;
    uint32_t blink_since;

    /* buttons, sampled every UI_BTN_SAMPLE_MS */
    uint32_t t_btn;
    uint8_t  btn_prev;       /* bit i = button i level at the previous sample */
    uint16_t btn_hold[2];    /* samples held */

    /* PWM LEDs, duty 0..UI_PWM_MAX */
    uint16_t pwm_target[2];
    uint16_t pwm_cur[2];
    uint32_t t_fade;

    bool     sw[2];          /* DP 1 / DP 2 */
} ui_t;

void    ui_init(ui_t *u, uint32_t now);           /* boot flash: LED on, off after 250 ms */
void    ui_blink_forever(ui_t *u, uint32_t now);  /* pairing indication, stops after 180 s */
void    ui_blink_stop(ui_t *u);
void    ui_set_pwm(ui_t *u, uint8_t ch, int32_t v); /* fades to v (clamped 0..999) */
uint8_t ui_poll(ui_t *u, uint32_t now);           /* returns UI_EV_* */

#endif
