#include "filter.h"
#include "config.h"

static uint32_t since(uint32_t now, uint32_t t) { return now - t; }  /* wrap-safe */
static uint32_t absdiff(uint32_t a, uint32_t b) { return a > b ? a - b : b - a; }

void filter_init(filter_t *f)
{
    uint8_t *raw = (uint8_t *)f;
    for (unsigned i = 0; i < sizeof(*f); i++) raw[i] = 0;
}

void filter_request_full(filter_t *f) { f->primed = false; }

static bool state_due(filter_t *f, uint8_t st, uint32_t now_ms)
{
    if (st == f->sent.state) { f->cand_state = st; return false; }
    /* none <-> anything is a presence edge: always immediate. */
    if (FILTER_STATE_FLAP_HOLD_MS == 0 || st == VIEW_STATE_NONE || f->sent.state == VIEW_STATE_NONE)
        return true;
    if (st != f->cand_state) { f->cand_state = st; f->cand_since = now_ms; return false; }
    uint32_t hold = FILTER_STATE_FLAP_HOLD_MS;   /* via variable: silences type-limits when 0 */
    return since(now_ms, f->cand_since) >= hold;
}

uint8_t filter_step(filter_t *f, const sensor_view_t *now, uint32_t now_ms)
{
    if (!f->primed || since(now_ms, f->t_full) >= FILTER_FULL_REFRESH_MS) return REP_ALL;

    uint8_t mask = 0;

    if (now->presence != f->sent.presence) mask |= REP_PRESENCE | REP_STATE | REP_DISTANCE;
    if (state_due(f, now->state, now_ms)) mask |= REP_STATE;

    if (!(mask & REP_DISTANCE) && now->distance_cm != f->sent.distance_cm) {
        if (now->distance_cm == 0 || f->sent.distance_cm == 0)   /* first fix or target left: at once */
            mask |= REP_DISTANCE;
        else if (absdiff(now->distance_cm, f->sent.distance_cm) >= FILTER_DISTANCE_MIN_DELTA_CM &&
                 since(now_ms, f->t_distance) >= FILTER_DISTANCE_MIN_INTERVAL_MS)
            mask |= REP_DISTANCE;
    }

    if (now->illum_lx != f->sent.illum_lx && since(now_ms, f->t_illum) >= FILTER_ILLUM_MIN_INTERVAL_MS) {
        uint32_t thr = f->sent.illum_lx * FILTER_ILLUM_MIN_DELTA_PCT / 100u;
        if (thr < FILTER_ILLUM_MIN_DELTA_LX) thr = FILTER_ILLUM_MIN_DELTA_LX;
        if (absdiff(now->illum_lx, f->sent.illum_lx) >= thr) mask |= REP_ILLUM;
    }
    return mask;
}

void filter_mark_sent(filter_t *f, uint8_t mask, const sensor_view_t *now, uint32_t now_ms)
{
    if (mask & REP_PRESENCE) f->sent.presence = now->presence;
    if (mask & REP_STATE)    { f->sent.state = now->state; f->cand_state = now->state; }
    if (mask & REP_DISTANCE) { f->sent.distance_cm = now->distance_cm; f->t_distance = now_ms; }
    if (mask & REP_ILLUM)    { f->sent.illum_lx = now->illum_lx; f->t_illum = now_ms; }
    if ((mask & REP_ALL) == REP_ALL) { f->primed = true; f->t_full = now_ms; }
}
