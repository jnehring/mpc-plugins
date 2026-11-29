// modes/reverb.h - a small stereo reverb for Space and Wash Out.
//
// Mono in, stereo out. A 150 Hz highpass keeps kick and bass out of the tail (they would pile
// up into a rumble). Four series allpass diffusers feed a 4-line feedback delay
// network with an orthonormal Hadamard matrix and a one-pole damping lowpass in each
// line. Cost per frame: 4 allpasses + 4 delay reads/writes + 4 one-poles + 16 adds.
//
//   setSize(0.5 .. 1.5)     scales the line lengths (room size); glides, no clicks
//   setDecay(seconds)       RT60
//   setDamping(Hz)          cutoff of the lowpass inside the loop (lower = darker tail)
//   setFreeze(true)         lines keep circulating forever: no input, no loss, no damping
//
// The design is a textbook FDN (Jot / Stautner-Puckette); no third-party code.

#ifndef DJFX_MODES_REVERB_H
#define DJFX_MODES_REVERB_H

#include "common.h"
#include "dsp/delay_line.h"
#include "dsp/onepole.h"

namespace djfx {

class Reverb
{
public:
    static constexpr int kLines = 4;

    void prepare(double sr)
    {
        sr_ = (float)sr;
        const float scale = sr_ / 44100.0f;
        for (int i = 0; i < kLines; ++i)
        {
            baseLen_[i] = kLineLengths[i] * scale;
            lines_[i].prepare((int)(baseLen_[i] * kMaxSize) + 4);
        }
        inputHp_.setCutoff(150.0f, sr);
        for (int i = 0; i < kDiffusers; ++i)
        {
            diffLen_[i] = (int)(kDiffuserLengths[i] * scale);
            diffusers_[i].prepare(diffLen_[i] + 1);
        }
        reset();
    }

    void reset()
    {
        for (DelayLine& d : lines_) d.reset();
        for (DelayLine& d : diffusers_) d.reset();
        for (float& z : damp_) z = 0.0f;
        inputHp_.reset();
        size_ = targetSize_;
        updateGains();
    }

    void setSize(float s) { targetSize_ = clamp(s, kMinSize, kMaxSize); }
    void setDecay(float rt60Seconds) { rt60_ = clamp(rt60Seconds, 0.1f, 30.0f); updateGains(); }
    void setDamping(float hz)
    {
        const float x = kTwoPi * clamp(hz, 200.0f, 0.45f * sr_) / sr_;
        dampCoef_ = 1.0f - std::exp(-x);
    }
    void setFreeze(bool f) { freeze_ = f; }

    // Call once per chunk before process(): glides the size and refreshes the gains.
    void control()
    {
        if (size_ != targetSize_)
        {
            size_ += 0.05f * (targetSize_ - size_);
            if (std::fabs(size_ - targetSize_) < 1.0e-4f) size_ = targetSize_;
            updateGains();
        }
    }

    void process(float in, float& outL, float& outR)
    {
        // Input diffusion (Schroeder allpasses).
        float x = inputHp_.process(freeze_ ? 0.0f : in);
        for (int i = 0; i < kDiffusers; ++i)
        {
            const float delayed = diffusers_[i].readInt(diffLen_[i]);
            const float v = x + kDiffusion * delayed;
            diffusers_[i].write(v);
            x = delayed - kDiffusion * v;
        }

        float d[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            // While the size glides, fractional reads; otherwise exact integer taps (linear
            // interpolation is a gentle lowpass, which would slowly drain a frozen tail).
            const float raw = size_ != targetSize_ ? lines_[i].readLinear(baseLen_[i] * size_)
                                                   : lines_[i].readInt(intLen_[i]);
            if (freeze_) d[i] = raw;
            else { damp_[i] += dampCoef_ * (raw - damp_[i]); d[i] = damp_[i]; }
        }
        // Orthonormal 4x4 Hadamard.
        const float a = d[0] + d[1], b = d[0] - d[1], c = d[2] + d[3], e = d[2] - d[3];
        const float h[kLines] = {0.5f * (a + c), 0.5f * (b + e), 0.5f * (a - c), 0.5f * (b - e)};
        for (int i = 0; i < kLines; ++i)
            lines_[i].write(flushDenormal(x + (freeze_ ? 1.0f : gain_[i]) * h[i]));

        outL = kOutGain * (d[0] + d[2]);
        outR = kOutGain * (d[1] - d[3]);
    }

private:
    static constexpr int   kDiffusers = 4;
    static constexpr float kMinSize = 0.5f, kMaxSize = 1.5f;
    static constexpr float kDiffusion = 0.6f;
    static constexpr float kOutGain = 0.7f;
    // Mutually prime lengths in samples at 44.1 kHz (34 .. 41 ms at size 1).
    static constexpr float kLineLengths[kLines] = {1499.0f, 1637.0f, 1693.0f, 1811.0f};
    static constexpr int   kDiffuserLengths[kDiffusers] = {142, 107, 379, 277};

    void updateGains()
    {
        for (int i = 0; i < kLines; ++i)
        {
            intLen_[i] = (int)std::lround(baseLen_[i] * size_);
            const float seconds = baseLen_[i] * size_ / sr_;
            gain_[i] = std::pow(10.0f, -3.0f * seconds / rt60_);
        }
    }

    DelayLine lines_[kLines];
    DelayLine diffusers_[kDiffusers];
    OnePoleHP inputHp_;
    float baseLen_[kLines] = {};
    int   diffLen_[kDiffusers] = {};
    float gain_[kLines] = {};
    int   intLen_[kLines] = {};
    float damp_[kLines] = {};
    float sr_ = 44100.0f, size_ = 1.0f, targetSize_ = 1.0f, rt60_ = 2.0f, dampCoef_ = 0.5f;
    bool  freeze_ = false;
};

} // namespace djfx

#endif // DJFX_MODES_REVERB_H
