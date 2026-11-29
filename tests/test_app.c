/* End-to-end: bytes in from radar/module → bytes out, with the fake HAL. */
#include "app.h"
#include "config.h"
#include "fake_hal.h"
#include "minitest.h"

static app_t A;
static uint32_t T;

/* ---- helpers ------------------------------------------------------------ */

static void module_send(uint16_t seq, uint8_t cmd, const uint8_t *d, uint16_t n)
{
    uint8_t f[128];
    uint16_t len = tuya_build_frame(f, sizeof f, 0x02, seq, cmd, d, n);
    for (uint16_t i = 0; i < len; i++) app_tuya_byte(&A, f[i], T);
}

static void radar_frame(uint8_t state, uint16_t move_cm, uint16_t static_cm)
{
    const uint8_t f[] = {0xF4,0xF3,0xF2,0xF1, 0x0B,0x00, 0x02,0xAA, state,
        (uint8_t)move_cm, (uint8_t)(move_cm >> 8), 50, (uint8_t)static_cm, (uint8_t)(static_cm >> 8), 60,
        0x55,0x00, 0xF8,0xF7,0xF6,0xF5};
    for (unsigned i = 0; i < sizeof f; i++) app_radar_byte(&A, f[i], T);
}

static void radar_ack(uint16_t cmd, uint16_t status)
{
    const uint8_t f[] = {0xFD,0xFC,0xFB,0xFA, 0x04,0x00, (uint8_t)cmd, (uint8_t)((cmd >> 8) | 0x01),
        (uint8_t)status, (uint8_t)(status >> 8), 0x04,0x03,0x02,0x01};
    for (unsigned i = 0; i < sizeof f; i++) app_radar_byte(&A, f[i], T);
}

/* Advance time in 10 ms poll ticks. */
static void run_ms(uint32_t ms)
{
    for (uint32_t e = 0; e < ms; e += 10) { T += 10; app_poll(&A, T); }
}

typedef struct { uint8_t cmd; uint16_t seq; uint16_t len; uint8_t data[64]; } outf_t;

/* Decode everything the core wrote to the module. */
static int tuya_out(outf_t *out, int max)
{
    tuya_parser_t p; tuya_parser_init(&p);
    tuya_frame_t fr;
    int n = 0;
    for (uint16_t i = 0; i < fh.tuya_tx_len; i++) {
        if (tuya_parser_feed(&p, fh.tuya_tx[i], &fr) && n < max) {
            out[n].cmd = fr.cmd; out[n].seq = fr.seq; out[n].len = fr.len;
            memcpy(out[n].data, fr.data, fr.len);
            n++;
        }
    }
    CHECK_EQ(p.frames_bad, 0);
    return n;
}

/* Find DP `id` across output frames with command `cmd`; returns count found, last value in *v. */
static int find_dp(const outf_t *o, int n, uint8_t cmd, uint8_t id, int32_t *v, uint8_t *type)
{
    int hits = 0;
    for (int i = 0; i < n; i++) {
        if (o[i].cmd != cmd) continue;
        uint16_t off = 0; tuya_dp_t dp;
        while (tuya_dp_next(o[i].data, o[i].len, &off, &dp)) {
            if (dp.id == id) { hits++; if (v) *v = tuya_dp_as_int(&dp); if (type) *type = dp.type; }
        }
    }
    return hits;
}

static int count_cmd(const outf_t *o, int n, uint8_t cmd)
{
    int c = 0;
    for (int i = 0; i < n; i++) c += (o[i].cmd == cmd);
    return c;
}

