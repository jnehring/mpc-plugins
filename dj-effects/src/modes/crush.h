// modes/crush.h - Mode 5, Crush. Inspired by the "Crush" sound colour effect on DJ mixers.
//
//   * Left: the sample rate drops from 22 kHz to 1 kHz (sample-and-hold, with its aliasing),
//     followed by a lowpass at the new rate: darker and grittier.
//   * Right: the bit depth drops from 10 bits to 2 bits: crackling, brighter distortion.
//   * Character: drive into a soft saturator before the crusher (0 % clean, 100 % +18 dB).
//   * The crushed signal fades in over the first 5 % of travel.

#ifndef DJFX_MODES_CRUSH_H
#define DJFX_MODES_CRUSH_H

#include "filters.h"

namespace djfx {

class CrushMode : public Mode
{
public:
    void prepare(double sr) override
    {
        sr_ = (float)sr;
        for (SVF& f : tone_) f.setSampleRate(sr);
    }

    void reset() override
    {
        for (SVF& f : tone_) f.reset();
        holdPhase_ = 1.0f; heldL_ = heldR_ = 0.0f;
        countdown_ = 0;
    }

    void process(const Block& b) override
    {
        const float drive = dbToGain(18.0f * b.character);
        const float makeup = 1.0f / std::sqrt(drive);
        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            const float inL = b.inL[i], inR = b.inR[i];
            if (--countdown_ <= 0)
            {
                countdown_ = kControlEvery;
                rateHz_ = sweepHz(22050.0f, 1000.0f, t);
                levels_ = std::exp2(10.0f - 8.0f * t);
                for (SVF& f : tone_) f.set(std::fmin(0.45f * sr_, rateHz_ * 0.9f), kBaseResonance);
            }
            const float wet = wetFade(t);
            if (wet == 0.0f) { b.outL[i] = inL; b.outR[i] = inR; continue; }

            float l = drive > 1.0f ? fastTanh(inL * drive) * makeup : inL;
            float r = drive > 1.0f ? fastTanh(inR * drive) * makeup : inR;
            if (macro < 0.0f)
            {
                holdPhase_ += rateHz_ / sr_;
                if (holdPhase_ >= 1.0f) { holdPhase_ -= 1.0f; heldL_ = l; heldR_ = r; }
                l = tone_[0].process(heldL_, SVF::Mode::Lowpass);
                r = tone_[1].process(heldR_, SVF::Mode::Lowpass);
            }
            else
            {
                l = std::round(l * levels_) / levels_;
                r = std::round(r * levels_) / levels_;
            }
            b.outL[i] = inL + wet * (l - inL);
            b.outR[i] = inR + wet * (r - inR);
        }
    }

private:
    SVF tone_[2];
    float sr_ = 44100.0f, holdPhase_ = 1.0f, heldL_ = 0.0f, heldR_ = 0.0f;
    float rateHz_ = 22050.0f, levels_ = 1024.0f;
    int countdown_ = 0;
};

} // namespace djfx

#endif // DJFX_MODES_CRUSH_H
