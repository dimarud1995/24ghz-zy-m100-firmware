#ifndef MINITEST_H
#define MINITEST_H

#include <stdio.h>
#include <string.h>

extern int mt_run, mt_failed;

#define CHECK(c) do { mt_run++; if (!(c)) { mt_failed++; \
    printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); mt_run++; \
    if (_a != _b) { mt_failed++; printf("  FAIL %s:%d: %s == %s (%lld != %lld)\n", \
    __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

#define CHECK_MEM(a, b, n) do { mt_run++; if (memcmp((a), (b), (n)) != 0) { mt_failed++; \
    printf("  FAIL %s:%d: memory %s != %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

#define RUN(fn) do { printf("%s\n", #fn); fn(); } while (0)

#endif
