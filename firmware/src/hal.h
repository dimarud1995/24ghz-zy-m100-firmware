/* Hardware boundary. The core (app/radar/tuya/filter/settings) only calls these; the board
 * layer (firmware/board/) implements them on the GD32, tests/ fakes them on the host. */
#ifndef HAL_H
#define HAL_H

#include <stdbool.h>
#include <stdint.h>

/* Non-blocking: queue bytes for transmission (drops on overflow, never waits). */
void     hal_radar_write(const uint8_t *d, uint16_t n);
void     hal_tuya_write(const uint8_t *d, uint16_t n);

/* Raw light-sensor ADC reading (12-bit). */
uint16_t hal_illuminance_raw(void);

/* Status LED (PA0), on = high. */
void     hal_status_led(bool on);
/* PWM LED channel 0 = PA4, 1 = PA6; duty 0..999 (= high time in 1/1000). */
void     hal_pwm(uint8_t ch, uint16_t duty);
/* Button levels: bit 0 = PA1, bit 1 = PB1; 1 = pressed (active high). */
uint8_t  hal_buttons(void);

/* Persistent settings page. load returns false if nothing readable. */
bool     hal_settings_load(uint8_t *buf, uint16_t len);
bool     hal_settings_store(const uint8_t *buf, uint16_t len);

#endif
