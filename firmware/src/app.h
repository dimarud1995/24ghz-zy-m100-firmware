/* Application glue: radar frames → filtered Tuya DP reports, HA settings → radar config. */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>

#include "filter.h"
#include "radar.h"
#include "settings.h"
#include "track.h"
#include "tuya.h"
#include "ui.h"

typedef enum { CFG_IDLE = 0, CFG_ENTER, CFG_PARAMS, CFG_SENS, CFG_EXIT } cfg_step_t;

typedef struct {
    radar_parser_t rp;
    tuya_parser_t  tp;
    filter_t       filter;
    settings_t     settings;

    uint32_t       boot_ms;

    /* radar */
    radar_target_t target;
    track_t        trk;           /* debounced state + distance */
    bool           have_target;
    uint32_t       last_radar_ms;
    uint32_t       last_kick_ms;

    /* illuminance */
    uint32_t       illum_acc;
    uint32_t       illum_lx;
    bool           illum_valid;
    uint32_t       t_illum_sample;

    /* tuya link */
    uint16_t       tx_seq;
    uint8_t        net;           /* TUYA_NET_* */
    uint32_t       paired_at;
    bool           net_seen;      /* module sent at least one 0x02 */
    bool           auto_pair_done;
    uint32_t       net_seen_at;
    uint32_t       t_net_query;

    /* status LED, buttons, PWM LEDs, DP 1/2 */
    ui_t           ui;

    /* radar config session */
    uint8_t        cfg_step;      /* cfg_step_t */
    uint8_t        cfg_tries;
    uint8_t        cfg_gate;      /* CFG_SENS: gate being written, 1..max_gate */
    uint16_t       cfg_wait_cmd;
    uint32_t       cfg_sent_at;
    bool           cfg_dirty;
    bool           cfg_failed;
    uint32_t       cfg_not_before;

    /* persistence */
    bool           save_pending;
    uint32_t       save_at;

    /* stats */
    uint32_t       reports_sent;  /* 0x06 frames */
    uint32_t       cfg_sessions_ok;
    uint32_t       cfg_sessions_failed;
} app_t;

void app_init(app_t *a, uint32_t now_ms);
void app_radar_byte(app_t *a, uint8_t b, uint32_t now_ms);
void app_tuya_byte(app_t *a, uint8_t b, uint32_t now_ms);
void app_poll(app_t *a, uint32_t now_ms);

/* Current Z2M-facing view (exposed for tests). */
void app_view(const app_t *a, sensor_view_t *v);

#endif
