/* Tuya Zigbee module <-> MCU serial protocol (README "Tuya serial protocol").
 * Frame: 55 AA | ver | seq(2 BE) | cmd | len(2 BE) | data | checksum(sum mod 256). */
#ifndef TUYA_H
#define TUYA_H

#include <stdbool.h>
#include <stdint.h>

enum {
    TUYA_TYPE_RAW    = 0x00,
    TUYA_TYPE_BOOL   = 0x01,
    TUYA_TYPE_VALUE  = 0x02,
    TUYA_TYPE_STRING = 0x03,
    TUYA_TYPE_ENUM   = 0x04,
    TUYA_TYPE_BITMAP = 0x05,
};

enum {
    TUYA_CMD_FACTORY_RESET = 0x00,
    TUYA_CMD_PRODUCT_INFO  = 0x01,
    TUYA_CMD_NET_STATUS    = 0x02,
    TUYA_CMD_NET_CONFIG    = 0x03,
    TUYA_CMD_DP_CMD        = 0x04,
    TUYA_CMD_DP_REPORT     = 0x05,  /* passive, answers 0x04 */
    TUYA_CMD_DP_REPORT_ACT = 0x06,  /* proactive */
    TUYA_CMD_MCU_VERSION   = 0x0B,
    TUYA_CMD_TIME_SYNC     = 0x24,
    TUYA_CMD_DP_QUERY      = 0x28,
};

enum { TUYA_NET_UNPAIRED = 0, TUYA_NET_PAIRED = 1, TUYA_NET_ERROR = 2, TUYA_NET_PAIRING = 3,
       TUYA_NET_UNKNOWN = 0xFF };

#define TUYA_FRAME_OVERHEAD 9u
#define TUYA_RX_MAX         128u   /* whole frame; longer inbound frames are dropped */

typedef struct {
    uint8_t        ver;
    uint16_t       seq;
    uint8_t        cmd;
    uint16_t       len;
    const uint8_t *data;   /* points into the parser buffer, valid until next feed */
} tuya_frame_t;

typedef struct {
    uint8_t  buf[TUYA_RX_MAX];
    uint16_t pos;
    uint16_t need;         /* total frame length once header is known */
    uint32_t frames_ok;
    uint32_t frames_bad;
} tuya_parser_t;

typedef struct {
    uint8_t        id;
    uint8_t        type;
    uint16_t       len;
    const uint8_t *val;
} tuya_dp_t;

void     tuya_parser_init(tuya_parser_t *p);
bool     tuya_parser_feed(tuya_parser_t *p, uint8_t b, tuya_frame_t *out);

uint8_t  tuya_checksum(const uint8_t *d, uint16_t n);
/* Returns frame length, or 0 if it would exceed `cap`. */
uint16_t tuya_build_frame(uint8_t *out, uint16_t cap, uint8_t ver, uint16_t seq, uint8_t cmd,
                          const uint8_t *data, uint16_t len);

/* DP units. put_int encodes bool/enum as 1 byte, value/bitmap as 4 bytes BE. Returns bytes. */
uint16_t tuya_dp_put_int(uint8_t *out, uint8_t id, uint8_t type, int32_t v);
uint16_t tuya_dp_int_size(uint8_t type);
/* Iterate DP units in `data`; returns false at end or on malformed input. */
bool     tuya_dp_next(const uint8_t *data, uint16_t len, uint16_t *off, tuya_dp_t *dp);
/* Numeric view of bool/enum/value/bitmap DPs (big-endian, 1..4 bytes). */
int32_t  tuya_dp_as_int(const tuya_dp_t *dp);

#endif
