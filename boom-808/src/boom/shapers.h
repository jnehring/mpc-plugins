// Boom 808 - oscillator shapes and drive curves (audio thread, no transcendental calls).

#ifndef BOOM808_SHAPERS_H
#define BOOM808_SHAPERS_H

#include "dsp/math.h"
#include "types.h"

#include <cmath>

namespace boom {

// sin(2 pi p) for any p. Parabola with one refinement step: about 0.1 % error, which keeps a
// clean sub free of audible harmonics.
inline float sin2pi(float p)
{
    p -= std::floor(p);
    const float q = p - 0.5f;                       // -0.5 .. 0.5, sin(2 pi p) = -sin(2 pi q)
    float y = 8.0f * q - 16.0f * q * std::fabs(q);
    y = 0.225f * (y * std::fabs(y) - y) + y;
    return -y;
}

// PolyBLEP correction for a step at phase 0 (t = phase, dt = increment, both in cycles).
inline float polyBlep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

// Second oscillator. p in [0, 1), dt = increment per sample.
inline float wave2(Wave2 w, float p, float dt)
{
    switch (w)
    {
        case Wave2::Square:
        {
            float y = p < 0.5f ? 1.0f : -1.0f;
            float p2 = p + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
            return y + polyBlep(p, dt) - polyBlep(p2, dt);
        }
        case Wave2::Saw:
            return 2.0f * p - 1.0f - polyBlep(p, dt);
        case Wave2::Triangle:
        default:
            return 4.0f * std::fabs(p - 0.5f) - 1.0f;   // +1 at p = 0, -1 at p = 0.5
    }
}

// The drive curves. x is already multiplied by the drive gain.
inline float shape(Curve c, float x)
{
    using mpc::dsp::fastTanh;
    switch (c)
    {
        case Curve::Soft:     return fastTanh(0.5f * x) * 2.1640f;                     // 1 / tanh(0.5)
        case Curve::Tape:     return fastTanh(x);
        case Curve::Tube:     return fastTanh(x + 0.25f) - 0.244919f;                  // tanh(0.25)
        case Curve::TubeAsym: return x >= 0.0f ? fastTanh(1.3f * x) : fastTanh(0.6f * x) * 1.1111f;
        case Curve::Fuzz:
        {
            const float f = fastTanh(3.0f * (x + 0.35f));
            return (f >= 0.0f ? std::sqrt(f) : -std::sqrt(-f)) - 0.884545f;            // sqrt(tanh(1.05))
        }
        case Curve::HardClip: return std::fmin(0.55f, std::fmax(-0.55f, x)) * 1.81818f;
        case Curve::Fold:     return sin2pi(x * (1.6f / 6.2831853f));                  // sin(1.6 x)
        case Curve::Crush:    return std::round(fastTanh(x) * 5.0f) * 0.2f;
    }
    return x;
}

// 1 / (largest output for inputs in [-k, k]), so every curve reaches about full scale at
// full input whatever the drive. Not for the audio loop: uses std:: functions.
inline float shapeNorm(Curve c, float k)
{
    float m = 0.0f;
    if (c == Curve::Fold)
        m = (1.6f * k >= 1.5707963f) ? 1.0f : std::sin(1.6f * k);
    else
        m = std::fmax(std::fabs(shape(c, k)), std::fabs(shape(c, -k)));
    return m > 1.0e-3f ? 1.0f / m : 1.0f;
}

} // namespace boom

#endif // BOOM808_SHAPERS_H
