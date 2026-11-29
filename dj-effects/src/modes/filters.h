// modes/filters.h - the filter building blocks several modes use.
//
//   FilterPair   24 dB/oct lowpass or highpass (two cascaded SVFs). The first stage carries
//                the resonance, the second stays Butterworth.
//   SideFilter   a stereo 12 dB/oct SVF that is a lowpass while the Macro is left of centre
//                and a highpass while it is right of centre (each side fades in on its own,
//                so crossing the centre never switches abruptly).

#ifndef DJFX_MODES_FILTERS_H
#define DJFX_MODES_FILTERS_H

#include "common.h"
#include "dsp/smoother.h"
#include "dsp/svf.h"

namespace djfx {

// SVF resonance (0..1, see dsp/svf.h). 0.296 gives k = 1.414: Q 0.707, Butterworth, no peak.
constexpr float kBaseResonance = 0.296f;

struct FilterPair
{
    SVF first, second;

    void setSampleRate(double sr) { first.setSampleRate(sr); second.setSampleRate(sr); }
    void set(float hz, float reso) { first.set(hz, reso); second.set(hz, kBaseResonance); }
    void reset() { first.reset(); second.reset(); }
    float lowpass(float x)  { return second.process(first.process(x, SVF::Mode::Lowpass),  SVF::Mode::Lowpass); }
    float highpass(float x) { return second.process(first.process(x, SVF::Mode::Highpass), SVF::Mode::Highpass); }
};

class SideFilter
{
public:
    // Sweep ranges in Hz: the lowpass closes from lpOpen to lpClosed, the highpass opens
    // from hpOpen to hpClosed, both exponentially with travel.
    void configure(float lpOpen, float lpClosed, float hpOpen, float hpClosed, float resonance)
    {
        lpOpen_ = lpOpen; lpClosed_ = lpClosed; hpOpen_ = hpOpen; hpClosed_ = hpClosed; reso_ = resonance;
    }
    void prepare(double sr)
    {
        for (int ch = 0; ch < 2; ++ch) { lp_[ch].setSampleRate(sr); hp_[ch].setSampleRate(sr); }
        lpWet_.setTime(5.0f, sr);
        hpWet_.setTime(5.0f, sr);
    }
    void reset()
    {
        for (int ch = 0; ch < 2; ++ch) { lp_[ch].reset(); hp_[ch].reset(); }
        lpWet_.snap(0.0f); hpWet_.snap(0.0f);
        countdown_ = 0;
        update(0.0f, 1.0f);
    }
    // Call once per frame with the frame's Macro. `range` (0..1) shortens the sweep:
    // 1 = the full sweep at full travel.
    void control(float macro, float range = 1.0f)
    {
        if (--countdown_ <= 0) { countdown_ = kControlEvery; update(macro, range); }
    }
    // Filters one stereo frame in place.
    void process(float& l, float& r)
    {
        const float lw = lpWet_.process(), hw = hpWet_.process();
        const float lpL = lp_[0].process(l, SVF::Mode::Lowpass),  lpR = lp_[1].process(r, SVF::Mode::Lowpass);
        const float hpL = hp_[0].process(l, SVF::Mode::Highpass), hpR = hp_[1].process(r, SVF::Mode::Highpass);
        if (lw == 0.0f && hw == 0.0f) return;
        l += lw * (lpL - l) + hw * (hpL - l);
        r += lw * (lpR - r) + hw * (hpR - r);
    }
    bool active() const { return lpWet_.value() != 0.0f || hpWet_.value() != 0.0f; }

private:
    void update(float macro, float range)
    {
        const float t = travelOf(macro) * range;
        const float wet = wetFade(travelOf(macro));
        const float lpHz = macro < 0.0f ? sweepHz(lpOpen_, lpClosed_, t) : lpOpen_;
        const float hpHz = macro > 0.0f ? sweepHz(hpOpen_, hpClosed_, t) : hpOpen_;
        for (int ch = 0; ch < 2; ++ch) { lp_[ch].set(lpHz, reso_); hp_[ch].set(hpHz, reso_); }
        lpWet_.setTarget(macro < 0.0f ? wet : 0.0f);
        hpWet_.setTarget(macro > 0.0f ? wet : 0.0f);
    }

    SVF lp_[2], hp_[2];
    Smoother lpWet_, hpWet_;
    float lpOpen_ = 21000.0f, lpClosed_ = 200.0f, hpOpen_ = 20.0f, hpClosed_ = 4000.0f, reso_ = kBaseResonance;
    int countdown_ = 0;
};

} // namespace djfx

#endif // DJFX_MODES_FILTERS_H
