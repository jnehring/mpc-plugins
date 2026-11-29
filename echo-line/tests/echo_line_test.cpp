// Measurements for Echo Line, run on the desktop.
//
//   tests/run.sh        (builds and runs this file; writes WAVs to build/tests/)
//
// Drives the plugin class directly: sets parameters between blocks (as the MPC does),
// renders test signals with a running transport and checks the numbers.

#include "../src/EchoLine.cpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr double kSr    = 44100.0;
constexpr int    kBlock = 128;
constexpr double kBpm   = 120.0;
int failures = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0)
{
    char buf[512]; std::snprintf(buf, sizeof(buf), f, a, b, c); return buf;
}

struct Stereo { std::vector<float> l, r; };

struct Rig
{
    EchoLine fx;
    double ppq = 0.0;
    bool playing = true;
    explicit Rig(std::function<void(EchoLine&)> setup = nullptr)
    {
        if (setup) setup(fx);
        fx.prepare(kSr, 512);
    }
    template <typename F>
    Stereo run(const std::vector<float>& inL, const std::vector<float>& inR, F perBlock, const std::vector<int>& sizes = {kBlock})
    {
        Stereo s{inL, inR};
        mpc::ScopedDenormalsOff ftz;
        size_t start = 0; int b = 0;
        while (start < inL.size())
        {
            perBlock(b, start);
            const int want = sizes[(size_t)b % sizes.size()];
            const int n = (int)std::min<size_t>((size_t)want, inL.size() - start);
            float* bufs[2] = {s.l.data() + start, s.r.data() + start};
            mpc::ProcessContext ctx;
            ctx.inputs = bufs; ctx.outputs = bufs;
            ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = n; ctx.sampleRate = kSr;
            ctx.transport.valid = ctx.transport.tempoValid = ctx.transport.ppqValid = true;
            ctx.transport.playing = playing;
            ctx.transport.bpm = kBpm;
            ctx.transport.ppqPos = ppq;
            fx.process(ctx);
            ppq += (double)n * kBpm / 60.0 / kSr;
            start += (size_t)n; ++b;
        }
        return s;
    }
    template <typename F>
    Stereo run(const std::vector<float>& in, F perBlock, const std::vector<int>& sizes = {kBlock}) { return run(in, in, perBlock, sizes); }
    Stereo run(const std::vector<float>& in) { return run(in, in, [](int, size_t) {}); }
};

std::vector<float> silence(double seconds) { return std::vector<float>((size_t)(seconds * kSr), 0.0f); }

std::vector<float> impulse(double seconds, size_t at = 100)
{
    std::vector<float> v = silence(seconds);
    v[at] = 0.5f;
    return v;
}

std::vector<float> sine(double hz, double seconds, float amp = 0.25f, double from = 0.0, double to = 1e9)
{
    std::vector<float> v((size_t)(seconds * kSr));
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double t = (double)i / kSr;
        v[i] = (t >= from && t < to) ? amp * (float)std::sin(2.0 * M_PI * hz * t) : 0.0f;
    }
    return v;
}

std::vector<float> noiseBurst(double seconds, double burst, float amp = 0.3f, unsigned seed = 42)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> d(-amp, amp);
    std::vector<float> v((size_t)(seconds * kSr), 0.0f);
    for (size_t i = 0; i < (size_t)(burst * kSr) && i < v.size(); ++i) v[i] = d(rng);
    return v;
}

// A 120 BPM loop: kick, hat on the off-beats, a short vocal-like tone every bar.
std::vector<float> beat(double seconds)
{
    std::vector<float> v((size_t)(seconds * kSr));
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> d(-1.0f, 1.0f);
    const double beatLen = 60.0 / kBpm;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double t = (double)i / kSr;
        const double inBeat = std::fmod(t, beatLen), inEighth = std::fmod(t, beatLen * 0.5), inBar = std::fmod(t, beatLen * 4);
        const double kick = std::sin(2.0 * M_PI * (50.0 * inBeat + 60.0 * (1.0 - std::exp(-inBeat * 30.0)) / 30.0)) * std::exp(-inBeat * 8.0);
        const double hat = (inEighth > beatLen * 0.25 ? 1.0 : 0.0) * d(rng) * std::exp(-(inEighth - beatLen * 0.25) * 60.0);
        const double voice = inBar < 0.3 ? std::sin(2.0 * M_PI * 440.0 * t + 0.3 * std::sin(2.0 * M_PI * 5.0 * t)) * std::sin(M_PI * inBar / 0.3) : 0.0;
        v[i] = (float)(0.45 * kick + 0.12 * hat + 0.3 * voice);
    }
    return v;
}

