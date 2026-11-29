#include "track.h"
#include "config.h"
#include "filter.h"

static uint32_t since(uint32_t now, uint32_t t) { return now - t; }

static uint8_t kind_of(uint8_t radar_state)
{
    switch (radar_state) {
    case RADAR_STATE_STATIC: return VIEW_STATE_PRESENCE;
    case RADAR_STATE_MOVING:
    case RADAR_STATE_BOTH:   return VIEW_STATE_MOVE;
    default:                 return VIEW_STATE_NONE;
    }
}

void track_init(track_t *t, uint32_t now)
{
    uint8_t *raw = (uint8_t *)t;
    for (unsigned i = 0; i < sizeof(*t); i++) raw[i] = 0;
    t->pres_since = t->kind_since = now;
}

/* Most frequent value (ties → smaller), or 0 if no value appears twice. Mirrors stock. */
static uint16_t mode_of(const uint16_t *v, unsigned n)
{
    unsigned best_cnt = 0; uint16_t best = 0;
    for (unsigned i = 0; i < n; i++) {
        unsigned c = 0;
        for (unsigned j = 0; j < n; j++) c += (v[j] == v[i]);
        if (c > best_cnt || (c == best_cnt && v[i] < best)) { best_cnt = c; best = v[i]; }
    }
    return best_cnt >= 2 ? best : 0;
}

void track_feed(track_t *t, const radar_target_t *tg, uint32_t now)
{
    uint8_t kind = kind_of(tg->state);
    bool present = kind != VIEW_STATE_NONE;
    if (present) t->last_kind = kind;

    /* anyone <-> nobody */
    if (present != t->pres_cand) { t->pres_cand = present; t->pres_since = now; }
    bool stable_present = t->state != VIEW_STATE_NONE;
    if (t->pres_cand != stable_present &&
        since(now, t->pres_since) >= TRACK_PRESENCE_DEBOUNCE_MS) {
        if (t->pres_cand) {
            t->state = t->last_kind;
            t->kind_cand = t->last_kind; t->kind_since = now;
        } else {
            t->state = VIEW_STATE_NONE;
            t->distance_cm = 0; t->dist_n = 0;
        }
        stable_present = t->pres_cand;
    }

    /* move <-> still, only while someone is there */
    if (stable_present && present) {
        if (kind != t->kind_cand) { t->kind_cand = kind; t->kind_since = now; }
        uint32_t hold = TRACK_MOVE_STATIC_DEBOUNCE_MS;
        if (t->kind_cand != t->state && since(now, t->kind_since) >= hold) t->state = t->kind_cand;
    }

    /* distance */
    if (present && tg->static_energy >= TRACK_DIST_MIN_ENERGY) {
        t->dist_buf[t->dist_n++] = tg->static_cm;
        if (t->dist_n == TRACK_DIST_SAMPLES) {
            t->dist_n = 0;
            uint16_t m = mode_of(t->dist_buf, TRACK_DIST_SAMPLES);
            if (m && stable_present) t->distance_cm = m;
        }
    }
}
