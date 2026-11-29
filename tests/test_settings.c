#include "minitest.h"
#include "settings.h"

static void test_gate_mapping(void)
{
    /* HA max_range steps 1.5..5.5 m → round(cm/75), clamp 2..6 */
    CHECK_EQ(settings_range_to_gate(150), 2);
    CHECK_EQ(settings_range_to_gate(250), 3);
    CHECK_EQ(settings_range_to_gate(350), 5);
    CHECK_EQ(settings_range_to_gate(450), 6);
    CHECK_EQ(settings_range_to_gate(550), 6);
    CHECK_EQ(settings_range_to_gate(0), 2);
}

static void test_sensitivity_stock(void)
{
    /* stock 0x08004350: radar value = HA value * 10 */
    CHECK_EQ(settings_motion_to_radar(1), 10);
    CHECK_EQ(settings_motion_to_radar(7), 70);
    CHECK_EQ(settings_presence_to_radar(10), 100);
    CHECK_EQ(settings_presence_to_radar(42), 100);   /* clamped */
}

static void test_blob_roundtrip(void)
{
    settings_t a, b;
    settings_defaults(&a);
    a.max_range_cm = 350; a.presence_timeout_s = 120; a.motion_sens = 2; a.presence_sens = 9;
    a.illum_thr_max = 1234; a.illum_thr_min = -5;
    uint8_t blob[SETTINGS_BLOB_LEN];
    settings_serialize(&a, blob);
    CHECK(settings_deserialize(&b, blob));
    CHECK(settings_equal(&a, &b));

    blob[5] ^= 0x01;                         /* corrupt → rejected */
    CHECK(!settings_deserialize(&b, blob));
    uint8_t erased[SETTINGS_BLOB_LEN];
    memset(erased, 0xFF, sizeof erased);
    CHECK(!settings_deserialize(&b, erased));
}

static void test_clamp(void)
{
    settings_t s = {9999, 0, 0, 77, 0, 0};
    settings_clamp(&s);
    CHECK_EQ(s.max_range_cm, 550); CHECK_EQ(s.presence_timeout_s, 1);
    CHECK_EQ(s.motion_sens, 1);    CHECK_EQ(s.presence_sens, 10);
}

void test_settings(void)
{
    RUN(test_gate_mapping);
    RUN(test_sensitivity_stock);
    RUN(test_blob_roundtrip);
    RUN(test_clamp);
}
