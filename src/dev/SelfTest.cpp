#include "dev/SelfTest.h"
#include "raylib.h"
#include <cstdarg>
#include <cstdio>

namespace {

int failures = 0;

void Check(const char* name, bool ok, const char* fmt, ...) {
    char    detail[256];
    va_list va;
    va_start(va, fmt);
    vsnprintf(detail, sizeof(detail), fmt, va);
    va_end(va);
    printf("%s  %-44s %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) failures++;
}

} // namespace

namespace SelfTest {

int Run() {
    SetTraceLogLevel(LOG_WARNING);
    failures = 0;

    SetRandomSeed(7);
    int a = GetRandomValue(0, 1000000), b = GetRandomValue(0, 1000000);
    SetRandomSeed(7);
    Check("seed repeats random sequence",
          a == GetRandomValue(0, 1000000) && b == GetRandomValue(0, 1000000), "%d %d", a, b);

    printf("%s (%d failed)\n", failures ? "SELFTEST FAILED" : "SELFTEST OK", failures);
    return failures;
}

} // namespace SelfTest
