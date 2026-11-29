// engine/ring.h - the delay memory and a small pitch shifter.
//
//   Ring          a power-of-two float ring buffer with a write head. read(d) reads d samples
//                 behind the write head with 4-point Hermite interpolation, at(i) addresses an
//                 absolute index (the frozen loop uses that). The only allocation is prepare().
//   PitchShifter  two read heads sliding through a 46 ms window, crossfaded with sin^2
//                 windows that sum to one. Ratio 2^(semitones/12); ratio 1 passes the input
//                 delayed by half a window. Used by Shimmer and by Pitch / Voices on LOOP.

#ifndef ECHOLINE_RING_H
#define ECHOLINE_RING_H

#include <cmath>
#include <cstring>
#include <vector>

namespace echoline {

inline float hermite(float xm1, float x0, float x1, float x2, float t)
{
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b = w + a;
    return ((a * t - b) * t + c) * t + x0;
}

class Ring
{
public:
    void prepare(int minSize)
    {
        int size = 1024;
        while (size < minSize) size <<= 1;
        buf_.assign((size_t)size, 0.0f);
        mask_ = size - 1;
        write_ = 0;
    }
    void reset() { if (!buf_.empty()) std::memset(buf_.data(), 0, sizeof(float) * buf_.size()); write_ = 0; }
    int size() const { return mask_ + 1; }
    int head() const { return write_; }

    void write(float x) { buf_[(size_t)write_] = x; write_ = (write_ + 1) & mask_; }

    // d samples behind the next write position (d >= 1, fractional).
    float read(float d) const
    {
        if (d < 1.0f) d = 1.0f;
        const float maxD = (float)(mask_ - 4);
        if (d > maxD) d = maxD;
        return readAbs((float)write_ - d);
    }
    // Absolute (fractional, may be negative) index, wrapped.
    float readAbs(float pos) const
    {
        const float fl = std::floor(pos);
        const int i = (int)fl;
        const float t = pos - fl;
        return hermite(at(i - 1), at(i), at(i + 1), at(i + 2), t);
    }
    float at(int i) const { return buf_[(size_t)(i & mask_)]; }
    float& ref(int i) { return buf_[(size_t)(i & mask_)]; }

private:
    std::vector<float> buf_;
    int mask_ = 0, write_ = 0;
};

class PitchShifter
{
public:
    static constexpr int kWindow = 2048;   // 46 ms at 44.1 kHz

    void prepare() { ring_.prepare(kWindow * 2 + 8); reset(); }
    void reset() { ring_.reset(); phase_ = 0.0f; }
    void setSemitones(float st) { step_ = (1.0f - std::pow(2.0f, st / 12.0f)) / (float)kWindow; }

    float process(float x)
    {
        ring_.write(x);
        phase_ += step_;
        phase_ -= std::floor(phase_);
        float p2 = phase_ + 0.5f;
        if (p2 >= 1.0f) p2 -= 1.0f;
        const float a = ring_.read(2.0f + phase_ * (float)kWindow);
        const float b = ring_.read(2.0f + p2 * (float)kWindow);
        const float wa = window(phase_);
        return a * wa + b * (1.0f - wa);
    }

private:
    // sin^2(pi p): zero where a head jumps, and the two heads' windows sum to one.
    static float window(float p) { return 0.5f - 0.5f * std::cos(6.2831853f * p); }

    Ring ring_;
    float phase_ = 0.0f, step_ = 0.0f;
};

} // namespace echoline

#endif // ECHOLINE_RING_H