double rmsDb(const std::vector<float>& v, size_t from = 0, size_t to = 0)
{
    if (to == 0 || to > v.size()) to = v.size();
    double s = 0; size_t n = 0;
    for (size_t i = from; i < to; ++i) { s += (double)v[i] * v[i]; ++n; }
    return 10.0 * std::log10(s / (double)(n ? n : 1) + 1e-30);
}

double peak(const Stereo& s, size_t from = 0)
{
    double p = 0;
    for (size_t i = from; i < s.l.size(); ++i) p = std::max({p, (double)std::fabs(s.l[i]), (double)std::fabs(s.r[i])});
    return p;
}

bool finite(const Stereo& s)
{
    for (float x : s.l) if (!std::isfinite(x)) return false;
    for (float x : s.r) if (!std::isfinite(x)) return false;
    return true;
}

size_t argmaxAbs(const std::vector<float>& v, size_t from, size_t to)
{
    size_t best = from; float m = -1;
    for (size_t i = from; i < to && i < v.size(); ++i) if (std::fabs(v[i]) > m) { m = std::fabs(v[i]); best = i; }
    return best;
}

// Zero crossings per second from `from` to `to`: half the frequency of a clean tone.
double frequency(const std::vector<float>& v, size_t from, size_t to)
{
    int n = 0;
    for (size_t i = from + 1; i < to; ++i) if ((v[i - 1] < 0.0f) != (v[i] < 0.0f)) ++n;
    return (double)n / 2.0 / ((double)(to - from) / kSr);
}

// Power of one frequency (Goertzel) from `from` to `to`.
double toneDb(const std::vector<float>& v, size_t from, size_t to, double hz)
{
    const double w = 2.0 * M_PI * hz / kSr, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (size_t i = from; i < to; ++i) { const double s0 = v[i] + c * s1 - s2; s2 = s1; s1 = s0; }
    const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return 10.0 * std::log10(p / (double)(to - from) / (double)(to - from) + 1e-30);
}

// The same, averaged over 20 ms windows: robust against phase jumps between them.
double toneDbShort(const std::vector<float>& v, size_t from, size_t to, double hz)
{
    const size_t w = 882; double sum = 0; int n = 0;
    for (size_t a = from; a + w <= to; a += w) { sum += std::pow(10.0, toneDb(v, a, a + w, hz) / 10.0); ++n; }
    return 10.0 * std::log10(sum / (n ? n : 1) + 1e-30);
}

// Largest second difference of the output beyond what the input makes: clicks show up here.
double clickiness(const Stereo& out, size_t from)
{
    double m = 0;
    for (size_t i = from + 2; i < out.l.size(); ++i)
        m = std::max(m, (double)std::fabs(out.l[i] - 2 * out.l[i - 1] + out.l[i - 2]));
    return m;
}

void writeWav(const std::string& path, const Stereo& s)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::printf("INFO  could not write %s\n", path.c_str()); return; }
    const uint32_t n = (uint32_t)s.l.size(), dataBytes = n * 4, sr = (uint32_t)kSr, byteRate = sr * 4;
    const uint16_t ch = 2, bits = 16, align = 4, fmtTag = 1;
    const uint32_t riffSize = 36 + dataBytes, fmtSize = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riffSize, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmtSize, 4, 1, f); std::fwrite(&fmtTag, 2, 1, f); std::fwrite(&ch, 2, 1, f);
    std::fwrite(&sr, 4, 1, f); std::fwrite(&byteRate, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&dataBytes, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t v[2] = {(int16_t)std::lround(mpc::clamp(s.l[i], -1.0f, 1.0f) * 32767.0f),
                        (int16_t)std::lround(mpc::clamp(s.r[i], -1.0f, 1.0f) * 32767.0f)};
        std::fwrite(v, 2, 2, f);
    }
    std::fclose(f);
}

