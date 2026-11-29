#include "minitest.h"

int mt_run, mt_failed;

void test_radar(void);
void test_tuya(void);
void test_filter(void);
void test_settings(void);
void test_app(void);
void test_track(void);
void test_ui(void);

int main(void)
{
    test_radar();
    test_tuya();
    test_filter();
    test_settings();
    test_track();
    test_ui();
    test_app();
    printf("\n%d checks, %d failed\n", mt_run, mt_failed);
    return mt_failed ? 1 : 0;
}
