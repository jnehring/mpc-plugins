// modes/wash_out.h - Mode 10, Wash Out. Inspired by the reverb beat effects of DJ mixers
// and DJ software (reverb with the dry signal fading away, and a freeze).
//
//   * Turning the knob sends the signal into a long reverb while the dry signal fades
//     out: at either end only the reverb is left.
//   * Left: a dark reverb (lowpass on the reverb, 2.5 kHz down to 600 Hz).
//   * Right: a bright reverb (highpass on the reverb, 150 Hz up to 1.2 kHz). In the last
//     5 % of travel the tail is frozen and sustains for as long as the knob stays there
//     (once the reverb has been fed for half a second, so a jump straight to the end
//     still has something to freeze).
//   * Character: damping inside the reverb (0 % bright tail, 100 % dark tail).
//   * The decay grows with the knob, from 2 s to 8 s.

#ifndef DJFX_MODES_WASH_OUT_H
#define DJFX_MODES_WASH_OUT_H

#include "filters.h"
#include "reverb.h"

namespace djfx {

class WashOutMode : public Mode
{
public:
    static constexpr float kFreezeTravel = 0.95f;
    static constexpr float kSendMax = 0.55f;
    static constexpr float kFillSeconds = 0.5f;   // feeding needed before a freeze

    void prepare(double sr) override
    {
        reverb_.prepare(sr);
        reverb_.setSize(1.3f);
        for (int ch = 0; ch < 2; ++ch) { tone_[ch].setSampleRate(sr); }
    }

    void reset() override
    {
        reverb_.reset();
        for (SVF& f : tone_) f.reset();
        countdown_ = 0;
        idle_ = true;
        fed_ = 0.0f;
    }

    void process(const Block& b) override
    {
        const float lastMacro = b.macro[b.n - 1];
        const float lastT = travelOf(lastMacro);
        const bool sending = travelOf(b.macro[0]) > 0.0f || lastT > 0.0f;
        if (idle_ && !sending) { passThrough(b); return; }
        idle_ = false;

        bool freeze = lastMacro > 0.0f && lastT >= kFreezeTravel && fed_ >= kFillSeconds;
        if (!freeze && lastT > 0.0f) fed_ += (float)b.n / b.sampleRate;
        if (lastT == 0.0f) fed_ = 0.0f;
        freeze = freeze || (lastMacro > 0.0f && lastT >= kFreezeTravel && fed_ >= kFillSeconds);
        reverb_.setFreeze(freeze);
        reverb_.setDecay(2.0f + 6.0f * lastT);
        // Character darkens the tank; the dark (left) side is darker still.
        const float dampHz = sweepHz(12000.0f, 1500.0f, b.character) * (lastMacro < 0.0f ? 0.6f : 1.0f);
        reverb_.setDamping(dampHz);
        reverb_.control();

        float tailPeak = 0.0f;
        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            if (--countdown_ <= 0)
            {
                countdown_ = kControlEvery;
                lowSide_ = macro < 0.0f || (macro == 0.0f && lowSide_);
                const float hz = lowSide_ ? sweepHz(2500.0f, 600.0f, t) : sweepHz(150.0f, 1200.0f, t);
                for (SVF& f : tone_) f.set(hz, kBaseResonance);
            }
            const float send = kSendMax * clamp(t * 1.5f, 0.0f, 1.0f);
            float wetL, wetR;
            reverb_.process(0.5f * (b.inL[i] + b.inR[i]) * send, wetL, wetR);
            const SVF::Mode tm = lowSide_ ? SVF::Mode::Lowpass : SVF::Mode::Highpass;
            wetL = tone_[0].process(wetL, tm);
            wetR = tone_[1].process(wetR, tm);
            tailPeak = std::fmax(tailPeak, std::fmax(std::fabs(wetL), std::fabs(wetR)));

            const float dry = 1.0f - smoothstep(t);   // dry fades out completely at the end
            b.outL[i] = dry * b.inL[i] + wetL;
            b.outR[i] = dry * b.inR[i] + wetR;
        }
        if (!sending && tailPeak < 1.0e-6f) { reverb_.reset(); for (SVF& f : tone_) f.reset(); idle_ = true; }
    }

private:
    Reverb reverb_;
    SVF tone_[2];
    int countdown_ = 0;
    bool lowSide_ = true;
    bool idle_ = true;
    float fed_ = 0.0f;   // seconds the reverb has been fed since the knob left the centre
};

} // namespace djfx

#endif // DJFX_MODES_WASH_OUT_H
