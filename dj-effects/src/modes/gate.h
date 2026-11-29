// modes/gate.h - Mode 6, Gate. Inspired by the "Trans" beat effect and gater effects.
//
//   * A tempo-synced volume gate, one pulse per Beat. The knob sets the depth (0 at the
//     centre, fully closed between pulses at either end).
//   * Left: a soft tremolo (the gate opens in 8 ms and closes slowly).
//   * Right: a hard, chopping gate (1 ms in, 2 ms out).
//   * Character: pulse width, the open part of each pulse (0 % = 20 %, 100 % = 80 %).
//   * While the MPC plays, the pulses lock to the song position.

#ifndef DJFX_MODES_GATE_H
#define DJFX_MODES_GATE_H

#include "common.h"

namespace djfx {

class GateMode : public Mode
{
public:
    void prepare(double sr) override { sr_ = (float)sr; }
    void reset() override { phase_ = 0.0f; env_ = 1.0f; }

    void process(const Block& b) override
    {
        const float beats = clamp(b.beats, 1.0f / 64.0f, 8.0f);
        const float inc = (float)(safeBpm(b.bpm) / 60.0) / (beats * sr_);
        if (b.playing && b.ppqValid) phase_ = ppqPhase(b.ppq, beats);
        const float duty = 0.2f + 0.6f * b.character;
        const float period = beats * 60.0f / safeBpm(b.bpm);   // seconds
        // Envelope coefficients once per chunk (exp() is too slow per frame).
        const float softAttack  = onePoleCoeff(8.0f, sr_);
        const float softRelease = onePoleCoeff(1000.0f * period * (1.0f - duty) * 0.4f, sr_);
        const float hardAttack  = onePoleCoeff(1.0f, sr_);
        const float hardRelease = onePoleCoeff(2.0f, sr_);

        for (int i = 0; i < b.n; ++i)
        {
            const float macro = b.macro[i];
            const float depth = smoothstep(travelOf(macro));
            const bool soft = macro < 0.0f;
            const float target = phase_ < duty ? 1.0f : 0.0f;
            const float coef = target > env_ ? (soft ? softAttack : hardAttack) : (soft ? softRelease : hardRelease);
            env_ += coef * (target - env_);
            phase_ += inc;
            if (phase_ >= 1.0f) phase_ -= 1.0f;

            if (depth == 0.0f) { b.outL[i] = b.inL[i]; b.outR[i] = b.inR[i]; continue; }
            const float g = 1.0f - depth * (1.0f - env_);
            b.outL[i] = b.inL[i] * g;
            b.outR[i] = b.inR[i] * g;
        }
    }

private:
    float sr_ = 44100.0f, phase_ = 0.0f, env_ = 1.0f;
};

} // namespace djfx

#endif // DJFX_MODES_GATE_H