auto wetOnly(int machine, float ms, float fb)
{
    return [=](EchoLine& fx) {
        fx.set(kMachine, (float)machine);
        fx.set(kGrid, 0.0f);
        fx.set(kTime, positionOfMs(ms));
        fx.set(kFeedback, fb);
        fx.set(kMix, 100.0f);
        fx.set(kStereoMode, (float)kStereo);
        fx.set(kLowCut, 20.0f);
        fx.set(kDamping, 20000.0f);
        for (int i = 0; i < 4; ++i) fx.set(kColor1 + i, 0.0f);
    };
}

// ---------------------------------------------------------------------------------------
void testTimeScale()
{
    std::printf("\n== Time line ==\n");
    bool roundTrip = true;
    for (float ms : {1.0f, 3.3f, 10.0f, 27.0f, 50.0f, 125.0f, 375.0f, 1000.0f, 4000.0f, 7777.0f, 10000.0f})
        roundTrip &= std::fabs(msOfPosition(positionOfMs(ms)) / ms - 1.0f) < 1e-4f;
    check(roundTrip, "position <-> ms round trip from 1 ms to 10 s");
    check(std::fabs(positionOfMs(10.0f) - 0.08f) < 1e-5f && std::fabs(positionOfMs(50.0f) - 0.20f) < 1e-5f &&
          std::fabs(positionOfMs(4000.0f) - 0.88f) < 1e-5f, "segment corners at 8 %, 20 % and 88 %");
    const float p16 = positionOfMs(125.0f), p4 = positionOfMs(500.0f), p1 = positionOfMs(2000.0f);
    check(std::lround(p16 * 100) == 34 && std::lround(p4 * 100) == 56 && std::lround(p1 * 100) == 77,
          fmt("marks at 120 BPM: 1/16 %.0f %%, 1/4 %.0f %%, 1/1 %.0f %% (concept: 34, 56, 77)", p16 * 100, p4 * 100, p1 * 100));
    const float oct = positionOfMs(500.0f) - positionOfMs(250.0f);
    check(std::fabs(oct - 0.1076f) < 0.001f, fmt("a doubling between 50 ms and 4 s is %.2f %% of the travel", oct * 100));
    Mark m; nearestMark(380.0f, 120.0f, m);
    char name[16]; markName(m, name, sizeof(name));
    check(std::string(name) == "1/8D" && std::fabs(m.ms - 375.0f) < 0.01f, std::string("380 ms snaps to 1/8D at 120 BPM (got ") + name + ")");
}

void testEchoTime()
{
    std::printf("\n== Echo time ==\n");
    for (int machine = 0; machine < kNumMachines; ++machine)
    {
        if (machine == kReverse || machine == kShimmer) continue;
        Rig rig(wetOnly(machine, 250.0f, 0.0f));
        const auto in = impulse(1.0);
        const Stereo out = rig.run(in);
        const size_t at = argmaxAbs(out.l, 200, out.l.size());
        const long expect = 100 + 11025;
        const long slack = machine == kBBD ? 8 : 3;   // the BBD's low-pass delays the peak a little
        check(std::labs((long)at - expect) <= slack, std::string(kMachineNames[machine]) + fmt(": echo of an impulse after %.2f ms (250 ms set)", (double)(at - 100) * 1000.0 / kSr));
    }
    // Sync: a position near 1/4 lands exactly on 500 ms at 120 BPM
    Rig rig([](EchoLine& fx) { wetOnly(kDigital, 480.0f, 0.0f)(fx); fx.set(kGrid, 1.0f); });
    const Stereo out = rig.run(impulse(1.0));
    const size_t at = argmaxAbs(out.l, 200, out.l.size());
    check(std::labs((long)at - (100 + 22050)) <= 2, fmt("Grid Sync: 480 ms snaps to 1/4 = 500 ms (echo after %.2f ms)", (double)(at - 100) * 1000.0 / kSr));
    const float line = msOfPosition(rig.fx.get(kTimeLine));
    check(std::fabs(line - 500.0f) < 0.5f, fmt("Grid Sync: the red line (Time Line) sits on 1/4 too (%.1f ms)", line));
}