/* Boot, answer the initial radar config session, pair. Leaves tx buffers cleared. */
static void boot_paired(void)
{
    fake_hal_reset();
    T = 1000;
    fh.illum_raw = 2543;                     /* (4095-2543)*660>>10 = 1000 lx, stock formula */
    app_init(&A, T);
    run_ms(RADAR_BOOT_DELAY_MS + 20);
    radar_ack(RADAR_CMD_ENTER_CONFIG, 0); radar_ack(RADAR_CMD_SET_PARAMS, 0);
    for (uint8_t g = 1; g <= settings_range_to_gate(DEFAULT_MAX_RANGE_CM); g++) radar_ack(RADAR_CMD_SET_SENS, 0);
    radar_ack(RADAR_CMD_EXIT_CONFIG, 0);
    const uint8_t paired = TUYA_NET_PAIRED;
    module_send(1, TUYA_CMD_NET_STATUS, &paired, 1);
    radar_frame(0x00, 0, 0);
    run_ms(REPORT_DELAY_AFTER_PAIR_MS + 20);
    fake_clear_tx();
}

/* ---- tests -------------------------------------------------------------- */

static void test_handshake(void)
{
    fake_hal_reset();
    T = 0;
    app_init(&A, T);
    module_send(0x0007, TUYA_CMD_PRODUCT_INFO, 0, 0);
    module_send(0x0008, TUYA_CMD_MCU_VERSION, 0, 0);
    const uint8_t st = TUYA_NET_PAIRED;
    module_send(0x0009, TUYA_CMD_NET_STATUS, &st, 1);

    outf_t o[8];
    int n = tuya_out(o, 8);
    CHECK_EQ(n, 3);
    CHECK_EQ(o[0].cmd, TUYA_CMD_PRODUCT_INFO); CHECK_EQ(o[0].seq, 0x0007);
    CHECK_EQ(o[0].len, sizeof(TUYA_PRODUCT_INFO_JSON) - 1);
    CHECK_MEM(o[0].data, TUYA_PRODUCT_INFO_JSON, o[0].len);
    CHECK_EQ(o[1].cmd, TUYA_CMD_MCU_VERSION); CHECK_EQ(o[1].seq, 0x0008); CHECK_EQ(o[1].len, 1);
    CHECK_EQ(o[2].cmd, TUYA_CMD_NET_STATUS); CHECK_EQ(o[2].seq, 0x0009); CHECK_EQ(o[2].len, 0);
}

static void test_report_waits_after_pairing(void)
{
    fake_hal_reset();
    T = 0;
    app_init(&A, T);
    const uint8_t st = TUYA_NET_PAIRED;
    module_send(1, TUYA_CMD_NET_STATUS, &st, 1);
    radar_frame(0x00, 0, 0);
    fake_clear_tx();
    run_ms(REPORT_DELAY_AFTER_PAIR_MS - 100);
    outf_t o[8];
    CHECK_EQ(count_cmd(o, tuya_out(o, 8), TUYA_CMD_DP_REPORT_ACT), 0);
    run_ms(200);
    int n = tuya_out(o, 8);
    CHECK(count_cmd(o, n, TUYA_CMD_DP_REPORT_ACT) >= 2);   /* 10 DPs don't fit one 62-byte frame */
    int32_t v; uint8_t type;
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_PRESENCE, &v, &type), 1);
    CHECK_EQ(v, 0); CHECK_EQ(type, DP_TYPE_PRESENCE);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_MAX_RANGE, &v, 0), 1); CHECK_EQ(v, DEFAULT_MAX_RANGE_CM);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_MOTION_SENS, &v, 0), 1);
    CHECK_EQ(v, DEFAULT_MOTION_SENS * SENS_REPORT_SCALE);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_ILLUMINANCE, &v, 0), 1);
    CHECK(v >= 0 && v <= (int32_t)ILLUM_LX_MAX);
}

static void test_illuminance_stock_formula(void)
{
    boot_paired();
    CHECK_EQ(A.illum_lx, 1000);
    fh.illum_raw = 4095; run_ms(20000);           /* dark: EMA settles to 0 */
    CHECK(A.illum_lx <= 5);
    fh.illum_raw = 0;    run_ms(20000);           /* bright: clamped */
    CHECK_EQ(A.illum_lx, ILLUM_LX_MAX);
}

