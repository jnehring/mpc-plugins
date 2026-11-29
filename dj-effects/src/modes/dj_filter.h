// modes/dj_filter.h - Mode 1, DJ Filter.
//
//   * Centre (+-3 %): the input passes through bit for bit.
//   * Left: a 24 dB/oct lowpass closes from 21 kHz down to 80 Hz.
//   * Right: a 24 dB/oct highpass opens from 20 Hz up to 8 kHz.
//   * Character: resonance of the first stage (0 % none, 100 % about +12 dB at the cutoff).
//     It fades in over the first 15 % of travel, so the open filter has no peak.
//   * Both filters run all the time, parked at their open end, so entering either side
//     never clicks; each side's wet signal fades in over the first 5 % of travel.

#ifndef DJFX_MODES_DJ_FILTER_H
#define DJFX_MODES_DJ_FILTER_H

#include "filters.h"

namespace djfx {

class DjFilterMode : public Mode
{
public:
    static constexpr float kResoTravel    = 0.15f;
    static constexpr float kMaxResonance  = 0.92f;
    static constexpr float kResoCurve     = 0.7f;
    static constexpr float kLowpassOpenHz    = 21000.0f;
    static constexpr float kLowpassClosedHz  = 80.0f;
    static constexpr float kHighpassOpenHz   = 20.0f;
    static constexpr float kHighpassClosedHz = 8000.0f;

    void prepare(double sr) override
    {
        for (int ch = 0; ch < 2; ++ch) { lowpass_[ch].setSampleRate(sr); highpass_[ch].setSampleRate(sr); }
        lowpassWet_.setTime(5.0f, sr);
        highpassWet_.setTime(5.0f, sr);
    }

    void reset() override
    {
        for (int ch = 0; ch < 2; ++ch) { lowpass_[ch].reset(); highpass_[ch].reset(); }
        countdown_ = 0;
        initialised_ = false;
    }

    void process(const Block& b) override
    {
        for (int i = 0; i < b.n; ++i)
        {
            if (--countdown_ <= 0 || !initialised_)
            {
                countdown_ = kControlEvery;
                update(b.macro[i], b.character);
            }
            const float lw = lowpassWet_.process(), hw = highpassWet_.process();
            const float inL = b.inL[i], inR = b.inR[i];
            // Both filters run every frame so their state follows the signal.
            const float lpL = lowpass_[0].lowpass(inL),  lpR = lowpass_[1].lowpass(inR);
            const float hpL = highpass_[0].highpass(inL), hpR = highpass_[1].highpass(inR);
            if (lw == 0.0f && hw == 0.0f) { b.outL[i] = inL; b.outR[i] = inR; continue; }
            b.outL[i] = inL + lw * (lpL - inL) + hw * (hpL - inL);
            b.outR[i] = inR + lw * (lpR - inR) + hw * (hpR - inR);
        }
    }

private:
    void update(float macro, float character)
    {
        const float t = travelOf(macro);
        const float wet = wetFade(t);
        const float shaped = std::pow(clamp(character, 0.0f, 1.0f), kResoCurve) * clamp(t / kResoTravel, 0.0f, 1.0f);
        const float reso = kBaseResonance + (kMaxResonance - kBaseResonance) * shaped;

        const float lpHz = macro < 0.0f ? sweepHz(kLowpassOpenHz, kLowpassClosedHz, t) : kLowpassOpenHz;
        const float hpHz = macro > 0.0f ? sweepHz(kHighpassOpenHz, kHighpassClosedHz, t) : kHighpassOpenHz;
        for (int ch = 0; ch < 2; ++ch)
        {
            lowpass_[ch].set(lpHz, macro < 0.0f && t > 0.0f ? reso : kBaseResonance);
            highpass_[ch].set(hpHz, macro > 0.0f && t > 0.0f ? reso : kBaseResonance);
        }
        const float lpWet = macro < 0.0f ? wet : 0.0f;
        const float hpWet = macro > 0.0f ? wet : 0.0f;
        if (!initialised_) { lowpassWet_.snap(lpWet); highpassWet_.snap(hpWet); initialised_ = true; }
        else { lowpassWet_.setTarget(lpWet); highpassWet_.setTarget(hpWet); }
    }

    FilterPair lowpass_[2], highpass_[2];
    Smoother lowpassWet_, highpassWet_;
    int countdown_ = 0;
    bool initialised_ = false;
};

} // namespace djfx

#endif // DJFX_MODES_DJ_FILTER_H