void testRouting()
{
    std::printf("\n== Routing ==\n");
    const auto in = beat(2.0);
    {
        Rig rig([](EchoLine& fx) { fx.set(kRouting, (float)kSend); fx.set(kMix, 0.0f); });
        const Stereo out = rig.run(in);
        size_t diff = 0;
        for (size_t i = 0; i < in.size(); ++i) diff += out.l[i] != in[i] || out.r[i] != in[i];
        check(diff == 0, "Send with Send at -inf: the dry signal passes bit for bit");
    }
    {
        Rig rig([](EchoLine& fx) { fx.set(kMix, 0.0f); });
        const Stereo out = rig.run(in);
        size_t diff = 0;
        for (size_t i = 0; i < in.size(); ++i) diff += out.l[i] != in[i];
        check(diff == 0, "Insert with Mix 0 %: the dry signal passes bit for bit");
    }
    {
        // Send: dry stays at full level, the echo is added on top
        Rig rig([](EchoLine& fx) { wetOnly(kDigital, 250.0f, 0.0f)(fx); fx.set(kRouting, (float)kSend); fx.set(kMix, 50.0f); });
        const Stereo out = rig.run(impulse(1.0));
        check(std::fabs(out.l[100] - 0.5f) < 1e-6f && std::fabs(out.l[100 + 11025]) > 0.3f,
              fmt("Send: dry impulse unchanged (%.3f), echo at 0 dB send (%.3f)", out.l[100], out.l[100 + 11025]));
    }
    {
        // Throw opens the send while held: only what is played then is echoed
        const auto two = [] { auto v = silence(3.0); for (int k = 0; k < 2000; ++k) { v[(size_t)(0.2 * kSr) + k] = 0.3f * std::sin(k * 0.05f); v[(size_t)(1.2 * kSr) + k] = 0.3f * std::sin(k * 0.05f); } return v; }();
        Rig rig([](EchoLine& fx) { wetOnly(kDigital, 500.0f, 30.0f)(fx); fx.set(kRouting, (float)kSend); fx.set(kMix, 0.0f); });
        const Stereo out = rig.run(two, [&](int, size_t start) { rig.fx.set(kThrow, start > 1.1 * kSr && start < 1.3 * kSr ? 1.0f : 0.0f); });
        const double first = rmsDb(out.l, (size_t)(0.7 * kSr), (size_t)(0.75 * kSr));
        const double second = rmsDb(out.l, (size_t)(1.7 * kSr), (size_t)(1.75 * kSr));
        check(first < -80.0 && second > -30.0, fmt("Throw: first phrase not echoed (%.0f dB), the thrown one is (%.0f dB)", first, second));
    }
    {
        // Throw shows the Send at 0 dB while held and gives the old value back
        Rig rig([](EchoLine& fx) { fx.set(kRouting, (float)kSend); fx.set(kMix, 0.0f); });
        rig.fx.set(kThrow, 1.0f);
        rig.run(silence(0.05));
        const float during = rig.fx.get(kMix);
        rig.fx.set(kThrow, 0.0f);
        rig.run(silence(0.05));
        check(std::lround(during) == 50 && std::lround(rig.fx.get(kMix)) == 0,
              fmt("Throw held: Send shows 0 dB (%.0f %%), released: back to -inf (%.0f %%)", during, rig.fx.get(kMix)));
    }
}

