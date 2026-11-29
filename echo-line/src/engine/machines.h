// engine/machines.h - the six delay machines: how each one reads the delay memory when
// Time changes, how it modulates the read position, and how it colours each repeat.
//
//   machine   read when Time changes                    colour (Color 1..4)
//   Digital   two heads crossfade (pitch stays)         Mod, Diffuse, Drive, Fade
//   Tape      the head glides (pitch follows), inertia  Wobble, Saturation, Age, Motor
//   BBD       the clock glides (pitch follows)          Chorus, Drive, Age, Glide
//   Lo-Fi     the clock glides (pitch follows)          Bits, Rate, Warble, Glide
//   Reverse   reversed chunks of length Time            Mod, Swell, Forward, Fade
//   Shimmer   two heads crossfade; a pitch shifter      Interval, Amount, Diffuse, Fade
//             in the loop raises every repeat
//
// Everything here is per channel and allocation free after prepare().

#ifndef ECHOLINE_MACHINES_H
#define ECHOLINE_MACHINES_H

#include "ring.h"
#include "dsp/math.h"
#include "dsp/svf.h"

#include <cmath>
#include <cstdint>

namespace echoline {

using namespace mpc::dsp;

enum Machine { kDigital = 0, kTape, kBBD, kLoFi, kReverse, kShimmer, kNumMachines };

constexpr int kShimmerIntervals[7] = {-12, -5, 5, 7, 12, 19, 24};
inline int shimmerInterval(float color01)
{
    int i = (int)(color01 * 7.0f);
    return kShimmerIntervals[i < 0 ? 0 : (i > 6 ? 6 : i)];
}

// Small fast random generator (xorshift), deterministic per channel.
struct Rand
{
    uint32_t s = 0x12345678u;
    float bipolar() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(int32_t)s * (1.0f / 2147483648.0f); }
    float unit() { return bipolar() * 0.5f + 0.5f; }
};

// A Schroeder allpass with a fixed maximum length.
struct Allpass
{
    static constexpr int kMax = 512;
    float buf[kMax] = {};
    int len = 100, pos = 0;
    void reset() { for (float& v : buf) v = 0.0f; pos = 0; }
    float process(float x, float g)
    {
        const float d = buf[pos];
        const float y = -g * x + d;
        buf[pos] = x + g * y;
        if (++pos >= len) pos = 0;
        return y;
    }
};

struct Diffuser
{
    Allpass ap[4];
    void setup(int channel)
    {
        static const int L[4] = {142, 107, 379, 277}, R[4] = {151, 113, 389, 263};
        for (int i = 0; i < 4; ++i) ap[i].len = channel == 0 ? L[i] : R[i];
    }
    void reset() { for (Allpass& a : ap) a.reset(); }
    float process(float x, float amount)
    {
        const float g = 0.45f + 0.25f * amount;
        float y = x;
        for (Allpass& a : ap) y = a.process(y, g);
        return x + amount * (y - x);
    }
};

// ---------------------------------------------------------------------------------------
// Reading the delay memory
// ---------------------------------------------------------------------------------------

// Two heads: a change of time crossfades from the old head to the new one (pitch stays).
// After each crossfade the head rests for a while (at least 40 ms), so a Time knob that
// keeps moving gives steps of steady pitch instead of one long bend.
struct HeadReader
{
    float dA = 4410.0f, dB = 4410.0f, x = 1.0f, step = 0.0f;
    int rest = 0;
    void snap(float d) { dA = dB = d; x = 1.0f; step = 0.0f; rest = 0; }
    float current() const { return x >= 1.0f ? dB : dA + x * (dB - dA); }
    void update(float target, float fadeSamples, float sr)
    {
        if (rest > 0) { --rest; return; }
        if (x >= 1.0f && std::fabs(target - dB) > 0.5f)
        {
            dA = dB; dB = target; x = 0.0f;
            step = 1.0f / (fadeSamples < 1.0f ? 1.0f : fadeSamples);
            rest = (int)(fadeSamples + std::fmax(0.04f * sr, fadeSamples));
        }
    }
    float read(const Ring& r, float mod)
    {
        if (x >= 1.0f) return r.read(dB + mod);
        const float a = r.read(dA + mod), b = r.read(dB + mod);
        const float y = a + x * (b - a);
        x += step;
        if (x >= 1.0f) { x = 1.0f; dA = dB; }
        return y;
    }
};

// One head that glides to the new time (the pitch bends while it moves).
constexpr float kMaxGlideRate = 0.8f;   // the pitch moves at most -28 st .. +9 st while gliding