static void test_unpaired_is_silent(void)
{
    fake_hal_reset();
    T = 0;
    app_init(&A, T);
    const uint8_t st = TUYA_NET_UNPAIRED;
    module_send(1, TUYA_CMD_NET_STATUS, &st, 1);
    fake_clear_tx();
    for (int i = 0; i < 300; i++) { radar_frame(0x01, 100 + i, 0); run_ms(100); }
    outf_t o[8];
    CHECK_EQ(count_cmd(o, tuya_out(o, 8), TUYA_CMD_DP_REPORT_ACT), 0);
}

/* The point of the project: a steady 10 Hz stream must not produce ~1 msg/s. */
static void test_steady_stream_is_quiet(void)
{
    boot_paired();
    for (int i = 0; i < 20; i++) { radar_frame(0x02, 0, 180); run_ms(100); }   /* settle: edge + first fix */
    fake_clear_tx();
    /* 10 minutes of a person sitting still with ±10 cm distance jitter */
    for (int i = 0; i < 6000; i++) {
        radar_frame(0x02, 0, (uint16_t)(180 + (i * 7) % 21 - 10));
        run_ms(100);
    }
    outf_t o[64];
    int reports = count_cmd(o, tuya_out(o, 64), TUYA_CMD_DP_REPORT_ACT);
    printf("  10 min steady presence → %d proactive frames (stock: ~600)\n", reports);
    CHECK(reports <= 3);                    /* one full refresh (2 frames) */
}

static void test_presence_edges_immediate(void)
{
    boot_paired();
    outf_t o[16];
    int32_t v;
    /* someone walks in: 10 Hz frames; nothing before 0.5 s */
    for (int i = 0; i < 4; i++) { radar_frame(0x01, 250, 250); run_ms(100); }
    CHECK_EQ(find_dp(o, tuya_out(o, 16), TUYA_CMD_DP_REPORT_ACT, DP_PRESENCE, &v, 0), 0);
    for (int i = 0; i < 2; i++) { radar_frame(0x01, 250, 250); run_ms(100); }
    int n = tuya_out(o, 16);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_PRESENCE, &v, 0), 1); CHECK_EQ(v, 1);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_STATE, &v, 0), 1);    CHECK_EQ(v, VIEW_STATE_MOVE);
    /* distance follows within the next 5-sample window, not 5 s later */
    fake_clear_tx();
    for (int i = 0; i < 5; i++) { radar_frame(0x01, 250, 250); run_ms(100); }
    n = tuya_out(o, 16);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_DISTANCE, &v, 0), 1); CHECK_EQ(v, 250);

    fake_clear_tx();
    for (int i = 0; i < 6; i++) { radar_frame(0x00, 0, 0); run_ms(100); }   /* gone ≥ 0.5 s */
    n = tuya_out(o, 16);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_PRESENCE, &v, 0), 1); CHECK_EQ(v, 0);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_DISTANCE, &v, 0), 1); CHECK_EQ(v, 0);
}