void testStability()
{
    std::printf("\n== Stability (every machine) ==\n");
    for (int machine = 0; machine < kNumMachines; ++machine)
    {
        const std::string name = kMachineNames[machine];
        {
            Rig rig([&](EchoLine& fx) { fx.set(kMachine, (float)machine); fx.set(kFeedback, 150.0f); fx.set(kMix, 100.0f);
                                         for (int i = 0; i < 4; ++i) fx.set(kColor1 + i, 100.0f); });
            const Stereo out = rig.run(noiseBurst(12.0, 0.5, 0.9f));
            const double tail = rmsDb(out.l, (size_t)(10 * kSr));
            check(finite(out) && peak(out) <= 1.0001, std::string(name + "") + fmt(": Feedback 150 %%, all colours 100 %%: peak %.3f, still %.0f dB after 10 s", peak(out), tail));
        }
        {
            Rig rig([&](EchoLine& fx) { fx.set(kMachine, (float)machine); });
            std::mt19937 rng((unsigned)machine + 1);
            std::uniform_real_distribution<float> u(0.0f, 1.0f);
            const Stereo out = rig.run(beat(6.0), [&](int b, size_t) {
                if (b % 7 == 0) for (int p = 0; p < kNumParams; ++p) if (p != kMachine && p != kTempo && p != kLoopState && p != kTimeLine) rig.fx.setNormalised(p, u(rng));
            }, {7, 64, 128, 512, 33, 1, 256});
            check(finite(out) && peak(out) < 4.0, std::string(name + "") + fmt(": random parameter jumps, blocks 1 to 512 frames: finite, peak %.2f", peak(out)));
        }
    }
}

void testTimeChanges()
{
    std::printf("\n== Changing Time ==\n");
    // Digital: the pitch stays while Time moves; Tape: it bends
    for (int machine : {(int)kDigital, (int)kTape})
    {
        Rig rig(wetOnly(machine, 300.0f, 0.0f));
        const auto in = sine(440.0, 4.0, 0.25f);
        const Stereo out = rig.run(in, [&](int, size_t start) {
            const double t = (double)start / kSr;
            if (t > 1.0) rig.fx.set(kTime, positionOfMs((float)(300.0 + (t - 1.0) * 300.0)));   // slowly longer
        });
        // a head moving away at 0.3 s/s reads at 0.7 x speed: 440 Hz becomes 308 Hz
        const size_t a = (size_t)(2.0 * kSr), b = (size_t)(3.5 * kSr);
        const double at440 = toneDbShort(out.l, a, b, 440.0), at308 = toneDbShort(out.l, a, b, 308.0);
        if (machine == kDigital) check(at440 > at308 + 10.0, fmt("Digital: Time growing by 300 ms/s, the pitch stays (440 Hz %.0f dB, 308 Hz %.0f dB)", at440, at308));
        else check(at308 > at440 + 10.0, fmt("Tape: Time growing by 300 ms/s, the pitch drops to 308 Hz (308 Hz %.0f dB, 440 Hz %.0f dB)", at308, at440));
        check(clickiness(out, (size_t)(1.0 * kSr)) < 0.08, std::string(kMachineNames[machine]) + fmt(": no clicks while Time moves (largest bend %.3f)", clickiness(out, (size_t)kSr)));
    }
}

void testTapeBend()
{
    std::printf("\n== Tape: an audible bend when Time jumps ==\n");
    // Motor at its default 40 %; Time jumps from 375 ms to 400 ms (like the tempo going from 120 to 112.5 BPM)
    Rig rig([](EchoLine& fx) { wetOnly(kTape, 375.0f, 0.0f)(fx); fx.set(kColor4, 40.0f); });
    const auto in = sine(440.0, 3.0, 0.25f);
    const Stereo out = rig.run(in, [&](int, size_t start) { if (start >= (size_t)(1.5 * kSr)) rig.fx.set(kTime, positionOfMs(400.0f)); });
    double lowest = 1e9;
    for (size_t a = (size_t)(1.5 * kSr); a + 1764 < (size_t)(2.2 * kSr); a += 441)
    {
        double best = 0, bestHz = 0;
        for (double hz = 200; hz <= 460; hz += 2) { const double p = toneDb(out.l, a, a + 1764, hz); if (bestHz == 0 || p > best) { best = p; bestHz = hz; } }
        lowest = std::min(lowest, bestHz);
    }
    const double st = 12.0 * std::log2(lowest / 440.0);
    check(st < -1.5, fmt("a 25 ms jump bends the echoes by %.1f semitones (440 Hz down to %.0f Hz)", st, lowest));
    const double after = frequency(out.l, (size_t)(2.6 * kSr), (size_t)(2.95 * kSr));
    check(std::fabs(after - 440.0) < 3.0, fmt("then the pitch settles back at %.1f Hz", after));
}

