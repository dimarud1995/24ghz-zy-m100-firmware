/* X-RA2413MT radar UART protocol (README "Radar protocol"; XinMiaoLink X-RA2413MT datasheet Rev 2.0 §12). */
#ifndef RADAR_H
#define RADAR_H

#include <stdint.h>

enum {
    /* Byte 2 of the target payload. Confirmed from the stock dump (0x08003FBC..): 0 = none. */
    RADAR_STATE_NONE   = 0x00,
    RADAR_STATE_MOVING = 0x01,
    RADAR_STATE_STATIC = 0x02,
    RADAR_STATE_BOTH   = 0x03,
};

enum {
    RADAR_CMD_READ_VERSION = 0x0000,
    RADAR_CMD_SET_PARAMS   = 0x0060,
    RADAR_CMD_READ_PARAMS  = 0x0061,
    RADAR_CMD_ENG_ON       = 0x0062,
    RADAR_CMD_ENG_OFF      = 0x0063,
    RADAR_CMD_SET_SENS     = 0x0064,
    RADAR_CMD_EXIT_CONFIG  = 0x00FE,
    RADAR_CMD_ENTER_CONFIG = 0x00FF,
};

typedef struct {
    uint8_t  state;          /* RADAR_STATE_* */
    uint16_t move_cm;
    uint8_t  move_energy;
    uint16_t static_cm;
    uint8_t  static_energy;
} radar_target_t;

typedef enum { RADAR_EV_NONE = 0, RADAR_EV_TARGET, RADAR_EV_ACK } radar_event_t;

#define RADAR_MAX_PAYLOAD 64u

typedef struct {
    uint8_t  buf[RADAR_MAX_PAYLOAD];
    uint32_t sync;            /* last 4 bytes, for header hunt */
    uint8_t  kind;            /* 0 hunting, 1 data frame, 2 ack frame */
    uint8_t  phase;           /* 0 len lo, 1 len hi, 2 payload, 3 footer */
    uint16_t len;
    uint16_t pos;
    /* results */
    radar_target_t target;
    uint16_t ack_cmd;         /* command echoed in ACK, without the 0x0100 bit */
    uint16_t ack_status;      /* 0 = ok */
    uint32_t frames_ok;
    uint32_t frames_bad;
} radar_parser_t;

void          radar_parser_init(radar_parser_t *p);
radar_event_t radar_parser_feed(radar_parser_t *p, uint8_t b);

/* Builders return the frame length written to `out` (caller provides >= 32 bytes). */
uint16_t radar_build_cmd(uint8_t *out, uint16_t cmd, const uint8_t *val, uint16_t vlen);
uint16_t radar_build_enter_config(uint8_t *out);
uint16_t radar_build_exit_config(uint8_t *out);
uint16_t radar_build_params(uint8_t *out, uint8_t move_gate, uint8_t static_gate, uint16_t timeout_s);
uint16_t radar_build_sensitivity(uint8_t *out, uint16_t gate, uint8_t move, uint8_t stat);

#endif
