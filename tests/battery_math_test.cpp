// Host checks for battery_math.h. No board, no Arduino:
//   g++ -std=c++17 -I. tests/battery_math_test.cpp -o /tmp/battery_math_test && /tmp/battery_math_test
#include <cstdio>

#include "battery_math.h"

static int failures = 0;

static void check(const char* name, bool ok, const char* detail = "") {
    if (!ok) ++failures;
    std::printf("%s - %s%s%s\n", ok ? "PASS" : "FAIL", name, *detail ? ": " : "", detail);
}

// What the sketch used to run. Arduino's map() takes and returns long, so every value was
// truncated first: (long)(4.2f * 100) is 419, not 420, which narrowed the range to 119.
static long oldMapPercent(float voltage, float minVolt, float maxVolt) {
    const long x = (long)(voltage * 100);
    const long inMin = (long)(minVolt * 100);
    const long inMax = (long)(maxVolt * 100);
    return (x - inMin) * 100 / (inMax - inMin);
}

int main() {
    const float minV = 3.0f, maxV = 4.2f, maxKm = 200.0f;

    // The defect, measured: the old expression read high because 4.2 * 100 truncated to 419.
    check("old integer map read 4.00 V as 84 %", oldMapPercent(4.00f, minV, maxV) == 84);
    check("old integer map read 3.85 V as 71 %", oldMapPercent(3.85f, minV, maxV) == 71);

    const float p400 = battery::percentFromVoltage(4.00f, minV, maxV);
    check("4.00 V is 83.3 %", p400 > 83.2f && p400 < 83.4f);
    const float p385 = battery::percentFromVoltage(3.85f, minV, maxV);
    check("3.85 V is 70.8 %", p385 > 70.7f && p385 < 70.9f);
    check("a full pack is exactly 100 %", battery::percentFromVoltage(4.2f, minV, maxV) == 100.0f);
    check("an empty pack is 0 %", battery::percentFromVoltage(3.0f, minV, maxV) == 0.0f);
    check("above full clamps to 100 %", battery::percentFromVoltage(4.4f, minV, maxV) == 100.0f);
    check("below empty clamps to 0 %", battery::percentFromVoltage(2.6f, minV, maxV) == 0.0f);
    check("a 0.01 V step moves less than one percent", battery::percentFromVoltage(3.86f, minV, maxV) - p385 < 1.0f);
    check("half a pack is half the range", battery::distanceFromPercent(50.0f, maxKm) == 100.0f);
    check("distance clamps with the percentage", battery::distanceFromPercent(140.0f, maxKm) == 200.0f);
    check("4.25 V reads as charging", battery::isCharging(4.25f, maxV));
    check("4.20 V does not", !battery::isCharging(4.2f, maxV));
    check("a degenerate range returns 0, no divide by zero", battery::percentFromVoltage(4.0f, 4.2f, 4.2f) == 0.0f);

    std::printf("\n%d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