void testFreezeAndColours()
{
    std::printf("\n== Freeze, colour memory, Tap ==\n");
    {
        Rig rig([](EchoLine& fx) { wetOnly(kTape, 300.0f, 40.0f)(fx); });
        const auto in = noiseBurst(6.0, 0.25, 0.3f);
        const Stereo out = rig.run(in, [&](int, size_t start) { if (start >= (size_t)(0.5 * kSr) && start < (size_t)(0.5 * kSr) + kBlock) rig.fx.set(kFreeze, 1.0f); });
        const double a = rmsDb(out.l, (size_t)(1.0 * kSr), (size_t)(2.0 * kSr)), b = rmsDb(out.l, (size_t)(5.0 * kSr), (size_t)(6.0 * kSr));
        check(std::fabs(a - b) < 1.5 && a > -40.0, fmt("Freeze holds the echo: %.1f dB after 1 s, %.1f dB after 5 s", a, b));
        check(std::lround(rig.fx.get(kFeedback)) == 100, fmt("Freeze sets Feedback to 100 %% (now %.0f %%)", rig.fx.get(kFeedback)));
        rig.fx.set(kFreeze, 0.0f);
        rig.run(silence(0.1));
        check(std::lround(rig.fx.get(kFeedback)) == 40, fmt("Freeze off gives Feedback back (%.0f %%)", rig.fx.get(kFeedback)));
    }
    {
        Rig rig([](EchoLine& fx) { fx.set(kMachine, (float)kDigital); });
        rig.run(silence(0.05));
        rig.fx.set(kColor1, 77.0f);
        rig.run(silence(0.05));
        rig.fx.set(kMachine, (float)kTape);
        rig.run(silence(0.05));
        const float tapeC1 = rig.fx.get(kColor1);
        rig.fx.set(kMachine, (float)kDigital);
        rig.run(silence(0.05));
        check(std::lround(tapeC1) == 25 && std::lround(rig.fx.get(kColor1)) == 77,
              fmt("each machine keeps its colours (Tape shows %.0f, Digital back at %.0f)", tapeC1, rig.fx.get(kColor1)));
        std::vector<uint8_t> extra; rig.fx.saveExtraState(extra);
        EchoLine other; other.loadExtraState(extra.data(), extra.size());
        check(std::lround(other.colorMemory(kDigital, 0)) == 77, "the colour memory travels with the project state");
    }
    {
        Rig rig;
        rig.fx.set(kCapture, 1.0f);
        rig.run(silence(0.1));
        const bool stillOn = rig.fx.getBool(kCapture);
        rig.run(silence(0.2));
        check(stillOn && !rig.fx.getBool(kCapture), "Capture switches itself off again after 0.15 s (Tap likewise)");
    }
    {
        Rig rig;
        const Stereo out = rig.run(silence(2.0), [&](int, size_t start) {
            const size_t t1 = (size_t)(0.3 * kSr), t2 = t1 + (size_t)(0.43 * kSr), t3 = t2 + (size_t)(0.43 * kSr);
            bool down = false;
            for (size_t t : {t1, t2, t3}) if (start >= t && start < t + 4 * kBlock) down = true;
            rig.fx.set(kTap, down ? 1.0f : 0.0f);
        });
        (void)out;
        const float ms = msOfPosition(rig.fx.get(kTime));
        check(std::fabs(ms - 430.0f) < 6.0f && rig.fx.getInt(kGrid) == 0, fmt("Tap: three taps 430 ms apart set Time to %.1f ms and Grid to Free", ms));
    }
}

