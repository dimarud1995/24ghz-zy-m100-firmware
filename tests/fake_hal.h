/* Host stand-in for firmware/src/hal.h: records everything the core writes. */
#ifndef FAKE_HAL_H
#define FAKE_HAL_H

#include <stdbool.h>
#include <stdint.h>

#include "settings.h"

typedef struct {
    uint8_t  radar_tx[4096];
    uint16_t radar_tx_len;
    uint8_t  tuya_tx[8192];
    uint16_t tuya_tx_len;
    uint16_t illum_raw;
    uint8_t  flash[SETTINGS_BLOB_LEN];
    bool     flash_valid;
    int      flash_writes;
    bool     status_led;
    int      status_led_writes;
    uint16_t pwm[2];
    uint8_t  buttons;
} fake_hal_t;

extern fake_hal_t fh;

void fake_hal_reset(void);
void fake_clear_tx(void);

#endif
