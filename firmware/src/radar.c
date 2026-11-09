#include "radar.h"

#define HDR_DATA 0xF1F2F3F4u   /* bytes F4 F3 F2 F1 seen in order, shifted in from the top */
#define HDR_CMD  0xFAFBFCFDu   /* bytes FD FC FB FA */

static const uint8_t FTR_DATA[4] = {0xF8, 0xF7, 0xF6, 0xF5};
static const uint8_t FTR_CMD[4]  = {0x04, 0x03, 0x02, 0x01};

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

void radar_parser_init(radar_parser_t *p)
{
    uint8_t *raw = (uint8_t *)p;
    for (unsigned i = 0; i < sizeof(*p); i++) raw[i] = 0;
}

static void resync(radar_parser_t *p) { p->kind = 0; p->sync = 0; }

static radar_event_t finish(radar_parser_t *p)
{
    const uint8_t *d = p->buf;
    uint16_t n = p->len;

    if (p->kind == 1) {
        /* type(1) AA target(7+) 55 00 */
        if (n < 11 || (d[0] != 0x01 && d[0] != 0x02) || d[1] != 0xAA || d[n - 2] != 0x55 || d[n - 1] != 0x00)
            return RADAR_EV_NONE;
        if (d[2] < RADAR_STATE_NONE || d[2] > RADAR_STATE_BOTH)
            return RADAR_EV_NONE;
        p->target.state         = d[2];
        p->target.move_cm       = rd16(&d[3]);
        p->target.move_energy   = d[5];
        p->target.static_cm     = rd16(&d[6]);
        p->target.static_energy = d[8];
        return RADAR_EV_TARGET;
    }
    /* ACK: cmd|0x0100 (2) status (2) ... */
    if (n < 4) return RADAR_EV_NONE;
    uint16_t cmd = rd16(&d[0]);
    if (!(cmd & 0x0100)) return RADAR_EV_NONE;   /* our own command echoed back? ignore */
    p->ack_cmd = cmd & (uint16_t)~0x0100u;
    p->ack_status = rd16(&d[2]);
    return RADAR_EV_ACK;
}

radar_event_t radar_parser_feed(radar_parser_t *p, uint8_t b)
{
    if (p->kind == 0) {
        p->sync = (p->sync >> 8) | ((uint32_t)b << 24);
        if (p->sync == HDR_DATA)      p->kind = 1;
        else if (p->sync == HDR_CMD)  p->kind = 2;
        else return RADAR_EV_NONE;
        p->phase = 0; p->pos = 0; p->len = 0;
        return RADAR_EV_NONE;
    }

    switch (p->phase) {
    case 0: p->len = b; p->phase = 1; return RADAR_EV_NONE;
    case 1:
        p->len |= (uint16_t)(b << 8);
        if (p->len == 0 || p->len > RADAR_MAX_PAYLOAD) { p->frames_bad++; resync(p); return RADAR_EV_NONE; }
        p->phase = 2; p->pos = 0;
        return RADAR_EV_NONE;
    case 2:
        p->buf[p->pos++] = b;
        if (p->pos == p->len) { p->phase = 3; p->pos = 0; }
        return RADAR_EV_NONE;
    default: {
        const uint8_t *ftr = (p->kind == 1) ? FTR_DATA : FTR_CMD;
        if (b != ftr[p->pos]) { p->frames_bad++; resync(p); return RADAR_EV_NONE; }
        if (++p->pos < 4) return RADAR_EV_NONE;
        radar_event_t ev = finish(p);
        if (ev == RADAR_EV_NONE) p->frames_bad++; else p->frames_ok++;
        resync(p);
        return ev;
    }
    }
}

static uint8_t *wr16(uint8_t *o, uint16_t v) { o[0] = (uint8_t)v; o[1] = (uint8_t)(v >> 8); return o + 2; }
static uint8_t *wr32(uint8_t *o, uint32_t v) { o = wr16(o, (uint16_t)v); return wr16(o, (uint16_t)(v >> 16)); }

uint16_t radar_build_cmd(uint8_t *out, uint16_t cmd, const uint8_t *val, uint16_t vlen)
{
    uint8_t *o = out;
    *o++ = 0xFD; *o++ = 0xFC; *o++ = 0xFB; *o++ = 0xFA;
    o = wr16(o, (uint16_t)(2 + vlen));
    o = wr16(o, cmd);
    for (uint16_t i = 0; i < vlen; i++) *o++ = val[i];
    for (int i = 0; i < 4; i++) *o++ = FTR_CMD[i];
    return (uint16_t)(o - out);
}

uint16_t radar_build_enter_config(uint8_t *out)
{
    const uint8_t v[2] = {0x01, 0x00};
    return radar_build_cmd(out, RADAR_CMD_ENTER_CONFIG, v, 2);
}

uint16_t radar_build_exit_config(uint8_t *out) { return radar_build_cmd(out, RADAR_CMD_EXIT_CONFIG, 0, 0); }

uint16_t radar_build_params(uint8_t *out, uint8_t move_gate, uint8_t static_gate, uint16_t timeout_s)
{
    uint8_t v[18], *o = v;
    o = wr16(o, 0x0000); o = wr32(o, move_gate);
    o = wr16(o, 0x0001); o = wr32(o, static_gate);
    o = wr16(o, 0x0002); o = wr32(o, timeout_s);
    return radar_build_cmd(out, RADAR_CMD_SET_PARAMS, v, (uint16_t)(o - v));
}

uint16_t radar_build_sensitivity(uint8_t *out, uint16_t gate, uint8_t move, uint8_t stat)
{
    uint8_t v[18], *o = v;
    o = wr16(o, 0x0000); o = wr32(o, gate);
    o = wr16(o, 0x0001); o = wr32(o, move);
    o = wr16(o, 0x0002); o = wr32(o, stat);
    return radar_build_cmd(out, RADAR_CMD_SET_SENS, v, (uint16_t)(o - v));
}