void testLoop()
{
    std::printf("\n== LOOP: capture, freeze, reshape ==\n");
    // The workflow from the concept note: Send, Send closed, Sync, 1/16; Capture; a scream.
    auto setup = [](EchoLine& fx) {
        fx.set(kRouting, (float)kSend); fx.set(kMix, 0.0f); fx.set(kGrid, 1.0f); fx.set(kTime, positionOfMs(125.0f));
        fx.set(kMachine, (float)kDigital); for (int i = 0; i < 4; ++i) fx.set(kColor1 + i, 0.0f);
        fx.set(kLowCut, 20.0f); fx.set(kDamping, 20000.0f);
    };
    const auto scream = sine(600.0, 6.0, 0.3f, 1.0, 1.6);
    Rig rig(setup);
    int stateAt05 = -1, stateAt105 = -1;
    const Stereo out = rig.run(scream, [&](int, size_t start) {
        if (start >= (size_t)(0.3 * kSr) && start < (size_t)(0.3 * kSr) + 2 * kBlock) rig.fx.set(kCapture, 1.0f);
        else rig.fx.set(kCapture, 0.0f);
        if (start / kBlock == (size_t)(0.5 * kSr) / kBlock) stateAt05 = rig.fx.getInt(kLoopState);
        if (start / kBlock == (size_t)(1.05 * kSr) / kBlock) stateAt105 = rig.fx.getInt(kLoopState);
    });
    check(stateAt05 == kStateArmed, fmt("Capture arms (state %.0f at 0.5 s, 1 = Armed)", stateAt05));
    check(stateAt105 == kStateRec || stateAt105 == kStateLoop, fmt("the scream starts the recording (state %.0f at 1.05 s, 2 = Rec, 3 = Loop)", stateAt105));
    check(rig.fx.getInt(kLoopState) == kStateLoop && rig.fx.getBool(kFreeze) && std::lround(rig.fx.get(kFeedback)) == 100,
          "after one loop length: LOOP, Freeze on, Feedback 100 %");
    const double during = rmsDb(out.l, (size_t)(3.0 * kSr), (size_t)(5.9 * kSr));
    const double f = frequency(out.l, (size_t)(3.0 * kSr), (size_t)(5.9 * kSr)) ;
    check(during > -20.0 && std::fabs(f - 600.0) < 20.0, fmt("the captured 1/16 repeats endlessly after the scream (%.1f dB, %.0f Hz)", during, f));
    check(std::fabs(rig.fx.engine().loopLengthMs() - 125.0f) < 0.1f, fmt("loop length %.2f ms = 1/16 at 120 BPM", rig.fx.engine().loopLengthMs()));

    // Pitch +12 doubles the frequency, Speed 1/2 halves it
    rig.fx.set(kPitch, 12.0f);
    Stereo up = rig.run(silence(2.0));
    const double fUp = frequency(up.l, (size_t)(0.5 * kSr), (size_t)(1.9 * kSr));
    check(std::fabs(fUp - 1200.0) < 40.0, fmt("Pitch +12: %.0f Hz", fUp));
    rig.fx.set(kPitch, 0.0f); rig.fx.set(kSpeed, 0.5f);
    Stereo down = rig.run(silence(2.0));
    const double fDown = frequency(down.l, (size_t)(0.5 * kSr), (size_t)(1.9 * kSr));
    check(std::fabs(fDown - 300.0) < 15.0, fmt("Speed x0.5: %.0f Hz", fDown));
    rig.fx.set(kSpeed, 1.0f);
    rig.fx.set(kVoices, 4.0f);   // Minor: +3 +7
    Stereo chord = rig.run(silence(1.0));
    check(finite(chord) && rmsDb(chord.l, (size_t)(0.3 * kSr)) > -25.0, "Voices Minor sounds");
    rig.fx.set(kVoices, 0.0f);
    rig.fx.set(kLength, 3.0f); rig.fx.set(kPosition, 50.0f);
    Stereo stut = rig.run(silence(1.0));
    check(finite(stut) && rmsDb(stut.l, (size_t)(0.3 * kSr)) > -25.0, "Length 1/8 at Position 50 % keeps playing");
    rig.fx.set(kLength, 0.0f);
    // Feedback below 100 % lets it fade
    rig.fx.set(kFeedback, 90.0f);
    Stereo fade = rig.run(silence(3.0));
    const double early = rmsDb(fade.l, (size_t)(0.2 * kSr), (size_t)(0.5 * kSr)), late = rmsDb(fade.l, (size_t)(2.5 * kSr), (size_t)(3.0 * kSr));
    check(late < early - 10.0, fmt("Feedback 90 %% in Freeze: the loop fades (%.0f dB -> %.0f dB)", early, late));
    // Freeze off: feedback back to the old value (40 %)
    rig.fx.set(kFreeze, 0.0f);
    rig.run(silence(0.1));
    check(rig.fx.getInt(kLoopState) == kStateEmpty && std::lround(rig.fx.get(kFeedback)) == 40, "Freeze off: state EMPTY, Feedback back at 40 %");
}

