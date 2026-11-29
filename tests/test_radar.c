#include "minitest.h"
#include "radar.h"

/* Builders must match the datasheet examples byte for byte (§12.2). */
static void test_builders(void)
{
    uint8_t f[32];
    const uint8_t enter[] = {0xFD,0xFC,0xFB,0xFA, 0x04,0x00, 0xFF,0x00, 0x01,0x00, 0x04,0x03,0x02,0x01};
    CHECK_EQ(radar_build_enter_config(f), sizeof enter); CHECK_MEM(f, enter, sizeof enter);

    const uint8_t exitc[] = {0xFD,0xFC,0xFB,0xFA, 0x02,0x00, 0xFE,0x00, 0x04,0x03,0x02,0x01};
    CHECK_EQ(radar_build_exit_config(f), sizeof exitc); CHECK_MEM(f, exitc, sizeof exitc);

    /* "max gate 6 (move & static), no-one duration 5 s" */
    const uint8_t params[] = {0xFD,0xFC,0xFB,0xFA, 0x14,0x00, 0x60,0x00,
        0x00,0x00, 0x06,0x00,0x00,0x00, 0x01,0x00, 0x06,0x00,0x00,0x00, 0x02,0x00, 0x05,0x00,0x00,0x00,
        0x04,0x03,0x02,0x01};
    CHECK_EQ(radar_build_params(f, 6, 6, 5), sizeof params); CHECK_MEM(f, params, sizeof params);

    /* "all gates motion 15, static 25" */
    const uint8_t sens[] = {0xFD,0xFC,0xFB,0xFA, 0x14,0x00, 0x64,0x00,
        0x00,0x00, 0xFF,0xFF,0x00,0x00, 0x01,0x00, 0x0F,0x00,0x00,0x00, 0x02,0x00, 0x19,0x00,0x00,0x00,
        0x04,0x03,0x02,0x01};
    CHECK_EQ(radar_build_sensitivity(f, 0xFFFF, 15, 25), sizeof sens); CHECK_MEM(f, sens, sizeof sens);
}

static const uint8_t BASIC[] = {0xF4,0xF3,0xF2,0xF1, 0x0B,0x00, 0x02,0xAA,
    0x01, 0x51,0x00, 0x3C, 0x2C,0x01, 0x1E, 0x55,0x00, 0xF8,0xF7,0xF6,0xF5};

static int feed(radar_parser_t *p, const uint8_t *d, unsigned n, radar_event_t want)
{
    int hits = 0;
    for (unsigned i = 0; i < n; i++) if (radar_parser_feed(p, d[i]) == want) hits++;
    return hits;
}

static void test_basic_frame(void)
{
    radar_parser_t p; radar_parser_init(&p);
    CHECK_EQ(feed(&p, BASIC, sizeof BASIC, RADAR_EV_TARGET), 1);
    CHECK_EQ(p.target.state, RADAR_STATE_MOVING);
    CHECK_EQ(p.target.move_cm, 81);
    CHECK_EQ(p.target.move_energy, 60);
    CHECK_EQ(p.target.static_cm, 300);
    CHECK_EQ(p.target.static_energy, 30);
}

static void test_garbage_and_split(void)
{
    radar_parser_t p; radar_parser_init(&p);
    const uint8_t junk[] = {0x00, 0xF4, 0xF3, 0x12, 0xF4, 0xF3, 0xF2, 0xFF, 0xFF, 0xAA};
    CHECK_EQ(feed(&p, junk, sizeof junk, RADAR_EV_TARGET), 0);
    CHECK_EQ(feed(&p, BASIC, 9, RADAR_EV_TARGET), 0);
    CHECK_EQ(feed(&p, BASIC + 9, sizeof BASIC - 9, RADAR_EV_TARGET), 1);

    /* corrupted footer is rejected, next frame still parses */
    uint8_t bad[sizeof BASIC]; memcpy(bad, BASIC, sizeof bad); bad[sizeof bad - 1] = 0x00;
    CHECK_EQ(feed(&p, bad, sizeof bad, RADAR_EV_TARGET), 0);
    CHECK_EQ(feed(&p, BASIC, sizeof BASIC, RADAR_EV_TARGET), 1);

    /* oversized length field resyncs */
    const uint8_t huge[] = {0xF4,0xF3,0xF2,0xF1, 0xFF,0x7F};
    CHECK_EQ(feed(&p, huge, sizeof huge, RADAR_EV_TARGET), 0);
    CHECK_EQ(feed(&p, BASIC, sizeof BASIC, RADAR_EV_TARGET), 1);
    CHECK_EQ(p.frames_bad, 2);           /* bad footer + oversized len */
}

static void test_engineering_frame(void)
{
    /* type 0x01: basic 7 bytes + max gates + per-gate energies (gates 0..2) */
    const uint8_t eng[] = {0xF4,0xF3,0xF2,0xF1, 0x13,0x00, 0x01,0xAA,
        0x02, 0x00,0x00, 0x00, 0x96,0x00, 0x40, 0x02,0x02, 0x10,0x20,0x30, 0x11,0x21,0x31,
        0x55,0x00, 0xF8,0xF7,0xF6,0xF5};
    radar_parser_t p; radar_parser_init(&p);
    CHECK_EQ(feed(&p, eng, sizeof eng, RADAR_EV_TARGET), 1);
    CHECK_EQ(p.target.state, RADAR_STATE_STATIC);
    CHECK_EQ(p.target.static_cm, 150);
}

static void test_live_no_target(void)
{
    /* Captured from the real radar on 2026-11-29 (state 0x00 = nobody). */
    const uint8_t live[] = {0xF4,0xF3,0xF2,0xF1, 0x0B,0x00, 0x02,0xAA, 0x00, 0x96,0x00, 0x05,
        0x96,0x00, 0x53, 0x55,0x00, 0xF8,0xF7,0xF6,0xF5};
    radar_parser_t p; radar_parser_init(&p);
    CHECK_EQ(feed(&p, live, sizeof live, RADAR_EV_TARGET), 1);
    CHECK_EQ(p.target.state, RADAR_STATE_NONE);
    CHECK_EQ(p.target.static_cm, 150);
    CHECK_EQ(p.frames_bad, 0);
}

static void test_ack(void)
{
    /* datasheet: enter-config ACK, status 0, protocol 0x0001, buffer 0x0040 */
    const uint8_t ack[] = {0xFD,0xFC,0xFB,0xFA, 0x08,0x00, 0xFF,0x01, 0x00,0x00, 0x01,0x00, 0x40,0x00,
        0x04,0x03,0x02,0x01};
    radar_parser_t p; radar_parser_init(&p);
    CHECK_EQ(feed(&p, ack, sizeof ack, RADAR_EV_ACK), 1);
    CHECK_EQ(p.ack_cmd, RADAR_CMD_ENTER_CONFIG);
    CHECK_EQ(p.ack_status, 0);

    /* our own command (no 0x0100 bit) is not an ACK */
    uint8_t f[32];
    uint16_t n = radar_build_exit_config(f);
    CHECK_EQ(feed(&p, f, n, RADAR_EV_ACK), 0);
}

void test_radar(void)
{
    RUN(test_builders);
    RUN(test_basic_frame);
    RUN(test_garbage_and_split);
    RUN(test_engineering_frame);
    RUN(test_live_no_target);
    RUN(test_ack);
}