static void test_set_max_range(void)
{
    boot_paired();
    uint8_t dp[8];
    uint16_t n = tuya_dp_put_int(dp, DP_MAX_RANGE, TUYA_TYPE_VALUE, 250);   /* HA 2.5 m */
    module_send(0x0042, TUYA_CMD_DP_CMD, dp, n);

    outf_t o[8];
    int no = tuya_out(o, 8);
    CHECK_EQ(no, 1);
    CHECK_EQ(o[0].cmd, TUYA_CMD_DP_REPORT); CHECK_EQ(o[0].seq, 0x0042);
    int32_t v;
    CHECK_EQ(find_dp(o, no, TUYA_CMD_DP_REPORT, DP_MAX_RANGE, &v, 0), 1); CHECK_EQ(v, 250);

    /* radar session: enter → params(gate 3) → sens gate 1, 2, 3 → exit, each after its ACK */
    app_poll(&A, T);
    uint8_t want[32];
    uint16_t wl = radar_build_enter_config(want);
    CHECK_EQ(fh.radar_tx_len, wl); CHECK_MEM(fh.radar_tx, want, wl);

    fake_clear_tx();
    radar_ack(RADAR_CMD_ENTER_CONFIG, 0);
    wl = radar_build_params(want, 3, 3, DEFAULT_PRESENCE_TIMEOUT_S);
    CHECK_EQ(fh.radar_tx_len, wl); CHECK_MEM(fh.radar_tx, want, wl);

    fake_clear_tx();
    radar_ack(RADAR_CMD_SET_PARAMS, 0);
    for (uint16_t g = 1; g <= 3; g++) {
        wl = radar_build_sensitivity(want, g, DEFAULT_MOTION_SENS * 10, DEFAULT_PRESENCE_SENS * 10);
        CHECK_EQ(fh.radar_tx_len, wl); CHECK_MEM(fh.radar_tx, want, wl);
        fake_clear_tx();
        radar_ack(RADAR_CMD_SET_SENS, 0);
    }
    wl = radar_build_exit_config(want);
    CHECK_EQ(fh.radar_tx_len, wl); CHECK_MEM(fh.radar_tx, want, wl);
    radar_ack(RADAR_CMD_EXIT_CONFIG, 0);
    CHECK_EQ(A.cfg_step, CFG_IDLE);
    CHECK_EQ(A.cfg_sessions_ok, 2);         /* boot + this one */

    /* persisted after the coalescing delay, and reloaded on next boot */
    CHECK_EQ(fh.flash_writes, 0);
    run_ms(SETTINGS_SAVE_DELAY_MS + 20);
    CHECK_EQ(fh.flash_writes, 1);
    app_init(&A, T);
    CHECK_EQ(A.settings.max_range_cm, 250);
}

static void test_set_clamps_and_sens_scale(void)
{
    boot_paired();
    uint8_t dp[32];
    uint16_t n = tuya_dp_put_int(dp, DP_PRESENCE_TIMEOUT, TUYA_TYPE_VALUE, 99999);
    n += tuya_dp_put_int(dp + n, DP_MOTION_SENS, TUYA_TYPE_VALUE, 3);
    n += tuya_dp_put_int(dp + n, DP_DISTANCE, TUYA_TYPE_VALUE, 5);         /* read-only: ignored */
    module_send(7, TUYA_CMD_DP_CMD, dp, n);
    outf_t o[8];
    int no = tuya_out(o, 8);
    int32_t v;
    CHECK_EQ(find_dp(o, no, TUYA_CMD_DP_REPORT, DP_PRESENCE_TIMEOUT, &v, 0), 1); CHECK_EQ(v, 1500);
    CHECK_EQ(find_dp(o, no, TUYA_CMD_DP_REPORT, DP_MOTION_SENS, &v, 0), 1);      CHECK_EQ(v, 30);
    CHECK_EQ(find_dp(o, no, TUYA_CMD_DP_REPORT, DP_DISTANCE, 0, 0), 0);
    CHECK_EQ(A.settings.motion_sens, 3);
}

static void test_radar_no_ack_retries_later(void)
{
    boot_paired();
    uint8_t dp[8];
    uint16_t n = tuya_dp_put_int(dp, DP_PRESENCE_TIMEOUT, TUYA_TYPE_VALUE, 60);
    module_send(9, TUYA_CMD_DP_CMD, dp, n);
    fake_clear_tx();
    run_ms(RADAR_ACK_TIMEOUT_MS * RADAR_CMD_RETRIES + 100);   /* enter never ACKed */
    CHECK_EQ(A.cfg_step, CFG_IDLE);
    CHECK_EQ(A.cfg_sessions_failed, 1);
    CHECK(A.cfg_dirty);
    fake_clear_tx();
    run_ms(RADAR_CFG_RETRY_MS + 20);
    CHECK(A.cfg_step == CFG_ENTER);         /* retried */
}