void testCpu()
{
    std::printf("\n== CPU (desktop, for orientation; Time moving, all colours 60 %%) ==\n");
    const auto in = beat(10.0);
    for (int machine = 0; machine < kNumMachines; ++machine)
    {
        Rig rig([&](EchoLine& fx) { fx.set(kMachine, (float)machine); for (int i = 0; i < 4; ++i) fx.set(kColor1 + i, 60.0f); });
        const auto t0 = std::chrono::steady_clock::now();
        rig.run(in, [&](int b, size_t) { rig.fx.set(kTime, (float)(0.45 + 0.1 * std::sin(b * 0.01))); });
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("INFO  %-8s %.3f %% of real time\n", kMachineNames[machine], secs / 10.0 * 100.0);
    }
    Rig rig([](EchoLine& fx) { fx.set(kPitch, 7.0f); fx.set(kVoices, 3.0f); fx.set(kFreeze, 1.0f); fx.set(kMachine, (float)kShimmer); });
    const auto t0 = std::chrono::steady_clock::now();
    rig.run(in);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("INFO  worst case (Shimmer, Freeze, Pitch, two Voices) %.3f %% of real time\n", secs / 10.0 * 100.0);
}

void writeListeningFiles(const std::string& dir)
{
    std::printf("\n== Listening files ==\n");
    const auto in = beat(16.0);
    writeWav(dir + "/00_dry.wav", Stereo{in, in});
    for (int machine = 0; machine < kNumMachines; ++machine)
    {
        // 1/8D for 6 s, then Time glides to 1/4 and to 120 ms, Feedback 55 %
        Rig rig([&](EchoLine& fx) { fx.set(kMachine, (float)machine); fx.set(kFeedback, 55.0f); fx.set(kMix, 40.0f); });
        const Stereo out = rig.run(in, [&](int, size_t start) {
            const double t = (double)start / kSr;
            if (t > 6.0 && t < 8.0) { rig.fx.set(kGrid, 0.0f); rig.fx.set(kTime, positionOfMs((float)(375.0 + (t - 6.0) * 62.5))); }
            if (t > 10.0 && t < 12.0) rig.fx.set(kTime, positionOfMs((float)(500.0 - (t - 10.0) * 190.0)));
        });
        std::string name = kMachineNames[machine];
        for (char& ch : name) ch = (char)std::tolower((unsigned char)ch);
        char path[512];
        std::snprintf(path, sizeof(path), "%s/%02d_%s.wav", dir.c_str(), machine + 1, name.c_str());
        writeWav(path, out);
    }
    {
        // The scream workflow: capture at 2 s, Pitch +7 and Minor voices from 6 s, Length 1/4 at 10 s
        auto scream = sine(523.0, 16.0, 0.35f, 2.05, 2.6);
        for (size_t i = 0; i < in.size(); ++i) scream[i] += in[i] * 0.6f;
        Rig rig([](EchoLine& fx) { fx.set(kRouting, (float)kSend); fx.set(kMix, 0.0f); fx.set(kTime, positionOfMs(250.0f)); });
        const Stereo out = rig.run(scream, [&](int, size_t start) {
            const double t = (double)start / kSr;
            rig.fx.set(kCapture, t > 1.95 && t < 2.0 ? 1.0f : 0.0f);
            if (t > 6.0) { rig.fx.set(kPitch, 7.0f); rig.fx.set(kVoices, 4.0f); }
            if (t > 10.0) rig.fx.set(kLength, 2.0f);
            if (t > 13.0) rig.fx.set(kFeedback, 85.0f);
        });
        writeWav(dir + "/07_loop_capture.wav", out);
    }
    std::printf("INFO  wrote 8 WAV files to %s\n", dir.c_str());
}

} // namespace

int main(int argc, char** argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string outDir = argc > 1 ? argv[1] : ".";
    testTimeScale();
    testEchoTime();
    testRouting();
    testTimeChanges();
    testTapeBend();
    testFreezeAndColours();
    testLoop();
    testStability();
    testCpu();
    writeListeningFiles(outDir);
    std::printf("\nResult: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
