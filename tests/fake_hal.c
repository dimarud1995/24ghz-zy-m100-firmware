#include "fake_hal.h"

#include <string.h>

#include "hal.h"

fake_hal_t fh;

void fake_hal_reset(void) { memset(&fh, 0, sizeof fh); }
void fake_clear_tx(void) { fh.radar_tx_len = 0; fh.tuya_tx_len = 0; }

void hal_radar_write(const uint8_t *d, uint16_t n)
{
    if (fh.radar_tx_len + n > sizeof fh.radar_tx) return;
    memcpy(&fh.radar_tx[fh.radar_tx_len], d, n);
    fh.radar_tx_len += n;
}

void hal_tuya_write(const uint8_t *d, uint16_t n)
{
    if (fh.tuya_tx_len + n > sizeof fh.tuya_tx) return;
    memcpy(&fh.tuya_tx[fh.tuya_tx_len], d, n);
    fh.tuya_tx_len += n;
}

uint16_t hal_illuminance_raw(void) { return fh.illum_raw; }

bool hal_settings_load(uint8_t *buf, uint16_t len)
{
    if (!fh.flash_valid || len != SETTINGS_BLOB_LEN) return false;
    memcpy(buf, fh.flash, len);
    return true;
}

bool hal_settings_store(const uint8_t *buf, uint16_t len)
{
    if (len != SETTINGS_BLOB_LEN) return false;
    memcpy(fh.flash, buf, len);
    fh.flash_valid = true;
    fh.flash_writes++;
    return true;
}

void hal_status_led(bool on) { fh.status_led = on; fh.status_led_writes++; }
void hal_pwm(uint8_t ch, uint16_t duty) { if (ch < 2) fh.pwm[ch] = duty; }
uint8_t hal_buttons(void) { return fh.buttons; }
