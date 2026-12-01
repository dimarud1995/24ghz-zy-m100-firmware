/* Proactive-report policy (README "Report policy"). Pure logic: decides which sensor DPs are due. */
#ifndef FILTER_H
#define FILTER_H

#include <stdbool.h>
#include <stdint.h>

/* Z2M-facing values. */
enum { VIEW_STATE_NONE = 0, VIEW_STATE_PRESENCE = 1, VIEW_STATE_MOVE = 2 };

typedef struct {
    uint8_t  presence;      /* 0/1 */
    uint8_t  state;         /* VIEW_STATE_* */
    uint16_t distance_cm;
    uint32_t illum_lx;
} sensor_view_t;

enum {
    REP_PRESENCE = 1u << 0,
    REP_STATE    = 1u << 1,
    REP_DISTANCE = 1u << 2,
    REP_ILLUM    = 1u << 3,
    REP_SETTINGS = 1u << 4,
    REP_SENSORS  = REP_PRESENCE | REP_STATE | REP_DISTANCE | REP_ILLUM,
    REP_ALL      = REP_SENSORS | REP_SETTINGS,
};

typedef struct {
    bool          primed;       /* false → next step sends everything */
    sensor_view_t sent;
    uint32_t      t_distance;
    uint32_t      t_illum;
    uint32_t      t_full;
    uint8_t       cand_state;   /* flap-hold candidate */
    uint32_t      cand_since;
} filter_t;

void    filter_init(filter_t *f);
/* Force a full report on the next step (Z2M query, pairing). */
void    filter_request_full(filter_t *f);
/* Returns REP_* mask due now. Caller sends them, then calls filter_mark_sent with the same mask. */
uint8_t filter_step(filter_t *f, const sensor_view_t *now, uint32_t now_ms);
void    filter_mark_sent(filter_t *f, uint8_t mask, const sensor_view_t *now, uint32_t now_ms);

#endif