struct GlideReader
{
    float d = 4410.0f, coef = 1.0f;
    void snap(float v) { d = v; }
    float current() const { return d; }
    void setTime(float seconds, float sr) { const float n = seconds * sr; coef = n <= 1.0f ? 1.0f : 1.0f - std::exp(-1.0f / n); }
    float read(const Ring& r, float target, float mod)
    {
        // Like a tape motor: it follows the new time quickly, but its speed has a limit
        // (the head moves at most 0.8 samples per sample), so a big jump is a long, clearly
        // audible swoop rather than a jump through reverse.
        float step = coef * (target - d);
        if (step > kMaxGlideRate) step = kMaxGlideRate;
        if (step < -kMaxGlideRate) step = -kMaxGlideRate;
        d += step;
        return r.read(d + mod);
    }
};

// Reversed chunks: two heads, half a chunk apart, each sweeping backwards through the last
// 2 x L samples while a window fades it in and out. L follows Time at each chunk start.
struct ReverseReader
{
    float L = 4410.0f, Lnext = 4410.0f, p = 0.0f;
    void snap(float d) { L = Lnext = d; p = 0.0f; }
    float window(float q, float swell) const
    {
        const float hann = 0.5f - 0.5f * std::cos(6.2831853f * q);
        const float rise = q < 0.85f ? (q / 0.85f) * (q / 0.85f) : (1.0f - q) / 0.15f;
        return hann + swell * (rise - hann);
    }
    float read(const Ring& r, float target, float swell, float mod)
    {
        Lnext = target;
        p += 1.0f / L;
        if (p >= 1.0f) { p -= 1.0f; L = Lnext; }
        float q = p + 0.5f; if (q >= 1.0f) q -= 1.0f;
        const float a = r.read(1.0f + 2.0f * p * L + mod);
        const float b = r.read(1.0f + 2.0f * q * L + mod);
        const float norm = 1.0f / (1.0f - 0.28f * swell);
        return (a * window(p, swell) + b * window(q, swell)) * norm;
    }
};

// ---------------------------------------------------------------------------------------
// Per-channel machine state: modulation, colour, readers
// ---------------------------------------------------------------------------------------
struct MachineState
{
    // readers
    HeadReader heads, fwd;
    GlideReader glide;
    ReverseReader rev;
    // modulation
    float lfo = 0.0f, lfo2 = 0.0f, drift = 0.0f, driftTarget = 0.0f;
    int driftCount = 0;
    Rand rng;
    // colour
    SVF lp1, lp2, bump;
    Diffuser diff;
    float env = 0.0f, level = 0.0f, dropGain = 1.0f, dropTarget = 1.0f;
    int dropCount = 0;
    float hold = 0.0f, holdPhase = 0.0f, whine = 0.0f;
    int ctrl = 0;
    PitchShifter shifter;   // Shimmer

    void prepare(double sr, int channel)
    {
        lp1.setSampleRate(sr); lp2.setSampleRate(sr); bump.setSampleRate(sr);
        diff.setup(channel);
        rng.s = channel == 0 ? 0x9E3779B9u : 0x7F4A7C15u;
        lfo2 = channel == 0 ? 0.0f : 0.25f;
        shifter.prepare();
    }
    void reset(float d)
    {
        heads.snap(d); fwd.snap(d); glide.snap(d); rev.snap(d);
        lfo = 0.0f; drift = driftTarget = 0.0f; driftCount = 0;
        lp1.reset(); lp2.reset(); bump.reset(); diff.reset();
        env = 0.0f; level = 0.0f; dropGain = dropTarget = 1.0f; dropCount = 0;
        hold = 0.0f; holdPhase = 0.0f; whine = 0.0f; ctrl = 0;
        shifter.reset();
    }
    // The effective delay this machine reads at now (for a handover to another machine).
    float currentDelay(int m) const
    {
        switch (m)
        {
            case kTape: case kBBD: case kLoFi: return glide.current();
            case kReverse: return rev.L;
            default: return heads.current();
        }
    }
};

// Everything a machine needs per block.
struct MachineParams
{
    int machine = kTape;
    float c[4] = {0.25f, 0.3f, 0.2f, 0.4f};   // Color 1..4, 0..1
    float sr = 44100.0f;
};

