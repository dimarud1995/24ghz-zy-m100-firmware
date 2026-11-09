#include "tuya.h"

void tuya_parser_init(tuya_parser_t *p)
{
    uint8_t *raw = (uint8_t *)p;
    for (unsigned i = 0; i < sizeof(*p); i++) raw[i] = 0;
}

uint8_t tuya_checksum(const uint8_t *d, uint16_t n)
{
    uint8_t s = 0;
    for (uint16_t i = 0; i < n; i++) s = (uint8_t)(s + d[i]);
    return s;
}

/* After a bad frame, re-scan the buffered bytes for the next 55 AA so a header hidden
 * inside garbage is not lost. */
static void rescan(tuya_parser_t *p)
{
    uint16_t i;
    for (i = 1; i < p->pos; i++) {
        if (p->buf[i] == 0x55 && (i + 1 == p->pos || p->buf[i + 1] == 0xAA)) break;
    }
    uint16_t n = (uint16_t)(p->pos - i);
    for (uint16_t k = 0; k < n; k++) p->buf[k] = p->buf[i + k];
    p->pos = n;
    p->need = 0;
}

bool tuya_parser_feed(tuya_parser_t *p, uint8_t b, tuya_frame_t *out)
{
    p->buf[p->pos++] = b;

    for (;;) {
        if (p->pos >= 1 && p->buf[0] != 0x55) { rescan(p); if (p->pos == 0) return false; continue; }
        if (p->pos >= 2 && p->buf[1] != 0xAA) { rescan(p); continue; }
        if (p->need == 0 && p->pos >= 8) {
            uint16_t len = (uint16_t)((p->buf[6] << 8) | p->buf[7]);
            if (len > TUYA_RX_MAX - TUYA_FRAME_OVERHEAD) { p->frames_bad++; rescan(p); continue; }
            p->need = (uint16_t)(len + TUYA_FRAME_OVERHEAD);
        }
        break;
    }

    if (p->need == 0 || p->pos < p->need) return false;

    uint16_t n = p->need;
    if (tuya_checksum(p->buf, (uint16_t)(n - 1)) != p->buf[n - 1]) {
        p->frames_bad++;
        rescan(p);
        return false;
    }
    out->ver  = p->buf[2];
    out->seq  = (uint16_t)((p->buf[3] << 8) | p->buf[4]);
    out->cmd  = p->buf[5];
    out->len  = (uint16_t)(n - TUYA_FRAME_OVERHEAD);
    out->data = &p->buf[8];
    p->frames_ok++;
    /* Frame consumed; buffer is reused on next feed (data pointer valid until then). */
    p->pos = 0;
    p->need = 0;
    return true;
}

uint16_t tuya_build_frame(uint8_t *out, uint16_t cap, uint8_t ver, uint16_t seq, uint8_t cmd,
                          const uint8_t *data, uint16_t len)
{
    uint16_t n = (uint16_t)(len + TUYA_FRAME_OVERHEAD);
    if (n > cap) return 0;
    out[0] = 0x55; out[1] = 0xAA; out[2] = ver;
    out[3] = (uint8_t)(seq >> 8); out[4] = (uint8_t)seq;
    out[5] = cmd;
    out[6] = (uint8_t)(len >> 8); out[7] = (uint8_t)len;
    for (uint16_t i = 0; i < len; i++) out[8 + i] = data[i];
    out[n - 1] = tuya_checksum(out, (uint16_t)(n - 1));
    return n;
}

uint16_t tuya_dp_int_size(uint8_t type)
{
    return (uint16_t)(4u + ((type == TUYA_TYPE_BOOL || type == TUYA_TYPE_ENUM) ? 1u : 4u));
}

uint16_t tuya_dp_put_int(uint8_t *out, uint8_t id, uint8_t type, int32_t v)
{
    uint32_t u = (uint32_t)v;
    out[0] = id; out[1] = type; out[2] = 0;
    if (type == TUYA_TYPE_BOOL || type == TUYA_TYPE_ENUM) {
        out[3] = 1;
        out[4] = (uint8_t)(type == TUYA_TYPE_BOOL ? (v != 0) : u);
        return 5;
    }
    out[3] = 4;
    out[4] = (uint8_t)(u >> 24); out[5] = (uint8_t)(u >> 16); out[6] = (uint8_t)(u >> 8); out[7] = (uint8_t)u;
    return 8;
}

bool tuya_dp_next(const uint8_t *data, uint16_t len, uint16_t *off, tuya_dp_t *dp)
{
    uint16_t o = *off;
    if (o + 4u > len) return false;
    dp->id   = data[o];
    dp->type = data[o + 1];
    dp->len  = (uint16_t)((data[o + 2] << 8) | data[o + 3]);
    if (o + 4u + dp->len > len) return false;
    dp->val = &data[o + 4];
    *off = (uint16_t)(o + 4u + dp->len);
    return true;
}

int32_t tuya_dp_as_int(const tuya_dp_t *dp)
{
    uint32_t v = 0;
    uint16_t n = dp->len > 4 ? 4 : dp->len;
    for (uint16_t i = 0; i < n; i++) v = (v << 8) | dp->val[i];
    return (int32_t)v;
}
