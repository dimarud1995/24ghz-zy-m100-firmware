#include "config.h"
#include "filter.h"
#include "minitest.h"

static sensor_view_t V(uint8_t pres, uint8_t st, uint16_t d, uint32_t lx)
{
    sensor_view_t v = {pres, st, d, lx};
    return v;
}

static uint8_t step(filter_t *f, sensor_view_t v, uint32_t t)
{
    uint8_t m = filter_step(f, &v, t);
    if (m) filter_mark_sent(f, m, &v, t);
    return m;
}

static void test_first_is_full(void)
{
    filter_t f; filter_init(&f);
    CHECK_EQ(step(&f, V(0, 0, 0, 10), 1000), REP_ALL);
    CHECK_EQ(step(&f, V(0, 0, 0, 10), 1100), 0);
}

static void test_presence_immediate(void)
{
    filter_t f; filter_init(&f);
    step(&f, V(0, VIEW_STATE_NONE, 0, 10), 0);
    CHECK_EQ(step(&f, V(1, VIEW_STATE_MOVE, 210, 10), 100), REP_PRESENCE | REP_STATE | REP_DISTANCE);
    CHECK_EQ(step(&f, V(0, VIEW_STATE_NONE, 0, 10), 200), REP_PRESENCE | REP_STATE | REP_DISTANCE);
}

static void test_distance_rules(void)
{
    filter_t f; filter_init(&f);
    step(&f, V(1, VIEW_STATE_MOVE, 200, 10), 0);
    CHECK_EQ(step(&f, V(1, VIEW_STATE_MOVE, 250, 10), 1000), 0);                       /* < 5 s */
    CHECK_EQ(step(&f, V(1, VIEW_STATE_MOVE, 220, 10), 6000), 0);                       /* < 30 cm */
    CHECK_EQ(step(&f, V(1, VIEW_STATE_MOVE, 231, 10), 6000), REP_DISTANCE);            /* both met */
    CHECK_EQ(step(&f, V(1, VIEW_STATE_MOVE, 300, 10), 7000), 0);
    CHECK_EQ(step(&f, V(1, VIEW_STATE_MOVE, 300, 10), 11000), REP_DISTANCE);           /* deferred, then sent */
}

static void test_state_flip(void)
{
    filter_t f; filter_init(&f);
    step(&f, V(1, VIEW_STATE_MOVE, 200, 10), 0);
    uint8_t m = step(&f, V(1, VIEW_STATE_PRESENCE, 200, 10), 100);
    if (FILTER_STATE_FLAP_HOLD_MS == 0) CHECK_EQ(m, REP_STATE);
    else CHECK_EQ(m, 0);
}

static void test_illuminance(void)
{
    filter_t f; filter_init(&f);
    step(&f, V(0, 0, 0, 100), 0);
    CHECK_EQ(step(&f, V(0, 0, 0, 150), 5000), 0);            /* < 10 s */
    CHECK_EQ(step(&f, V(0, 0, 0, 115), 11000), 0);           /* +15 < 20 % of 100 */
    CHECK_EQ(step(&f, V(0, 0, 0, 121), 11000), REP_ILLUM);
    CHECK_EQ(step(&f, V(0, 0, 0, 3), 200000), REP_ILLUM);    /* big drop */
    CHECK_EQ(step(&f, V(0, 0, 0, 7), 300000), 0);            /* +4 < 5 lx floor */
}

static void test_full_refresh(void)
{
    filter_t f; filter_init(&f);
    step(&f, V(0, 0, 0, 10), 0);
    CHECK_EQ(step(&f, V(0, 0, 0, 10), FILTER_FULL_REFRESH_MS - 1), 0);
    CHECK_EQ(step(&f, V(0, 0, 0, 10), FILTER_FULL_REFRESH_MS), REP_ALL);
    filter_request_full(&f);
    CHECK_EQ(step(&f, V(0, 0, 0, 10), FILTER_FULL_REFRESH_MS + 5), REP_ALL);
}

static void test_wraparound(void)
{
    filter_t f; filter_init(&f);
    uint32_t t0 = 0xFFFFF000u;
    step(&f, V(1, VIEW_STATE_MOVE, 200, 10), t0);
    CHECK_EQ(step(&f, V(1, VIEW_STATE_MOVE, 300, 10), t0 + 6000), REP_DISTANCE);       /* crosses 2^32 */
}

void test_filter(void)
{
    RUN(test_first_is_full);
    RUN(test_presence_immediate);
    RUN(test_distance_rules);
    RUN(test_state_flip);
    RUN(test_illuminance);
    RUN(test_full_refresh);
    RUN(test_wraparound);
}
