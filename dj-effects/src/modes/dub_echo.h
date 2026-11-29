// modes/dub_echo.h - Mode 3, Dub Echo. Inspired by the "Dub Echo" sound colour effect on
// DJ mixers and the delays of DJ software.
//
//   * A tempo-synced echo (time = the Beat parameter). Turning the knob opens the send
//     (fully open at 20 % travel) and raises the feedback from 35 % to the Character maximum.
//   * Left: a lowpass in the feedback closes (5 kHz down to 500 Hz): warm repeats.
//   * Right: a highpass in the feedback opens (80 Hz up to 2.5 kHz): thin, tinny repeats.
//   * Character: maximum feedback (0 % = 60 %, 100 % = 98 %, close to endless).
//   * The loop saturates softly, so high feedback never runs away. Changing the tempo or
//     Beat glides the echo time, like a tape delay.
//   * Back at the centre the send closes and the repeats die away.

#ifndef DJFX_MODES_DUB_ECHO_H
#define DJFX_MODES_DUB_ECHO_H

#include "filters.h"
#include "dsp/delay_line.h"

namespace djfx {

class DubEchoMode : public Mode
{
public:
    static constexpr float kMaxSeconds = 4.0f;

    void prepare(double sr) override
    {
        sr_ = (float)sr;
        for (int ch = 0; ch < 2; ++ch)
        {
            line_[ch].prepare((int)(kMaxSeconds * sr_) + 4);
            lp_[ch].setSampleRate(sr);
            hp_[ch].setSampleRate(sr);
        }
        time_.setTime(80.0f, sr);
        feedback_.setTime(30.0f, sr);
    }

    void reset() override
    {
        for (int ch = 0; ch < 2; ++ch) { line_[ch].reset(); lp_[ch].reset(); hp_[ch].reset(); }
        timeSet_ = false;
        countdown_ = 0;
        idle_ = true;
    }

    void process(const Block& b) override
    {
        float delay = beatsToSamples(b.beats, b.bpm, sr_);
        while (delay > kMaxSeconds * sr_ - 2.0f) delay *= 0.5f;   // very long Beat at a slow tempo
        if (!timeSet_) { time_.snap(delay); timeSet_ = true; } else time_.setTarget(delay);

        const bool sending = travelOf(b.macro[0]) > 0.0f || travelOf(b.macro[b.n - 1]) > 0.0f;
        if (idle_ && !sending) { passThrough(b); time_.snap(delay); return; }
        idle_ = false;

        const float fbMax = 0.6f + 0.38f * b.character;
        float tailPeak = 0.0f;
        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            if (--countdown_ <= 0)
            {
                countdown_ = kControlEvery;
                const float lpHz = macro < 0.0f ? sweepHz(5000.0f, 500.0f, t) : 5000.0f;
                const float hpHz = macro > 0.0f ? sweepHz(80.0f, 2500.0f, t) : 80.0f;
                for (int ch = 0; ch < 2; ++ch) { lp_[ch].set(lpHz, 0.35f); hp_[ch].set(hpHz, 0.35f); }
                feedback_.setTarget(0.35f + (fbMax - 0.35f) * t);
            }
            const float d = time_.process();
            const float fb = feedback_.process();
            const float send = clamp(t * 5.0f, 0.0f, 1.0f);
            const float in[2] = {b.inL[i], b.inR[i]};
            float echo[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                echo[ch] = line_[ch].readLinear(d);
                const float filtered = hp_[ch].process(lp_[ch].process(echo[ch], SVF::Mode::Lowpass), SVF::Mode::Highpass);
                line_[ch].write(flushDenormal(fastTanh(in[ch] * send + fb * filtered)));
            }
            tailPeak = std::fmax(tailPeak, std::fmax(std::fabs(echo[0]), std::fabs(echo[1])));
            b.outL[i] = in[0] + 0.75f * echo[0];
            b.outR[i] = in[1] + 0.75f * echo[1];
        }
        if (!sending && tailPeak < 1.0e-6f)
        {
            for (int ch = 0; ch < 2; ++ch) { line_[ch].reset(); lp_[ch].reset(); hp_[ch].reset(); }
            idle_ = true;
        }
    }

private:
    DelayLine line_[2];
    SVF lp_[2], hp_[2];
    Smoother time_, feedback_;
    float sr_ = 44100.0f;
    int countdown_ = 0;
    bool timeSet_ = false;
    bool idle_ = true;
};

} // namespace djfx

#endif // DJFX_MODES_DUB_ECHO_H
