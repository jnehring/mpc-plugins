// modes/jet.h - Mode 8, Jet. Inspired by the flanger and "Jet" effects of DJ mixers.
//
//   * A stereo flanger (0.3 ms .. 5 ms delay swept by a sine, right channel 90 degrees
//     behind). The knob sets its depth and feedback.
//   * Left: a soft, hollow flanger (negative feedback up to -55 %).
//   * Right: a screaming jet (positive feedback up to +85 %).
//   * Character: sweep rate (0 % = 0.05 Hz, 30 % = 0.15 Hz, 100 % = 2 Hz).

#ifndef DJFX_MODES_JET_H
#define DJFX_MODES_JET_H

#include "common.h"
#include "dsp/delay_line.h"

namespace djfx {

class JetMode : public Mode
{
public:
    void prepare(double sr) override
    {
        sr_ = (float)sr;
        for (DelayLine& d : line_) d.prepare((int)(0.008f * sr_) + 4);
    }

    void reset() override
    {
        for (DelayLine& d : line_) d.reset();
        phase_ = 0.0f;
    }

    void process(const Block& b) override
    {
        const float rate = 0.05f * std::pow(40.0f, b.character);
        const float inc = rate / sr_;
        const float minD = 0.0003f * sr_, range = 0.0047f * sr_;
        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            const float wet = wetFade(t * 0.5f) * (0.5f + 0.5f * t);   // depth grows with the knob
            const float feedback = macro < 0.0f ? -0.55f * t : 0.85f * t;
            phase_ += inc; if (phase_ >= 1.0f) phase_ -= 1.0f;
            const float in[2] = {b.inL[i], b.inR[i]};
            float out[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float lfo = 0.5f + 0.5f * fastSin01(phase_ + (ch ? 0.25f : 0.0f));
                const float d = minD + range * lfo * lfo;   // more time near the short end: brighter sweep
                const float delayed = line_[ch].readLinear(d);
                line_[ch].write(flushDenormal(in[ch] + feedback * delayed));
                // Equal mix of dry and delayed gives the deepest notches.
                // Feedback raises the comb's peaks; scale them back so the level stays put.
                const float flanged = 0.5f * (in[ch] + delayed) * (1.0f - 0.45f * std::fabs(feedback));
                out[ch] = wet == 0.0f ? in[ch] : in[ch] + wet * (flanged - in[ch]);
            }
            b.outL[i] = out[0]; b.outR[i] = out[1];
        }
    }

private:
    DelayLine line_[2];
    float sr_ = 44100.0f, phase_ = 0.0f;
};

} // namespace djfx

#endif // DJFX_MODES_JET_H
