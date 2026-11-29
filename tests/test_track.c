#include "minitest.h"
#include "config.h"
#include "filter.h"
#include "track.h"

static track_t t;
static uint32_t now;

static void frames(uint8_t state, uint16_t static_cm, uint8_t energy, uint32_t ms)
{
    radar_target_t tg = {state, static_cm, 60, static_cm, energy};
    for (uint32_t e = 0; e < ms; e += 100) { track_feed(&t, &tg, now); now += 100; }
}

static void test_presence_half_second(void)
{
    now = 0; track_init(&t, now);
    frames(RADAR_STATE_MOVING, 200, 60, 400);
    CHECK_EQ(t.state, VIEW_STATE_NONE);                 /* 0.4 s: not yet */
    frames(RADAR_STATE_MOVING, 200, 60, 200);
    CHECK_EQ(t.state, VIEW_STATE_MOVE);                 /* ≥ 0.5 s */
    frames(RADAR_STATE_NONE, 0, 0, 400);
    CHECK_EQ(t.state, VIEW_STATE_MOVE);
    frames(RADAR_STATE_NONE, 0, 0, 200);
    CHECK_EQ(t.state, VIEW_STATE_NONE);
    CHECK_EQ(t.distance_cm, 0);
}

static void test_move_still_flicker(void)
{
    now = 0; track_init(&t, now);
    frames(RADAR_STATE_MOVING, 200, 60, 600);
    CHECK_EQ(t.state, VIEW_STATE_MOVE);
    /* radar flips move/still 5×/s for 20 s: reported state must not change */
    for (int i = 0; i < 100; i++) {
        frames(RADAR_STATE_STATIC, 200, 60, 100);
        frames(RADAR_STATE_MOVING, 200, 60, 100);
        CHECK_EQ(t.state, VIEW_STATE_MOVE);
    }
    /* flicker into presence detection from nobody still counts as present after 0.5 s */
    now = 0; track_init(&t, now);
    for (int i = 0; i < 3; i++) { frames(RADAR_STATE_STATIC, 200, 60, 100); frames(RADAR_STATE_MOVING, 200, 60, 100); }
    CHECK(t.state != VIEW_STATE_NONE);
}

static void test_move_to_still_after_5s(void)
{
    now = 0; track_init(&t, now);
    frames(RADAR_STATE_MOVING, 200, 60, 600);
    frames(RADAR_STATE_STATIC, 200, 60, 4900);
    CHECK_EQ(t.state, VIEW_STATE_MOVE);
    frames(RADAR_STATE_STATIC, 200, 60, 200);
    CHECK_EQ(t.state, VIEW_STATE_PRESENCE);
    frames(RADAR_STATE_BOTH, 200, 60, 5100);          /* moving+still counts as move */
    CHECK_EQ(t.state, VIEW_STATE_MOVE);
}

static void test_distance_mode(void)
{
    now = 0; track_init(&t, now);
    frames(RADAR_STATE_STATIC, 150, 60, 1000);
    CHECK_EQ(t.distance_cm, 150);
    /* one outlier per window does not move it */
    radar_target_t a = {RADAR_STATE_STATIC, 0, 0, 225, 60}, b = {RADAR_STATE_STATIC, 0, 0, 900, 60};
    track_feed(&t, &a, now); track_feed(&t, &a, now); track_feed(&t, &b, now);
    track_feed(&t, &a, now); track_feed(&t, &a, now);
    CHECK_EQ(t.distance_cm, 225);
    /* weak echoes (energy < 50) are ignored */
    frames(RADAR_STATE_STATIC, 600, TRACK_DIST_MIN_ENERGY - 1, 2000);
    CHECK_EQ(t.distance_cm, 225);
    /* all different → no vote, keep last */
    for (uint16_t d = 300; d < 800; d += 100) { radar_target_t c = {RADAR_STATE_STATIC, 0, 0, d, 60}; track_feed(&t, &c, now); }
    CHECK_EQ(t.distance_cm, 225);
}

void test_track(void)
{
    RUN(test_presence_half_second);
    RUN(test_move_still_flicker);
    RUN(test_move_to_still_after_5s);
    RUN(test_distance_mode);
}
