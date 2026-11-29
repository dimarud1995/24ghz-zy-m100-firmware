#include "app.h"
#include "config.h"
#include "hal.h"

#define TX_DATA_MAX (TUYA_TX_MAX_FRAME - TUYA_FRAME_OVERHEAD)

static uint32_t since(uint32_t now, uint32_t t) { return now - t; }
static bool     reached(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

/* ------------------------------------------------------------------ tuya tx */

static uint16_t next_seq(app_t *a)
{
    uint16_t s = a->tx_seq;
    a->tx_seq = (uint16_t)(a->tx_seq >= 0xFFF0 ? 0 : a->tx_seq + 1);   /* Tuya: wrap after 0xFFF0 */
    return s;
}

static void tuya_send(uint16_t seq, uint8_t cmd, const uint8_t *data, uint16_t len)
{
    uint8_t f[TUYA_TX_MAX_FRAME];
    uint16_t n = tuya_build_frame(f, sizeof f, TUYA_PROTO_VERSION, seq, cmd, data, len);
    if (n) hal_tuya_write(f, n);
}

typedef struct { uint8_t id, type; int32_t v; } dpv_t;
#define DPV_MAX 16

static uint8_t collect(const app_t *a, uint8_t mask, const sensor_view_t *v, dpv_t *out)
{
    uint8_t n = 0;
    const settings_t *s = &a->settings;
    if (mask & REP_PRESENCE) out[n++] = (dpv_t){DP_PRESENCE, DP_TYPE_PRESENCE, v->presence};
    if (mask & REP_STATE)    out[n++] = (dpv_t){DP_STATE, DP_TYPE_STATE, v->state};
    if (mask & REP_DISTANCE) out[n++] = (dpv_t){DP_DISTANCE, DP_TYPE_DISTANCE, v->distance_cm};
    if (mask & REP_ILLUM)    out[n++] = (dpv_t){DP_ILLUMINANCE, DP_TYPE_ILLUMINANCE, (int32_t)v->illum_lx};
    if (mask & REP_SETTINGS) {
        out[n++] = (dpv_t){DP_SWITCH_1, DP_TYPE_SWITCH, a->ui.sw[0]};
        out[n++] = (dpv_t){DP_SWITCH_2, DP_TYPE_SWITCH, a->ui.sw[1]};
        out[n++] = (dpv_t){DP_MOTION_SENS, DP_TYPE_SENS, s->motion_sens * SENS_REPORT_SCALE};
        out[n++] = (dpv_t){DP_PRESENCE_SENS, DP_TYPE_SENS, s->presence_sens * SENS_REPORT_SCALE};
        out[n++] = (dpv_t){DP_MAX_RANGE, DP_TYPE_MAX_RANGE, s->max_range_cm};
        out[n++] = (dpv_t){DP_PRESENCE_TIMEOUT, DP_TYPE_PRESENCE_TIMEOUT, s->presence_timeout_s};
        out[n++] = (dpv_t){DP_ILLUM_THR_MAX, DP_TYPE_ILLUM_THR, s->illum_thr_max};
        out[n++] = (dpv_t){DP_ILLUM_THR_MIN, DP_TYPE_ILLUM_THR, s->illum_thr_min};
    }
    return n;
}

/* Packs DPs into as few frames as fit TUYA_TX_MAX_FRAME. seq < 0 → fresh seq per frame. */
static void send_dps(app_t *a, uint8_t cmd, int32_t seq, const dpv_t *dps, uint8_t n)
{
    uint8_t data[TX_DATA_MAX];
    uint16_t len = 0;
    for (uint8_t i = 0; i <= n; i++) {
        bool flush = (i == n) || (len + tuya_dp_int_size(dps[i].type) > TX_DATA_MAX);
        if (flush && len) {
            tuya_send(seq < 0 ? next_seq(a) : (uint16_t)seq, cmd, data, len);
            if (cmd == TUYA_CMD_DP_REPORT_ACT) a->reports_sent++;
            len = 0;
        }
        if (i < n) len = (uint16_t)(len + tuya_dp_put_int(&data[len], dps[i].id, dps[i].type, dps[i].v));
    }
}

static void report(app_t *a, uint8_t mask, uint32_t now)
{
    sensor_view_t v;
    dpv_t dps[DPV_MAX];
    app_view(a, &v);
    send_dps(a, TUYA_CMD_DP_REPORT_ACT, -1, dps, collect(a, mask, &v, dps));
    filter_mark_sent(&a->filter, mask, &v, now);
}

/* ------------------------------------------------------------------ view */

void app_view(const app_t *a, sensor_view_t *v)
{
    v->illum_lx = a->illum_lx;
    v->state = a->trk.state;
    v->presence = a->trk.state != VIEW_STATE_NONE;
    v->distance_cm = v->presence ? a->trk.distance_cm : 0;
}

/* ------------------------------------------------------------------ radar config session */

static void cfg_send(app_t *a, uint32_t now)
{
    uint8_t f[32];
    uint16_t n = 0;
    const settings_t *s = &a->settings;
    switch (a->cfg_step) {
    case CFG_ENTER:
        n = radar_build_enter_config(f); a->cfg_wait_cmd = RADAR_CMD_ENTER_CONFIG; break;
    case CFG_PARAMS: {
        uint8_t g = settings_range_to_gate(s->max_range_cm);
        n = radar_build_params(f, g, g, s->presence_timeout_s); a->cfg_wait_cmd = RADAR_CMD_SET_PARAMS; break;
    }
    case CFG_SENS:
        n = radar_build_sensitivity(f, a->cfg_gate, settings_motion_to_radar(s->motion_sens),
                                    settings_presence_to_radar(s->presence_sens));
        a->cfg_wait_cmd = RADAR_CMD_SET_SENS; break;
    case CFG_EXIT:
        n = radar_build_exit_config(f); a->cfg_wait_cmd = RADAR_CMD_EXIT_CONFIG; break;
    default: return;
    }
    hal_radar_write(f, n);
    a->cfg_sent_at = now;
}

static void cfg_finish(app_t *a, uint32_t now)
{
    a->cfg_step = CFG_IDLE;
    if (a->cfg_failed) {
        a->cfg_sessions_failed++;
        a->cfg_dirty = true;
        a->cfg_not_before = now + RADAR_CFG_RETRY_MS;
    } else {
        a->cfg_sessions_ok++;
    }
    a->last_radar_ms = now;   /* radar was silent during config; restart silence timer */
}

static void cfg_fail_step(app_t *a, uint32_t now)
{
    if (++a->cfg_tries < RADAR_CMD_RETRIES) { cfg_send(a, now); return; }
    a->cfg_failed = true;
    a->cfg_tries = 0;
    if (a->cfg_step == CFG_EXIT || a->cfg_step == CFG_ENTER) { cfg_finish(a, now); return; }
    a->cfg_step = CFG_EXIT;    /* leave config mode cleanly, retry the session later */
    cfg_send(a, now);
}

static void cfg_on_ack(app_t *a, uint16_t cmd, uint16_t status, uint32_t now)
{
    if (a->cfg_step == CFG_IDLE || cmd != a->cfg_wait_cmd) return;
    if (status != 0) { cfg_fail_step(a, now); return; }
    a->cfg_tries = 0;
    if (a->cfg_step == CFG_EXIT) { cfg_finish(a, now); return; }
    if (a->cfg_step == CFG_SENS && a->cfg_gate < settings_range_to_gate(a->settings.max_range_cm)) {
        a->cfg_gate++;                 /* stock: one 0x0064 per gate, 1..max_gate */
        cfg_send(a, now);
        return;
    }
    a->cfg_step++;
    if (a->cfg_step == CFG_SENS) a->cfg_gate = 1;
    cfg_send(a, now);
}

static void cfg_poll(app_t *a, uint32_t now)
{
    if (a->cfg_step == CFG_IDLE) {
        if (a->cfg_dirty && reached(now, a->cfg_not_before)) {
            a->cfg_dirty = false;
            a->cfg_failed = false;
            a->cfg_tries = 0;
            a->cfg_step = CFG_ENTER;
            cfg_send(a, now);
        }
        return;
    }
    if (since(now, a->cfg_sent_at) >= RADAR_ACK_TIMEOUT_MS) cfg_fail_step(a, now);
}

/* ------------------------------------------------------------------ settings from HA */

static bool radar_fields_differ(const settings_t *x, const settings_t *y)
{
    return x->max_range_cm != y->max_range_cm || x->presence_timeout_s != y->presence_timeout_s ||
           x->motion_sens != y->motion_sens || x->presence_sens != y->presence_sens;
}

/* `radar`: a field the radar uses changed → new config session; otherwise only persist. */
static void settings_changed(app_t *a, uint32_t now, bool radar)
{
    if (radar) {
        a->cfg_dirty = true;
        a->cfg_not_before = now;
    }
    a->save_pending = true;
    a->save_at = now + SETTINGS_SAVE_DELAY_MS;
}

/* DP 102 / 103 drive the PWM LEDs (stock 0x08001294 / 0x08005010). */
static void apply_pwm(app_t *a)
{
    ui_set_pwm(&a->ui, 0, a->settings.illum_thr_max);
    ui_set_pwm(&a->ui, 1, a->settings.illum_thr_min);
}

static int32_t sens_in(int32_t v) { return v > 10 ? v / SENS_REPORT_SCALE : v; } /* tolerate ×10 writes */

static void handle_dp_cmd(app_t *a, const tuya_frame_t *fr, uint32_t now)
{
    settings_t s = a->settings;
    uint8_t ids[DPV_MAX], nids = 0;
    dpv_t echo[DPV_MAX];
    uint8_t ne = 0;
    uint16_t off = 0;
    tuya_dp_t dp;

    while (tuya_dp_next(fr->data, fr->len, &off, &dp) && nids + ne < DPV_MAX) {
        int32_t v = tuya_dp_as_int(&dp);
        if (v < 0) v = 0;
        switch (dp.id) {
        case DP_SWITCH_1:
        case DP_SWITCH_2:         a->ui.sw[dp.id - DP_SWITCH_1] = v != 0; break;
        /* Stock answers these with the value it got and keeps nothing. */
        case DP_ECHO_7:
        case DP_ECHO_8:           echo[ne++] = (dpv_t){dp.id, DP_TYPE_ECHO_VALUE, tuya_dp_as_int(&dp)}; continue;
        case DP_ECHO_101:         echo[ne++] = (dpv_t){dp.id, DP_TYPE_ECHO_ENUM, v}; continue;
        case DP_MOTION_SENS:      s.motion_sens = (uint8_t)sens_in(v); break;
        case DP_PRESENCE_SENS:    s.presence_sens = (uint8_t)sens_in(v); break;
        case DP_MAX_RANGE:        s.max_range_cm = (uint16_t)(v > 0xFFFF ? 0xFFFF : v); break;
        case DP_PRESENCE_TIMEOUT: s.presence_timeout_s = (uint16_t)(v > 0xFFFF ? 0xFFFF : v); break;
        case DP_ILLUM_THR_MAX:    s.illum_thr_max = tuya_dp_as_int(&dp); break;
        case DP_ILLUM_THR_MIN:    s.illum_thr_min = tuya_dp_as_int(&dp); break;
        default: continue;        /* read-only or unknown DP: ignore */
        }
        ids[nids++] = dp.id;
    }
    if (!nids && !ne) return;

    settings_clamp(&s);
    bool changed = !settings_equal(&s, &a->settings);
    bool radar = radar_fields_differ(&s, &a->settings);
    a->settings = s;
    apply_pwm(a);

    /* Echo the accepted (clamped) values with 0x05, same seq as the 0x04. */
    dpv_t all[DPV_MAX];
    sensor_view_t v;
    app_view(a, &v);
    uint8_t n = collect(a, REP_SETTINGS, &v, all);
    for (uint8_t i = 0; i < n; i++)
        for (uint8_t k = 0; k < nids; k++)
            if (all[i].id == ids[k] && ne < DPV_MAX) { echo[ne++] = all[i]; break; }
    send_dps(a, TUYA_CMD_DP_REPORT, fr->seq, echo, ne);

    if (changed) settings_changed(a, now, radar);
}

/* ------------------------------------------------------------------ pairing / ui */

/* Stock 0x080018EC: blink the status LED and ask the module to join (cmd 0x03, data 0x01). */
static void start_pairing(app_t *a, uint32_t now)
{
    const uint8_t d = NET_PAIR_REQ_DATA;
    ui_blink_forever(&a->ui, now);
    tuya_send(next_seq(a), TUYA_CMD_NET_CONFIG, &d, 1);
}

static void ui_net_poll(app_t *a, uint32_t now)
{
    uint8_t ev = ui_poll(&a->ui, now);
    if (ev & UI_EV_PAIR) start_pairing(a, now);
    for (uint8_t i = 0; i < 2; i++) {
        if (!(ev & (i ? UI_EV_SW1 : UI_EV_SW0))) continue;
        const dpv_t d = {(uint8_t)(DP_SWITCH_1 + i), DP_TYPE_SWITCH, a->ui.sw[i]};
        send_dps(a, TUYA_CMD_DP_REPORT_ACT, -1, &d, 1);
    }

    /* Stock 0x080016C2: query the network status every second until the module says joined. */
    if (a->net != TUYA_NET_PAIRED && since(now, a->t_net_query) >= NET_QUERY_MS) {
        a->t_net_query = now;
        tuya_send(next_seq(a), TUYA_CMD_NET_STATUS, 0, 0);
    }
    /* Stock 0x080016D2: still not in a network 10 s after the first status → start pairing. */
    if (a->net_seen && !a->auto_pair_done && since(now, a->net_seen_at) >= NET_AUTO_PAIR_MS) {
        a->auto_pair_done = true;
        if (a->net == TUYA_NET_UNPAIRED) start_pairing(a, now);
    }
}

/* ------------------------------------------------------------------ tuya rx */

static void handle_frame(app_t *a, const tuya_frame_t *fr, uint32_t now)
{
    switch (fr->cmd) {
    case TUYA_CMD_PRODUCT_INFO: {
        static const char json[] = TUYA_PRODUCT_INFO_JSON;
        tuya_send(fr->seq, TUYA_CMD_PRODUCT_INFO, (const uint8_t *)json, sizeof json - 1);
        break;
    }
    case TUYA_CMD_NET_STATUS:
        tuya_send(fr->seq, TUYA_CMD_NET_STATUS, 0, 0);
        if (fr->len >= 1) {
            uint8_t st = fr->data[0];
            if (!a->net_seen) { a->net_seen = true; a->net_seen_at = now; }
            if (st == TUYA_NET_PAIRED && a->net != TUYA_NET_PAIRED) {
                a->paired_at = now;
                filter_request_full(&a->filter);
            }
            /* Stock 0x08005DC4: removed from the network → pair again; joined / error → LED off. */
            bool left = st == TUYA_NET_UNPAIRED && a->net == TUYA_NET_PAIRED;
            a->net = st;
            if (left) start_pairing(a, now);
            if (st == TUYA_NET_PAIRED || st == TUYA_NET_ERROR) ui_blink_stop(&a->ui);
        }
        break;
    case TUYA_CMD_DP_CMD:
        handle_dp_cmd(a, fr, now);
        break;
    case TUYA_CMD_MCU_VERSION: {
        const uint8_t ver = TUYA_MCU_VERSION_BYTE;
        tuya_send(fr->seq, TUYA_CMD_MCU_VERSION, &ver, 1);
        break;
    }
    case TUYA_CMD_DP_QUERY: {
        const uint8_t ok = 0x01;
        tuya_send(fr->seq, TUYA_CMD_DP_QUERY, &ok, 1);
        report(a, REP_ALL, now);
        break;
    }
    case TUYA_CMD_FACTORY_RESET: {
        const uint8_t ok = 0x01;
        tuya_send(fr->seq, TUYA_CMD_FACTORY_RESET, &ok, 1);
        settings_defaults(&a->settings);
        apply_pwm(a);
        settings_changed(a, now, true);
        break;
    }
    default:
        /* 0x05/0x06 module ACKs, 0x24 time, unknown: nothing to do. */
        break;
    }
}

/* ------------------------------------------------------------------ public */

void app_init(app_t *a, uint32_t now)
{
    uint8_t *raw = (uint8_t *)a;
    for (unsigned i = 0; i < sizeof(*a); i++) raw[i] = 0;

    radar_parser_init(&a->rp);
    tuya_parser_init(&a->tp);
    filter_init(&a->filter);
    track_init(&a->trk, now);
    ui_init(&a->ui, now);

    uint8_t blob[SETTINGS_BLOB_LEN];
    if (!hal_settings_load(blob, sizeof blob) || !settings_deserialize(&a->settings, blob))
        settings_defaults(&a->settings);
    apply_pwm(a);

    a->boot_ms = now;
    a->t_net_query = now;
    a->last_radar_ms = now;
    a->last_kick_ms = now;
    a->t_illum_sample = now - ILLUM_SAMPLE_MS;   /* sample on first poll */
    a->net = TUYA_NET_UNKNOWN;
    a->cfg_dirty = true;                          /* re-apply persisted settings at boot */
    a->cfg_not_before = now + RADAR_BOOT_DELAY_MS;
}

void app_radar_byte(app_t *a, uint8_t b, uint32_t now)
{
    switch (radar_parser_feed(&a->rp, b)) {
    case RADAR_EV_TARGET:
        a->target = a->rp.target;
        a->have_target = true;
        track_feed(&a->trk, &a->target, now);
        a->last_radar_ms = now;
        break;
    case RADAR_EV_ACK:
        cfg_on_ack(a, a->rp.ack_cmd, a->rp.ack_status, now);
        break;
    default:
        break;
    }
}

void app_tuya_byte(app_t *a, uint8_t b, uint32_t now)
{
    tuya_frame_t fr;
    if (tuya_parser_feed(&a->tp, b, &fr)) handle_frame(a, &fr, now);
}

static bool reports_allowed(const app_t *a, uint32_t now)
{
    if (a->net == TUYA_NET_PAIRED) {
        if (since(now, a->paired_at) < REPORT_DELAY_AFTER_PAIR_MS) return false;
    } else if (a->net == TUYA_NET_UNKNOWN) {
        if (since(now, a->boot_ms) < REPORT_ASSUME_PAIRED_AFTER_MS) return false;
    } else {
        return false;
    }
    return a->have_target || since(now, a->boot_ms) >= REPORT_WAIT_RADAR_MAX_MS;
}

static void illum_poll(app_t *a, uint32_t now)
{
    if (since(now, a->t_illum_sample) < ILLUM_SAMPLE_MS) return;
    a->t_illum_sample = now;
    uint32_t raw = hal_illuminance_raw();
    if (raw > ILLUM_ADC_FULL) raw = ILLUM_ADC_FULL;
    uint32_t lx = ((ILLUM_ADC_FULL - raw) * ILLUM_LX_MUL) >> ILLUM_LX_SHIFT;
    if (!a->illum_valid) { a->illum_acc = lx << ILLUM_EMA_SHIFT; a->illum_valid = true; }
    else a->illum_acc = a->illum_acc - (a->illum_acc >> ILLUM_EMA_SHIFT) + lx;
    a->illum_lx = a->illum_acc >> ILLUM_EMA_SHIFT;
    if (a->illum_lx > ILLUM_LX_MAX) a->illum_lx = ILLUM_LX_MAX;
}

void app_poll(app_t *a, uint32_t now)
{
    illum_poll(a, now);
    cfg_poll(a, now);
    ui_net_poll(a, now);

    if (a->save_pending && reached(now, a->save_at)) {
        uint8_t blob[SETTINGS_BLOB_LEN];
        settings_serialize(&a->settings, blob);
        hal_settings_store(blob, sizeof blob);
        a->save_pending = false;
    }

    /* Radar silent outside a config session: it may be stuck in config mode. */
    if (a->cfg_step == CFG_IDLE && since(now, a->last_radar_ms) >= RADAR_SILENCE_MS &&
        since(now, a->last_kick_ms) >= RADAR_SILENCE_MS) {
        uint8_t f[16];
        hal_radar_write(f, radar_build_exit_config(f));
        a->last_kick_ms = now;
    }

    if (reports_allowed(a, now)) {
        sensor_view_t v;
        app_view(a, &v);
        uint8_t mask = filter_step(&a->filter, &v, now);
        if (mask) report(a, mask, now);
    }
}
