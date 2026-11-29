/* Radar target → debounced Z2M view (state + distance). Pure logic, host-tested.
 *  anyone <-> nobody : must hold TRACK_PRESENCE_DEBOUNCE_MS (0.5 s)
 *  move   <-> still  : must hold TRACK_MOVE_STATIC_DEBOUNCE_MS (5 s)
 *  distance          : stock method (dump 0x0800412C): still-target distance from frames with
 *                      energy >= TRACK_DIST_MIN_ENERGY, mode of TRACK_DIST_SAMPLES, needs >= 2 votes. */
#ifndef TRACK_H
#define TRACK_H

#include <stdbool.h>
#include <stdint.h>
#include "radar.h"

#define TRACK_DIST_SAMPLES 5u

typedef struct {
    uint8_t  state;              /* VIEW_STATE_* (stable) */
    uint16_t distance_cm;        /* 0 while nobody */

    bool     pres_cand;          /* presence candidate + since */
    uint32_t pres_since;
    uint8_t  kind_cand;          /* move/still candidate + since */
    uint32_t kind_since;
    uint8_t  last_kind;          /* class of the latest frame */

    uint16_t dist_buf[TRACK_DIST_SAMPLES];
    uint8_t  dist_n;
} track_t;

void track_init(track_t *t, uint32_t now);
void track_feed(track_t *t, const radar_target_t *tg, uint32_t now);

#endif