// Read-position modulation in samples (wobble, chorus, warble, mod). d = current delay.
inline float machineMod(MachineState& s, const MachineParams& p, float d)
{
    const float sr = p.sr;
    switch (p.machine)
    {
        case kDigital: case kReverse:
        {
            if (p.c[0] <= 0.0f) return 0.0f;
            s.lfo += 0.7f / sr; if (s.lfo >= 1.0f) s.lfo -= 1.0f;
            const float depth = p.c[0] * 0.003f * sr;              // up to 3 ms
            return depth * (0.5f + 0.5f * fastSin01(s.lfo + s.lfo2));
        }
        case kTape:
        {
            if (p.c[0] <= 0.0f) return 0.0f;
            s.lfo += 0.55f / sr; if (s.lfo >= 1.0f) s.lfo -= 1.0f;   // wow
            float f2 = s.lfo * 11.0f; f2 -= std::floor(f2);          // flutter ~6 Hz
            if (--s.driftCount <= 0) { s.driftCount = (int)(0.25f * sr); s.driftTarget = s.rng.bipolar(); }
            s.drift += (s.driftTarget - s.drift) * (4.0f / sr);
            const float w = p.c[0];
            const float depth = std::fmin(d * 0.004f, 0.004f * sr) * w + 0.0004f * sr * w;
            return depth * (0.6f * fastSin01(s.lfo) + 0.15f * fastSin01(f2 + s.lfo2) + 0.25f * s.drift) + depth;
        }
        case kBBD:
        {
            if (p.c[0] <= 0.0f) return 0.0f;
            const float rate = 0.3f + 2.7f * p.c[0] * p.c[0];
            s.lfo += rate / sr; if (s.lfo >= 1.0f) s.lfo -= 1.0f;
            float q = s.lfo + s.lfo2; if (q >= 1.0f) q -= 1.0f;
            const float tri = q < 0.5f ? 4.0f * q - 1.0f : 3.0f - 4.0f * q;
            const float depth = std::fmin(0.0025f * sr * p.c[0], d * 0.4f);
            return depth * (0.5f + 0.5f * tri);
        }
        case kLoFi:
        {
            if (p.c[2] <= 0.0f) return 0.0f;
            if (--s.driftCount <= 0) { s.driftCount = (int)(0.18f * sr); s.driftTarget = s.rng.bipolar(); }
            s.drift += (s.driftTarget - s.drift) * (6.0f / sr);
            const float depth = 0.0015f * sr * p.c[2];
            return depth * (0.5f + 0.5f * s.drift);
        }
        default: return 0.0f;   // Shimmer
    }
}

// Low-pass corner of a bucket-brigade chip for a given delay: about 12 kHz at 20 ms,
// 4 kHz at 300 ms, 1.5 kHz from 2 s on.
inline float bbdCorner(float delayMs) { return clamp(12000.0f * std::pow(std::fmax(delayMs, 1.0f) / 20.0f, -0.45f), 1200.0f, 14000.0f); }

// Follows the level of the repeats, so hiss and clock noise only sit under the echoes
// (silence stays silence: with Send closed the output is the dry signal, bit for bit).
inline float noiseGate(MachineState& s, float x, float sr)
{
    const float a = std::fabs(x);
    s.level += (a - s.level) * (a > s.level ? 200.0f / sr : 6.0f / sr);
    if (s.level < 1.0e-5f) { s.level = 0.0f; return 0.0f; }
    return s.level * 30.0f < 1.0f ? s.level * 30.0f : 1.0f;
}

