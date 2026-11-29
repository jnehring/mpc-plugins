// modes/tape_stop.h - Mode 11, Tape Stop. Inspired by tape brakes and the vinyl brake of
// DJ players.
//
//   * Left: the playback speed follows the knob, from normal at the centre to a standstill
//     at the far left, and the pitch drops with it (varispeed). Character is the brake
//     time: how long the speed takes to follow the knob (0 % = instantly, 100 % = 1.5 s),
//     so a quick flick to the left gives a full tape stop.
//   * Right: wow and flutter, a worn cassette: slow pitch wobble (0.5 Hz to 1.5 Hz, faster
//     with Character), fast flutter and a gentle lowpass, all deeper with the knob.
//   * Back at the centre the live signal returns with a 15 ms crossfade and the tape
//     catches up, so the next stop starts from now.

#ifndef DJFX_MODES_TAPE_STOP_H
#define DJFX_MODES_TAPE_STOP_H

#include "filters.h"
#include "dsp/delay_line.h"

namespace djfx {

class TapeStopMode : public Mode
{
public:
    static constexpr float kMaxLagSeconds = 5.5f;
    static constexpr float kWowBaseMs = 12.0f;   // fixed delay the wobble swings around

    void prepare(double sr) override
    {
        sr_ = (float)sr;
        for (int ch = 0; ch < 2; ++ch)
        {
            line_[ch].prepare((int)(kMaxLagSeconds * sr_) + 64);
            tone_[ch].setSampleRate(sr);
        }
        blendStep_ = 1.0f / (0.015f * sr_);
    }

    void reset() override
    {
        for (int ch = 0; ch < 2; ++ch) { line_[ch].reset(); tone_[ch].reset(); }
        speed_ = 1.0f; lag_ = 1.0f; blend_ = 0.0f; wowPhase_ = flutterPhase_ = 0.0f;
        countdown_ = 0;
        active_ = false;
    }

    void process(const Block& b) override
    {
        // Brake time: a one-pole on the speed, 2 ms .. 1.5 s.
        const float brakeMs = 2.0f + 1500.0f * b.character * b.character;
        const float speedCoef = onePoleCoeff(brakeMs, sr_);
        const float wowInc = (0.5f + 1.0f * b.character) / sr_;
        const float flutterInc = 7.0f / sr_;
        const float maxLag = kMaxLagSeconds * sr_;

        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float t = travelOf(macro);
            const float inL = b.inL[i], inR = b.inR[i];
            line_[0].write(inL);
            line_[1].write(inR);

            const float blendTarget = t > 0.0f ? 1.0f : 0.0f;
            blend_ = blend_ < blendTarget ? std::fmin(blendTarget, blend_ + blendStep_)
                                          : std::fmax(blendTarget, blend_ - blendStep_);
            if (blend_ == 0.0f)
            {
                // Live: the tape is caught up and the next effect starts from now.
                speed_ = 1.0f; lag_ = 1.0f; active_ = false;
                b.outL[i] = inL; b.outR[i] = inR;
                continue;
            }
            if (!active_) { active_ = true; brakeSide_ = macro < 0.0f; }
            if (t > 0.0f) brakeSide_ = macro < 0.0f;

            float wetL, wetR;
            if (brakeSide_)
            {
                // Varispeed: the read head moves at `speed`, so the lag grows by (1 - speed).
                const float target = 1.0f - t;
                speed_ += speedCoef * (target - speed_);
                lag_ = std::fmin(lag_ + (1.0f - speed_), maxLag);
                wetL = line_[0].readLinear(lag_);
                wetR = line_[1].readLinear(lag_);
                // Fade out as the tape stops (and if it ever runs out of buffer).
                const float g = smoothstep(speed_ * 6.0f) * (lag_ >= maxLag ? 0.0f : 1.0f);
                wetL *= g; wetR *= g;
            }
            else
            {
                wowPhase_ += wowInc; if (wowPhase_ >= 1.0f) wowPhase_ -= 1.0f;
                flutterPhase_ += flutterInc; if (flutterPhase_ >= 1.0f) flutterPhase_ -= 1.0f;
                const float depth = t;
                const float swing = (kWowBaseMs - 1.0f) * 0.001f * sr_ * depth * 0.6f;
                const float d = kWowBaseMs * 0.001f * sr_ + swing * fastSin01(wowPhase_)
                                + 0.0004f * sr_ * depth * fastSin01(flutterPhase_);
                wetL = line_[0].readLinear(d);
                wetR = line_[1].readLinear(d + 0.0007f * sr_ * depth);   // a little stereo smear
                if (--countdown_ <= 0)
                {
                    countdown_ = kControlEvery;
                    const float hz = sweepHz(18000.0f, 3500.0f, t);
                    for (SVF& f : tone_) f.set(hz, kBaseResonance);
                }
                wetL = tone_[0].process(wetL, SVF::Mode::Lowpass);
                wetR = tone_[1].process(wetR, SVF::Mode::Lowpass);
            }
            b.outL[i] = inL + blend_ * (wetL - inL);
            b.outR[i] = inR + blend_ * (wetR - inR);
        }
    }

private:
    DelayLine line_[2];
    SVF tone_[2];
    float sr_ = 44100.0f, speed_ = 1.0f, lag_ = 1.0f, blend_ = 0.0f, blendStep_ = 0.0015f;
    float wowPhase_ = 0.0f, flutterPhase_ = 0.0f;
    int countdown_ = 0;
    bool active_ = false, brakeSide_ = true;
};

} // namespace djfx

#endif // DJFX_MODES_TAPE_STOP_H
