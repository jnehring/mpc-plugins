// modes/barber_pole.h - Mode 9, Barber Pole. Inspired by barber-pole (Shepard) flangers.
//
//   * Three flanger voices sweep in the same direction, a third of a cycle apart. Each
//     fades in at the start of its sweep and out at the end (sin^2 windows, which add up
//     to a constant), so the sweep seems to rise or fall forever.
//   * Right: an endlessly rising sweep, for builds. Left: an endlessly falling one.
//   * The knob sets the speed (0.05 Hz .. 0.6 Hz per voice) and fades the effect in.
//   * Character: depth (how much of the swept signal is mixed in, 40 % .. 100 %).

#ifndef DJFX_MODES_BARBER_POLE_H
#define DJFX_MODES_BARBER_POLE_H

#include "common.h"
#include "dsp/delay_line.h"

namespace djfx {

class BarberPoleMode : public Mode
{
public:
    static constexpr int kVoices = 3;

    void prepare(double sr) override
    {
        sr_ = (float)sr;
        for (DelayLine& d : line_) d.prepare((int)(0.012f * sr_) + 4);
        // Delay from 10 ms down to 0.25 ms over one sweep (the notches rise).
        logLong_ = std::log(0.010f * sr_);
        logShort_ = std::log(0.00025f * sr_);
    }

    void reset() override
    {
        for (DelayLine& d : line_) d.reset();
        phase_ = 0.0f;
        countdown_ = 0;
        for (int v = 0; v < kVoices; ++v) { delay_[v] = 0.0f; step_[v] = 0.0f; }
    }

    void process(const Block& b) override
    {
        const float depth = 0.4f + 0.6f * b.character;
        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            const float wet = smoothstep(t * 4.0f) * depth;
            const float rate = 0.05f + 0.55f * t * t;
            phase_ += rate / sr_;
            if (phase_ >= 1.0f) phase_ -= 1.0f;
            const bool rising = macro >= 0.0f;
            // Voice delays: exp() every kControlEvery frames, linear ramps in between.
            if (--countdown_ <= 0)
            {
                countdown_ = kControlEvery;
                for (int v = 0; v < kVoices; ++v)
                {
                    float p = phase_ + (float)v / (float)kVoices + rate / sr_ * (float)kControlEvery;
                    p -= std::floor(p);
                    const float sweep = rising ? p : 1.0f - p;
                    const float target = std::exp(logLong_ + (logShort_ - logLong_) * sweep);
                    if (delay_[v] <= 0.0f) delay_[v] = target;
                    step_[v] = (target - delay_[v]) * (1.0f / (float)kControlEvery);
                }
            }

            const float in[2] = {b.inL[i], b.inR[i]};
            line_[0].write(in[0]);
            line_[1].write(in[1]);
            for (int v = 0; v < kVoices; ++v) delay_[v] += step_[v];
            if (wet == 0.0f) { b.outL[i] = in[0]; b.outR[i] = in[1]; continue; }

            float swept[2] = {0.0f, 0.0f};
            for (int v = 0; v < kVoices; ++v)
            {
                float p = phase_ + (float)v / (float)kVoices;
                if (p >= 1.0f) p -= 1.0f;
                const float d = clamp(delay_[v], 1.0f, (float)line_[0].maxDelay() / 1.07f - 1.0f);
                const float s = fastSin01(0.5f * p);   // sin(pi p): 0 at both ends of the sweep
                const float g = s * s;                 // the three windows sum to 1.5
                // Right channel a little behind: wider image.
                swept[0] += g * line_[0].readLinear(d);
                swept[1] += g * line_[1].readLinear(d * 1.07f);
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                const float comb = 0.5f * (in[ch] + swept[ch] * (1.0f / 1.5f));
                const float out = in[ch] + wet * (comb - in[ch]);
                if (ch == 0) b.outL[i] = out; else b.outR[i] = out;
            }
        }
    }

private:
    DelayLine line_[2];
    float sr_ = 44100.0f, phase_ = 0.0f, logLong_ = 6.0f, logShort_ = 2.4f;
    float delay_[kVoices] = {}, step_[kVoices] = {};
    int countdown_ = 0;
};

} // namespace djfx

#endif // DJFX_MODES_BARBER_POLE_H
