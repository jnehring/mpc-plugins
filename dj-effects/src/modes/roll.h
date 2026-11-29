// modes/roll.h - Mode 7, Roll. Inspired by the "Roll" beat effect and beat-repeat effects.
//
//   * Leaving the centre starts a roll: the audio from that moment is captured and repeated.
//   * The knob sets the loop length in four steps: 2 x Beat, Beat, Beat / 2, Beat / 4
//     (with Beat at 1/8: 1/4, 1/8, 1/16, 1/32). All lengths start at the same point, so
//     turning further makes the roll faster without losing its start.
//   * Left: the roll gets darker as it gets shorter (lowpass 21 kHz down to 800 Hz).
//   * Right: the roll gets brighter (highpass 20 Hz up to 1.5 kHz).
//   * Character: how much of the original keeps playing under the roll (0 % = roll only).
//   * Back at the centre the original returns (10 ms crossfade) and the next roll starts fresh.
//   * A new length takes over at the end of the current repeat, so the roll stays on the grid.
//   * Every repeat is faded in and out over 2 ms, so loop points do not click.

#ifndef DJFX_MODES_ROLL_H
#define DJFX_MODES_ROLL_H

#include "filters.h"

#include <vector>

namespace djfx {

class RollMode : public Mode
{
public:
    static constexpr float kMaxLoopSeconds = 2.0f;

    void prepare(double sr) override
    {
        sr_ = (float)sr;
        int size = 1;
        while (size < (int)(kMaxLoopSeconds * sr_) + 64) size <<= 1;
        for (int ch = 0; ch < 2; ++ch) buffer_[ch].assign((size_t)size, 0.0f);
        mask_ = size - 1;
        edge_ = (int)(0.002f * sr_);
        blendStep_ = 1.0f / (0.010f * sr_);
        filter_.configure(21000.0f, 800.0f, 20.0f, 1500.0f, kBaseResonance);
        filter_.prepare(sr);
    }

    void reset() override
    {
        rolling_ = false;
        blend_ = 0.0f;
        filter_.reset();
    }

    void process(const Block& b) override
    {
        const float base = 2.0f * beatsToSamples(b.beats, b.bpm, sr_);   // the longest loop
        float longest = base;
        while (longest > kMaxLoopSeconds * sr_) longest *= 0.5f;

        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            const float inL = b.inL[i], inR = b.inR[i];

            if (t > 0.0f && !rolling_)
            {
                rolling_ = true;
                pos_ = 0;
                curLen_ = 0;
                captured_ = 0;
                captureLen_ = (int)longest;
            }
            if (t == 0.0f && rolling_ && blend_ == 0.0f) rolling_ = false;

            // The fade between original and roll.
            const float blendTarget = t > 0.0f ? 1.0f : 0.0f;
            blend_ = blend_ < blendTarget ? std::fmin(blendTarget, blend_ + blendStep_)
                                          : std::fmax(blendTarget, blend_ - blendStep_);

            if (!rolling_) { b.outL[i] = inL; b.outR[i] = inR; continue; }

            // Capture: keep writing until the longest loop is complete.
            if (captured_ < captureLen_)
            {
                buffer_[0][(size_t)(captured_ & mask_)] = inL;
                buffer_[1][(size_t)(captured_ & mask_)] = inR;
                ++captured_;
            }
            const int step = t < 0.25f ? 0 : (t < 0.5f ? 1 : (t < 0.75f ? 2 : 3));
            const int wanted = std::max(edge_ * 4, (int)longest >> step);
            if (curLen_ == 0) curLen_ = wanted;
            if (pos_ >= curLen_) { pos_ = 0; curLen_ = wanted; }
            const int len = curLen_;
            const int p = pos_++;
            // 2 ms fade at both ends of each repeat.
            const float win = std::fmin(1.0f, std::fmin((float)(p + 1), (float)(len - p)) / (float)edge_);
            const bool havePlayed = p < captured_;
            float rl = havePlayed ? buffer_[0][(size_t)(p & mask_)] * win : 0.0f;
            float rr = havePlayed ? buffer_[1][(size_t)(p & mask_)] * win : 0.0f;
            filter_.control(macro, 1.0f);
            filter_.process(rl, rr);

            const float under = b.character;   // original under the roll
            const float wetL = rl + under * inL, wetR = rr + under * inR;
            b.outL[i] = inL + blend_ * (wetL - inL);
            b.outR[i] = inR + blend_ * (wetR - inR);
        }
    }

private:
    std::vector<float> buffer_[2];
    SideFilter filter_;
    float sr_ = 44100.0f, blend_ = 0.0f, blendStep_ = 0.002f;
    int mask_ = 0, edge_ = 88, pos_ = 0, curLen_ = 0, captured_ = 0, captureLen_ = 0;
    bool rolling_ = false;
};

} // namespace djfx

#endif // DJFX_MODES_ROLL_H
