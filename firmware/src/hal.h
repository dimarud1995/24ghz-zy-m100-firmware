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

/* Persistent settings page. load returns false if nothing readable. */
bool     hal_settings_load(uint8_t *buf, uint16_t len);
bool     hal_settings_store(const uint8_t *buf, uint16_t len);

#endif
