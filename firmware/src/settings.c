#include "settings.h"
#include "config.h"

#define BLOB_MAGIC0 'Z'
#define BLOB_MAGIC1 'Y'
#define BLOB_MAGIC2 'M'
#define BLOB_VERSION 1

static const uint8_t motion_map[10]   = SENS_MOTION_MAP;
static const uint8_t presence_map[10] = SENS_PRESENCE_MAP;

static uint32_t clampu(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

void settings_defaults(settings_t *s)
{
    s->max_range_cm       = DEFAULT_MAX_RANGE_CM;
    s->presence_timeout_s = DEFAULT_PRESENCE_TIMEOUT_S;
    s->motion_sens        = DEFAULT_MOTION_SENS;
    s->presence_sens      = DEFAULT_PRESENCE_SENS;
    s->illum_thr_max      = DEFAULT_ILLUM_THR_MAX;
    s->illum_thr_min      = DEFAULT_ILLUM_THR_MIN;
}

void settings_clamp(settings_t *s)
{
    s->max_range_cm       = (uint16_t)clampu(s->max_range_cm, 150, 550);
    s->presence_timeout_s = (uint16_t)clampu(s->presence_timeout_s, 1, 1500);
    s->motion_sens        = (uint8_t)clampu(s->motion_sens, 1, 10);
    s->presence_sens      = (uint8_t)clampu(s->presence_sens, 1, 10);
}

bool settings_equal(const settings_t *a, const settings_t *b)
{
    return a->max_range_cm == b->max_range_cm && a->presence_timeout_s == b->presence_timeout_s &&
           a->motion_sens == b->motion_sens && a->presence_sens == b->presence_sens &&
           a->illum_thr_max == b->illum_thr_max && a->illum_thr_min == b->illum_thr_min;
}

uint16_t crc16_ccitt(const uint8_t *d, uint16_t n)
{
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < n; i++) {
        crc ^= (uint16_t)(d[i] << 8);
        for (int k = 0; k < 8; k++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

static uint8_t *put16(uint8_t *o, uint16_t v) { o[0] = (uint8_t)v; o[1] = (uint8_t)(v >> 8); return o + 2; }
static uint8_t *put32(uint8_t *o, uint32_t v) { o = put16(o, (uint16_t)v); return put16(o, (uint16_t)(v >> 16)); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p) { return get16(p) | ((uint32_t)get16(p + 2) << 16); }

/* Layout: magic(3) ver(1) range(2) timeout(2) msens(1) psens(1) thrmax(4) thrmin(4) pad(4) crc(2) */
void settings_serialize(const settings_t *s, uint8_t out[SETTINGS_BLOB_LEN])
{
    for (unsigned i = 0; i < SETTINGS_BLOB_LEN; i++) out[i] = 0xFF;
    uint8_t *o = out;
    *o++ = BLOB_MAGIC0; *o++ = BLOB_MAGIC1; *o++ = BLOB_MAGIC2; *o++ = BLOB_VERSION;
    o = put16(o, s->max_range_cm);
    o = put16(o, s->presence_timeout_s);
    *o++ = s->motion_sens;
    *o++ = s->presence_sens;
    o = put32(o, (uint32_t)s->illum_thr_max);
    o = put32(o, (uint32_t)s->illum_thr_min);
    put16(&out[SETTINGS_BLOB_LEN - 2], crc16_ccitt(out, SETTINGS_BLOB_LEN - 2));
}

bool settings_deserialize(settings_t *s, const uint8_t in[SETTINGS_BLOB_LEN])
{
    if (in[0] != BLOB_MAGIC0 || in[1] != BLOB_MAGIC1 || in[2] != BLOB_MAGIC2 || in[3] != BLOB_VERSION)
        return false;
    if (crc16_ccitt(in, SETTINGS_BLOB_LEN - 2) != get16(&in[SETTINGS_BLOB_LEN - 2])) return false;
    s->max_range_cm       = get16(&in[4]);
    s->presence_timeout_s = get16(&in[6]);
    s->motion_sens        = in[8];
    s->presence_sens      = in[9];
    s->illum_thr_max      = (int32_t)get32(&in[10]);
    s->illum_thr_min      = (int32_t)get32(&in[14]);
    settings_clamp(s);
    return true;
}

uint8_t settings_range_to_gate(uint16_t cm)
{
    uint32_t g = ((uint32_t)cm + RADAR_GATE_CM / 2) / RADAR_GATE_CM;   /* round(cm / 75) */
    return (uint8_t)clampu(g, RADAR_GATE_MIN, RADAR_GATE_MAX);
}

uint8_t settings_motion_to_radar(uint8_t ha)   { return motion_map[clampu(ha, 1, 10) - 1]; }
uint8_t settings_presence_to_radar(uint8_t ha) { return presence_map[clampu(ha, 1, 10) - 1]; }