// Colours one repeat. `d` is the current delay in samples (BBD bandwidth follows it).
inline float machineColour(MachineState& s, const MachineParams& p, float x, float d)
{
    const float sr = p.sr;
    switch (p.machine)
    {
        case kDigital:
        {
            float y = x;
            if (p.c[1] > 0.0f) y = s.diff.process(y, p.c[1]);
            if (p.c[2] > 0.0f) { const float g = 1.0f + 3.0f * p.c[2]; y = fastTanh(y * g) / g; }
            return y;
        }
        case kTape:
        {
            if (--s.ctrl <= 0)
            {
                s.ctrl = 16;
                s.lp1.set(14000.0f * std::pow(2500.0f / 14000.0f, p.c[2]), 0.1f);
                s.bump.set(100.0f, 0.3f);
            }
            const float g = 1.0f + 4.0f * p.c[1];
            float y = fastTanh(x * g) / g;
            y += 0.25f * p.c[1] * s.bump.process(y, SVF::Mode::Bandpass);
            y = s.lp1.process(y, SVF::Mode::Lowpass);
            if (p.c[2] > 0.0f)
            {
                y += s.rng.bipolar() * 0.0015f * p.c[2] * noiseGate(s, x, sr);
                if (--s.dropCount <= 0)
                {
                    const bool drop = s.rng.unit() < 0.35f * p.c[2];
                    s.dropTarget = drop ? 0.35f + 0.4f * s.rng.unit() : 1.0f;
                    s.dropCount = (int)((drop ? 0.04f : 0.25f) * sr);
                }
                s.dropGain += (s.dropTarget - s.dropGain) * (100.0f / sr);
                y *= s.dropGain;
            }
            return y;
        }
        case kBBD:
        {
            if (--s.ctrl <= 0)
            {
                s.ctrl = 16;
                const float fc = clamp(bbdCorner(d * 1000.0f / sr) * (1.0f - 0.55f * p.c[2]), 600.0f, 14000.0f);
                s.lp1.set(fc, 0.15f); s.lp2.set(fc, 0.15f);
            }
            float y = x;
            if (p.c[1] > 0.0f)
            {
                const float g = 1.0f + 2.0f * p.c[1];
                y = fastTanh(y * g) / g;
                const float a = std::fabs(y);
                s.env += (a - s.env) * (a > s.env ? 230.0f / sr : 8.0f / sr);
                y *= 1.0f / (1.0f + 1.5f * p.c[1] * s.env);
            }
            y = s.lp2.process(s.lp1.process(y, SVF::Mode::Lowpass), SVF::Mode::Lowpass);
            if (p.c[2] > 0.0f)
            {
                s.whine += 11500.0f / sr; if (s.whine >= 1.0f) s.whine -= 1.0f;
                y += (s.rng.bipolar() * 0.0012f + fastSin01(s.whine) * 0.0008f) * p.c[2] * noiseGate(s, x, sr);
            }
            return y;
        }
        case kLoFi:
        {
            float y = x;
            const float rate = 44100.0f * std::pow(4.0f / 44.1f, p.c[1]);
            s.holdPhase += rate / sr;
            if (s.holdPhase >= 1.0f) { s.holdPhase -= std::floor(s.holdPhase); s.hold = y; }
            y = s.hold;
            const float bits = 16.0f - 12.0f * p.c[0];
            const float stepSize = 2.0f / std::pow(2.0f, bits);
            y = std::round(y / stepSize) * stepSize;
            return y;
        }
        case kShimmer:
        {
            if (--s.ctrl <= 0) { s.ctrl = 64; s.shifter.setSemitones((float)shimmerInterval(p.c[0])); }
            const float shifted = s.shifter.process(x);
            float y = x + p.c[1] * (shifted - x);
            if (p.c[2] > 0.0f) y = s.diff.process(y, p.c[2]);
            return y;
        }
        default: return x;   // Reverse: the reading does the work
    }
}

// Reads one sample for a machine: target delay `d` (samples), fade/glide from Color 4.
inline float machineRead(MachineState& s, const MachineParams& p, const Ring& r, float d)
{
    const float sr = p.sr;
    switch (p.machine)
    {
        case kTape: case kBBD: case kLoFi:
        {
            const float mod = machineMod(s, p, s.glide.d);
            return s.glide.read(r, d, mod);
        }
        case kReverse:
        {
            const float mod = machineMod(s, p, d);
            const float maxL = (float)(r.size() / 2 - 16);
            const float rv = s.rev.read(r, d < maxL ? d : maxL, p.c[1], mod);
            if (p.c[2] <= 0.0f) return rv;
            s.fwd.update(d, (0.005f * std::pow(200.0f, p.c[3])) * sr, sr);
            const float fw = s.fwd.read(r, mod);
            return rv * (1.0f - 0.5f * p.c[2]) + fw * (0.5f * p.c[2]);
        }
        default:   // Digital, Shimmer
        {
            const float fade = (0.005f * std::pow(200.0f, p.c[3])) * sr;   // 5 ms .. 1 s
            s.heads.update(d, fade, sr);
            const float mod = machineMod(s, p, d);
            return s.heads.read(r, mod);
        }
    }
}

// Glide time of the gliding machines (Tape: Motor, BBD / Lo-Fi: Glide), at least 5 ms.
// 0 % = 20 ms, 40 % (the default) = 0.11 s, 100 % = 1.5 s: short times dominate the knob,
// because the bend you hear gets weaker the slower the motor follows.
inline float glideSecondsOf(float c) { return 0.02f * std::pow(75.0f, c); }
inline float glideSeconds(const MachineParams& p) { return glideSecondsOf(p.c[3]); }

} // namespace echoline

#endif // ECHOLINE_MACHINES_H
