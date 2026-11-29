// engine/time_scale.h - the Time line: 1 ms .. 10 s on a piecewise logarithmic scale,
// and the note values marked on it.
//
// The Time parameter is a position 0..1 on the line. Inside each segment the scale is
// logarithmic; the edges are compressed so that 50 ms .. 4 s gets 68 % of the travel:
//
//   1 ms -> 0 %   10 ms -> 8 %   50 ms -> 20 %   4 s -> 88 %   10 s -> 100 %
//
// With Grid = Sync, Time snaps to the nearest note value (straight, dotted or triplet,
// 1/64 .. 4/1) at the current tempo. Marks outside 1 ms .. 10 s are skipped.

#ifndef ECHOLINE_TIME_SCALE_H
#define ECHOLINE_TIME_SCALE_H

#include <cmath>
#include <cstdio>

namespace echoline {

constexpr int   kNumSegments = 4;
constexpr float kSegMs[kNumSegments + 1]  = {1.0f, 10.0f, 50.0f, 4000.0f, 10000.0f};
constexpr float kSegPos[kNumSegments + 1] = {0.0f, 0.08f, 0.20f, 0.88f, 1.0f};
constexpr float kMinMs = 1.0f, kMaxMs = 10000.0f;

inline float positionOfMs(float ms)
{
    if (ms <= kMinMs) return 0.0f;
    if (ms >= kMaxMs) return 1.0f;
    for (int i = 0; i < kNumSegments; ++i)
        if (ms <= kSegMs[i + 1])
            return kSegPos[i] + (kSegPos[i + 1] - kSegPos[i]) * std::log(ms / kSegMs[i]) / std::log(kSegMs[i + 1] / kSegMs[i]);
    return 1.0f;
}

inline float msOfPosition(float p)
{
    if (p <= 0.0f) return kMinMs;
    if (p >= 1.0f) return kMaxMs;
    for (int i = 0; i < kNumSegments; ++i)
        if (p <= kSegPos[i + 1])
            return kSegMs[i] * std::pow(kSegMs[i + 1] / kSegMs[i], (p - kSegPos[i]) / (kSegPos[i + 1] - kSegPos[i]));
    return kMaxMs;
}

// The marks: 9 straight values (1/64 .. 4/1), each also dotted and triplet.
enum MarkKind { kStraight = 0, kDotted = 1, kTriplet = 2 };
constexpr int   kNumBases = 9;
constexpr float kBaseWholeNotes[kNumBases] = {1.0f / 64, 1.0f / 32, 1.0f / 16, 1.0f / 8, 1.0f / 4, 1.0f / 2, 1.0f, 2.0f, 4.0f};
constexpr float kKindFactor[3] = {1.0f, 1.5f, 2.0f / 3.0f};
constexpr int   kNumMarks = kNumBases * 3;

struct Mark { int base = 0; int kind = 0; float ms = 0.0f; };

inline float markMs(int base, int kind, float bpm)
{
    const float beats = 4.0f * kBaseWholeNotes[base] * kKindFactor[kind];   // quarter notes
    return beats * 60000.0f / bpm;
}

// The mark nearest to `ms` on the line (in position), or false if none is in range.
inline bool nearestMark(float ms, float bpm, Mark& out)
{
    const float p = positionOfMs(ms);
    float best = 1e9f;
    bool found = false;
    for (int b = 0; b < kNumBases; ++b)
        for (int k = 0; k < 3; ++k)
        {
            const float m = markMs(b, k, bpm);
            if (m < kMinMs || m > kMaxMs) continue;
            const float d = std::fabs(positionOfMs(m) - p);
            if (d < best) { best = d; out.base = b; out.kind = k; out.ms = m; found = true; }
        }
    return found;
}

// Name of a mark, e.g. "1/8", "1/8D", "1/16T", "2/1".
inline void markName(const Mark& m, char* buf, int size)
{
    const float w = kBaseWholeNotes[m.base];
    const char* suffix = m.kind == kDotted ? "D" : (m.kind == kTriplet ? "T" : "");
    if (w >= 1.0f) std::snprintf(buf, (size_t)size, "%d/1%s", (int)w, suffix);
    else           std::snprintf(buf, (size_t)size, "1/%d%s", (int)std::lround(1.0f / w), suffix);
}

// "12.5 ms", "375 ms", "3.20 s"
inline void formatMs(float ms, char* buf, int size)
{
    if (ms < 100.0f)       std::snprintf(buf, (size_t)size, "%.1f ms", (double)ms);
    else if (ms < 1000.0f) std::snprintf(buf, (size_t)size, "%d ms", (int)std::lround(ms));
    else                   std::snprintf(buf, (size_t)size, "%.2f s", (double)(ms * 0.001f));
}

} // namespace echoline

#endif // ECHOLINE_TIME_SCALE_H
