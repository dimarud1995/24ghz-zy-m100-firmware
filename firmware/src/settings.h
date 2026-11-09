/* User settings (written from HA), their radar translation and flash blob format. */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t max_range_cm;        /* 150..550, HA step 1 m */
    uint16_t presence_timeout_s;  /* 1..1500 */
    uint8_t  motion_sens;         /* 1..10 */
    uint8_t  presence_sens;       /* 1..10 */
    int32_t  illum_thr_max;       /* stored + reported only */
    int32_t  illum_thr_min;
} settings_t;

#define SETTINGS_BLOB_LEN 24u     /* multiple of 4 for word programming */

void     settings_defaults(settings_t *s);
void     settings_clamp(settings_t *s);
bool     settings_equal(const settings_t *a, const settings_t *b);
void     settings_serialize(const settings_t *s, uint8_t out[SETTINGS_BLOB_LEN]);
bool     settings_deserialize(settings_t *s, const uint8_t in[SETTINGS_BLOB_LEN]);

uint8_t  settings_range_to_gate(uint16_t cm);
uint8_t  settings_motion_to_radar(uint8_t ha);
uint8_t  settings_presence_to_radar(uint8_t ha);
uint16_t crc16_ccitt(const uint8_t *d, uint16_t n);

#endif
