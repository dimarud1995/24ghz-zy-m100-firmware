#include "minitest.h"
#include "tuya.h"

static int feed_all(tuya_parser_t *p, const uint8_t *d, unsigned n, tuya_frame_t *last)
{
    int hits = 0;
    for (unsigned i = 0; i < n; i++) if (tuya_parser_feed(p, d[i], last)) hits++;
    return hits;
}

static void test_checksum_and_build(void)
{
    /* doc example: network status "not paired" 55aa 02 N 02 0001 00 xx */
    uint8_t f[32];
    const uint8_t st = 0x00;
    uint16_t n = tuya_build_frame(f, sizeof f, 0x02, 0x0001, 0x02, &st, 1);
    const uint8_t want[] = {0x55,0xAA,0x02,0x00,0x01,0x02,0x00,0x01,0x00,0x05};
    CHECK_EQ(n, sizeof want); CHECK_MEM(f, want, sizeof want);
    CHECK_EQ(tuya_build_frame(f, 9, 0x02, 0, 0x02, &st, 1), 0);   /* cap respected */
}

static void test_parse(void)
{
    tuya_parser_t p; tuya_parser_init(&p);
    tuya_frame_t fr;
    const uint8_t q[] = {0x55,0xAA,0x02,0x12,0x34,0x01,0x00,0x00, 0x00};
    uint8_t good[sizeof q]; memcpy(good, q, sizeof q);
    good[8] = tuya_checksum(good, 8);

    const uint8_t junk[] = {0x00, 0x55, 0x00, 0xAA, 0x55};
    CHECK_EQ(feed_all(&p, junk, sizeof junk, &fr), 0);
    CHECK_EQ(feed_all(&p, good, sizeof good, &fr), 1);
    CHECK_EQ(fr.cmd, 0x01); CHECK_EQ(fr.seq, 0x1234); CHECK_EQ(fr.len, 0);

    uint8_t bad[sizeof good]; memcpy(bad, good, sizeof bad); bad[8] ^= 0xFF;
    CHECK_EQ(feed_all(&p, bad, sizeof bad, &fr), 0);
    CHECK_EQ(feed_all(&p, good, 4, &fr), 0);
    CHECK_EQ(feed_all(&p, good + 4, sizeof good - 4, &fr), 1);
    CHECK(p.frames_bad >= 1);

    /* oversized length is dropped, parser recovers */
    const uint8_t huge[] = {0x55,0xAA,0x02,0x00,0x00,0x04,0x7F,0xFF};
    CHECK_EQ(feed_all(&p, huge, sizeof huge, &fr), 0);
    CHECK_EQ(feed_all(&p, good, sizeof good, &fr), 1);
}

static void test_dp(void)
{
    uint8_t buf[32];
    uint16_t n = tuya_dp_put_int(buf, 107, TUYA_TYPE_VALUE, 450);
    const uint8_t v[] = {107, 0x02, 0x00, 0x04, 0x00, 0x00, 0x01, 0xC2};
    CHECK_EQ(n, 8); CHECK_MEM(buf, v, 8);
    n += tuya_dp_put_int(buf + n, 112, TUYA_TYPE_ENUM, 1);
    n += tuya_dp_put_int(buf + n, 1, TUYA_TYPE_BOOL, 7);
    CHECK_EQ(n, 18);

    uint16_t off = 0; tuya_dp_t dp;
    CHECK(tuya_dp_next(buf, n, &off, &dp)); CHECK_EQ(dp.id, 107); CHECK_EQ(tuya_dp_as_int(&dp), 450);
    CHECK(tuya_dp_next(buf, n, &off, &dp)); CHECK_EQ(dp.id, 112); CHECK_EQ(dp.type, TUYA_TYPE_ENUM);
    CHECK_EQ(tuya_dp_as_int(&dp), 1);
    CHECK(tuya_dp_next(buf, n, &off, &dp)); CHECK_EQ(tuya_dp_as_int(&dp), 1);
    CHECK(!tuya_dp_next(buf, n, &off, &dp));

    /* truncated unit is rejected */
    off = 0;
    CHECK(!tuya_dp_next(v, 7, &off, &dp));
}

void test_tuya(void)
{
    RUN(test_checksum_and_build);
    RUN(test_parse);
    RUN(test_dp);
}