static void test_dp_query(void)
{
    boot_paired();
    module_send(0x0100, TUYA_CMD_DP_QUERY, 0, 0);
    outf_t o[8];
    int n = tuya_out(o, 8);
    CHECK_EQ(o[0].cmd, TUYA_CMD_DP_QUERY); CHECK_EQ(o[0].seq, 0x0100); CHECK_EQ(o[0].data[0], 1);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_PRESENCE_SENS, 0, 0), 1);
    CHECK_EQ(find_dp(o, n, TUYA_CMD_DP_REPORT_ACT, DP_STATE, 0, 0), 1);
}

static void test_assume_paired_after_mcu_reset(void)
{
    /* GD32 resets alone: module never re-sends 0x02, reports must still start */
    fake_hal_reset();
    T = 0;
    app_init(&A, T);
    radar_frame(0x02, 0, 200);
    run_ms(REPORT_ASSUME_PAIRED_AFTER_MS + 100);
    outf_t o[32];                                 /* also holds the 1 s 0x02 queries */
    CHECK(count_cmd(o, tuya_out(o, 32), TUYA_CMD_DP_REPORT_ACT) >= 1);
}

static void test_auto_pair_when_unpaired(void)
{
    fake_hal_reset();
    T = 0;
    app_init(&A, T);
    const uint8_t st = TUYA_NET_UNPAIRED;
    module_send(1, TUYA_CMD_NET_STATUS, &st, 1);
    fake_clear_tx();
    run_ms(NET_AUTO_PAIR_MS - 100);
    outf_t o[32];
    int n = tuya_out(o, 32);
    CHECK_EQ(count_cmd(o, n, TUYA_CMD_NET_CONFIG), 0);
    CHECK(count_cmd(o, n, TUYA_CMD_NET_STATUS) >= 9);         /* stock: query every 1 s */
    fake_clear_tx();
    run_ms(200);
    n = tuya_out(o, 32);
    CHECK_EQ(count_cmd(o, n, TUYA_CMD_NET_CONFIG), 1);
    for (int i = 0; i < n; i++)
        if (o[i].cmd == TUYA_CMD_NET_CONFIG) { CHECK_EQ(o[i].len, 1); CHECK_EQ(o[i].data[0], NET_PAIR_REQ_DATA); }
    CHECK_EQ(A.ui.blink, UI_BLINK_FOREVER);
    fake_clear_tx();
    run_ms(30000);
    CHECK_EQ(count_cmd(o, tuya_out(o, 32), TUYA_CMD_NET_CONFIG), 0);   /* only once */
    const uint8_t ok = TUYA_NET_PAIRED;
    module_send(2, TUYA_CMD_NET_STATUS, &ok, 1);
    CHECK_EQ(A.ui.blink, UI_BLINK_OFF);
    CHECK(!fh.status_led);
    fake_clear_tx();
    run_ms(5000);
    CHECK_EQ(count_cmd(o, tuya_out(o, 32), TUYA_CMD_NET_STATUS), 0);   /* joined: polling stops */
}

static void test_no_auto_pair_on_net_error(void)
{
    fake_hal_reset();
    T = 0;
    app_init(&A, T);
    const uint8_t st = TUYA_NET_ERROR;
    module_send(1, TUYA_CMD_NET_STATUS, &st, 1);
    fake_clear_tx();
    run_ms(NET_AUTO_PAIR_MS + 5000);
    outf_t o[32];
    CHECK_EQ(count_cmd(o, tuya_out(o, 32), TUYA_CMD_NET_CONFIG), 0);
    CHECK_EQ(A.ui.blink, UI_BLINK_OFF);
}

