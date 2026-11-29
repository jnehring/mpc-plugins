// modes/common.h - what every DJ Effects mode shares: the Macro mapping, the
// block a mode processes, and the mode interface.
//
// The main plugin (DJEffects.cpp) cuts the host's buffer into chunks of at most
// kChunk frames, smooths Macro and Character per sample, and hands each chunk to
// the active mode (and, during a mode change, to the previous one too).

#ifndef DJFX_MODES_COMMON_H
#define DJFX_MODES_COMMON_H

#include "dsp/math.h"
#include "dsp/tempo.h"

#include <cmath>

namespace djfx {

using namespace mpc::dsp;

constexpr int   kChunk         = 64;      // frames per mode call
constexpr int   kControlEvery  = 16;      // frames between filter coefficient updates
constexpr float kDeadZone      = 0.03f;   // |Macro| below this: the mode adds nothing new
constexpr float kWetFadeTravel = 0.05f;   // travel over which a mode's wet signal fades in

// How far past the dead zone the knob is: 0 inside it, 1 at either end.
inline float travelOf(float macro)
{
    const float a = std::fabs(macro);
    return a <= kDeadZone ? 0.0f : (a - kDeadZone) / (1.0f - kDeadZone);
}

// 0..1 over the first kWetFadeTravel of travel: fades a wet signal in without a step.
inline float wetFade(float travel) { return clamp(travel * (1.0f / kWetFadeTravel), 0.0f, 1.0f); }

// Exponential sweep from `from` to `to` (Hz) as t goes 0..1.
inline float sweepHz(float from, float to, float t) { return from * std::pow(to / from, t); }

inline float smoothstep(float t) { t = clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// One chunk of audio plus the control values for it.
struct Block
{
    const float* inL = nullptr;
    const float* inR = nullptr;
    float* outL = nullptr;          // never aliases inL / inR
    float* outR = nullptr;
    int n = 0;                      // 1..kChunk
    const float* macro = nullptr;   // per frame, -1..+1, smoothed
    float character = 0.3f;         // 0..1, smoothed (value at the end of the chunk)
    float beats = 0.5f;             // the Beat parameter in quarter notes
    double bpm = 120.0;
    double ppq = 0.0;               // song position at the chunk's first frame (valid when ppqValid)
    bool ppqValid = false;
    bool playing = false;
    float sampleRate = 44100.0f;
};

class Mode
{
public:
    virtual ~Mode() = default;
    // Allocates (delay lines). Called from Plugin::prepare only.
    virtual void prepare(double sampleRate) = 0;
    // Clears all state. Called when the mode becomes active and from Plugin::reset.
    virtual void reset() = 0;
    // Must write every frame of outL / outR.
    virtual void process(const Block& b) = 0;
};

// Copies the input through: used when nothing is left to do.
inline void passThrough(const Block& b)
{
    for (int i = 0; i < b.n; ++i) { b.outL[i] = b.inL[i]; b.outR[i] = b.inR[i]; }
}

// True when every sample of the chunk is below `threshold` in magnitude (a tail has died away).
inline bool isSilent(const float* l, const float* r, int n, float threshold = 1.0e-6f)
{
    for (int i = 0; i < n; ++i)
        if (std::fabs(l[i]) > threshold || std::fabs(r[i]) > threshold) return false;
    return true;
}

} // namespace djfx

#endif // DJFX_MODES_COMMON_H
