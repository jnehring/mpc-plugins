// modes/noise.h - Mode 4, Noise. Inspired by the "Noise" sound colour effect on DJ mixers.
//
//   * Turning the knob adds white noise and runs signal and noise through one filter, so
//     the noise follows the sweep.
//   * Left: a lowpass closes (21 kHz down to 250 Hz): the noise sinks and darkens.
//   * Right: a highpass opens (20 Hz up to 5 kHz): the noise rises like a riser.
//   * Character: noise level (0 % none, 100 % loud; the level also grows with the knob).

#ifndef DJFX_MODES_NOISE_H
#define DJFX_MODES_NOISE_H

#include "filters.h"
#include "dsp/noise.h"

namespace djfx {

class NoiseMode : public Mode
{
public:
    void prepare(double sr) override
    {
        filter_.configure(21000.0f, 250.0f, 20.0f, 5000.0f, 0.55f);
        filter_.prepare(sr);
    }

    void reset() override { filter_.reset(); }

    void process(const Block& b) override
    {
        const float level = 0.35f * b.character;
        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            filter_.control(macro);
            float l = b.inL[i], r = b.inR[i];
            const float n = level * std::sqrt(t);
            if (n > 0.0f) { l += n * noiseL_.process(); r += n * noiseR_.process(); }
            filter_.process(l, r);
            b.outL[i] = l; b.outR[i] = r;
        }
    }

private:
    SideFilter filter_;
    WhiteNoise noiseL_{0x1234567u}, noiseR_{0x7654321u};
};

} // namespace djfx

#endif // DJFX_MODES_NOISE_H