static void test_left_network_repairs(void)
{
    boot_paired();
    const uint8_t st = TUYA_NET_UNPAIRED;
    module_send(9, TUYA_CMD_NET_STATUS, &st, 1);
    outf_t o[8];
    CHECK_EQ(count_cmd(o, tuya_out(o, 8), TUYA_CMD_NET_CONFIG), 1);
    CHECK_EQ(A.ui.blink, UI_BLINK_FOREVER);
}

static void test_extra_dps_echo(void)
{
    boot_paired();
    uint8_t d[64]; uint16_t n = 0;
    n += tuya_dp_put_int(&d[n], DP_SWITCH_1, TUYA_TYPE_BOOL, 1);
    n += tuya_dp_put_int(&d[n], DP_ECHO_7, TUYA_TYPE_VALUE, 1234);
    n += tuya_dp_put_int(&d[n], DP_ECHO_101, TUYA_TYPE_ENUM, 2);
    n += tuya_dp_put_int(&d[n], DP_ILLUM_THR_MAX, TUYA_TYPE_VALUE, 500);
    module_send(0x0042, TUYA_CMD_DP_CMD, d, n);
    outf_t o[8];
    int k = tuya_out(o, 8);
    int32_t v; uint8_t ty;
    CHECK_EQ(find_dp(o, k, TUYA_CMD_DP_REPORT, DP_SWITCH_1, &v, &ty), 1); CHECK_EQ(v, 1); CHECK_EQ(ty, TUYA_TYPE_BOOL);
    CHECK_EQ(find_dp(o, k, TUYA_CMD_DP_REPORT, DP_ECHO_7, &v, &ty), 1);   CHECK_EQ(v, 1234); CHECK_EQ(ty, TUYA_TYPE_VALUE);
    CHECK_EQ(find_dp(o, k, TUYA_CMD_DP_REPORT, DP_ECHO_101, &v, &ty), 1); CHECK_EQ(v, 2); CHECK_EQ(ty, TUYA_TYPE_ENUM);
    CHECK_EQ(find_dp(o, k, TUYA_CMD_DP_REPORT, DP_ILLUM_THR_MAX, &v, 0), 1); CHECK_EQ(v, 500);
    CHECK_EQ(find_dp(o, k, TUYA_CMD_DP_REPORT, DP_SWITCH_2, 0, 0), 0);    /* only what was written */
    CHECK(A.ui.sw[0]);
    run_ms(2000);
    CHECK_EQ(fh.pwm[0], 400);                                             /* fading to 500 */
    CHECK_EQ(fh.pwm[1], 0);
    CHECK_EQ(A.cfg_step, CFG_IDLE);                                       /* no radar session */
    CHECK(!A.cfg_dirty);
}

static void test_button_reports_switch(void)
{
    boot_paired();
    fh.buttons = 2; run_ms(500); fh.buttons = 0; run_ms(50);
    outf_t o[8];
    int32_t v;
    CHECK_EQ(find_dp(o, tuya_out(o, 8), TUYA_CMD_DP_REPORT_ACT, DP_SWITCH_2, &v, 0), 1);
    CHECK_EQ(v, 1);
}

void test_app(void)
{
    RUN(test_handshake);
    RUN(test_illuminance_stock_formula);
    RUN(test_report_waits_after_pairing);
    RUN(test_unpaired_is_silent);
    RUN(test_steady_stream_is_quiet);
    RUN(test_presence_edges_immediate);
    RUN(test_set_max_range);
    RUN(test_set_clamps_and_sens_scale);
    RUN(test_radar_no_ack_retries_later);
    RUN(test_dp_query);
    RUN(test_assume_paired_after_mcu_reset);
    RUN(test_auto_pair_when_unpaired);
    RUN(test_no_auto_pair_on_net_error);
    RUN(test_left_network_repairs);
    RUN(test_extra_dps_echo);
    RUN(test_button_reports_switch);
}
