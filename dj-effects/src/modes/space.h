// modes/space.h - Mode 2, Space. Inspired by the "Space" sound colour effect on DJ mixers.
//
//   * Turning the knob sends more and more of the signal into a reverb and filters
//     everything (dry + reverb): left a lowpass (dark space), right a highpass (the
//     signal dissolves upwards).
//   * Character: room size and decay (0 % small, 1 s; 100 % large, 6 s).
//   * Back at the centre the send stops and the filter opens; the tail rings out.

#ifndef DJFX_MODES_SPACE_H
#define DJFX_MODES_SPACE_H

#include "filters.h"
#include "reverb.h"

namespace djfx {

class SpaceMode : public Mode
{
public:
    static constexpr float kSendMax = 0.45f;

    void prepare(double sr) override
    {
        reverb_.prepare(sr);
        reverb_.setDamping(7000.0f);
        filter_.configure(21000.0f, 250.0f, 20.0f, 3000.0f, 0.45f);
        filter_.prepare(sr);
    }

    void reset() override { reverb_.reset(); filter_.reset(); idle_ = true; }

    void process(const Block& b) override
    {
        reverb_.setSize(0.6f + 0.9f * b.character);
        reverb_.setDecay(1.0f + 5.0f * b.character);
        reverb_.control();

        const bool sending = travelOf(b.macro[0]) > 0.0f || travelOf(b.macro[b.n - 1]) > 0.0f;
        if (idle_ && !sending && !filter_.active()) { passThrough(b); return; }
        idle_ = false;

        float tailPeak = 0.0f;
        for (int i = 0; i < b.n; ++i)
        {
            const float t = travelOf(b.macro[i]);
            const float send = kSendMax * std::sqrt(t);
            float wetL, wetR;
            reverb_.process(0.5f * (b.inL[i] + b.inR[i]) * send, wetL, wetR);
            tailPeak = std::fmax(tailPeak, std::fmax(std::fabs(wetL), std::fabs(wetR)));
            float l = b.inL[i] + wetL, r = b.inR[i] + wetR;
            filter_.control(b.macro[i]);
            filter_.process(l, r);
            b.outL[i] = l; b.outR[i] = r;
        }
        // Tail gone and nothing sent: clear the state, so the centre is exact dry again.
        if (!sending && !filter_.active() && tailPeak < 1.0e-6f) { reverb_.reset(); idle_ = true; }
    }

private:
    Reverb reverb_;
    SideFilter filter_;
    bool idle_ = true;
};

} // namespace djfx

#endif // DJFX_MODES_SPACE_H
