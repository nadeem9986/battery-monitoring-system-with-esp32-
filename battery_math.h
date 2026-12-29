#pragma once

// Battery maths for the monitor sketch, kept free of Arduino headers so the numbers can be
// checked on a normal machine: see tests/battery_math_test.cpp.
//
// The sketch used to compute the percentage with Arduino's map(), which takes and returns
// long. map(voltage * 100, minVolt * 100, maxVolt * 100, 0, 100) therefore truncated: a pack
// at 3.85 V read 70 % instead of 70.8 %, and every 0.01 V step moved the bar by 0.83 %.

namespace battery {

inline float clampFloat(float value, float low, float high) {
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

// Linear 0..100 % between an empty and a full pack, clamped at both ends.
inline float percentFromVoltage(float voltage, float minVolt, float maxVolt) {
    if (maxVolt <= minVolt) return 0.0f;
    const float percent = (voltage - minVolt) / (maxVolt - minVolt) * 100.0f;
    return clampFloat(percent, 0.0f, 100.0f);
}

// Remaining range, scaled from the percentage.
inline float distanceFromPercent(float percent, float maxDistance) {
    return clampFloat(percent, 0.0f, 100.0f) / 100.0f * maxDistance;
}

// A pack only sits above its full-charge voltage while it is on the charger.
inline bool isCharging(float voltage, float maxVolt) {
    return voltage > maxVolt;
}

}  // namespace battery
