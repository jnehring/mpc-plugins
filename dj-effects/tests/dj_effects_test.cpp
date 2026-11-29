// Measurements for all DJ Effects modes, run on the desktop.
//
//   tests/run.sh        (builds and runs this file; writes WAVs to build/tests/)
//
// The SDK's host_sim renders with default parameters only (Macro 0 = no effect), so this
// drives the plugin class directly: it sets the parameters between blocks, renders test
// signals and fast knob moves with a running transport, and checks the numbers.

#include "../src/DJEffects.cpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr double kSr    = 44100.0;
constexpr int    kBlock = 128;
constexpr double kBpm   = 124.0;
int failures = 0;

const char* kModeNames[kNumModes] = {"DJ Filter", "Space", "Dub Echo", "Noise", "Crush", "Gate",
                                     "Roll", "Jet", "Barber Pole", "Wash Out", "Tape Stop"};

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
    DJEffects fx;
    double ppq = 0.0;
    Rig(int mode, float macro = 0.0f, float character = 30.0f)
    {
        fx.set(kMode, (float)mode);
        fx.set(kMacro, macro);
        fx.set(kCharacter, character);
        fx.prepare(kSr, 512);
    }
    // Renders `in` (the same signal on both channels unless `inR` is given) block by block.
    // `perBlock(blockIndex)` may change parameters between blocks. Block sizes vary when
    // `blockSizes` is given.
    template <typename F>
    Stereo run(const std::vector<float>& in, F perBlock, const std::vector<int>& blockSizes = {kBlock})
    {
        Stereo s{in, in};
        mpc::ScopedDenormalsOff ftz;   // what the framework does around every process() call
        size_t start = 0; int b = 0;
        while (start < in.size())
        {
            perBlock(b);
            const int want = blockSizes[(size_t)b % blockSizes.size()];
            const int n = (int)std::min<size_t>((size_t)want, in.size() - start);
            float* bufs[2] = {s.l.data() + start, s.r.data() + start};
            mpc::ProcessContext ctx;
            ctx.inputs = bufs; ctx.outputs = bufs;      // in place, like the MPC
            ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = n; ctx.sampleRate = kSr;
            ctx.transport.valid = ctx.transport.tempoValid = ctx.transport.ppqValid = true;
            ctx.transport.playing = true;
            ctx.transport.bpm = kBpm;
            ctx.transport.ppqPos = ppq;
            fx.process(ctx);
            ppq += (double)n * kBpm / 60.0 / kSr;
            start += (size_t)n; ++b;
        }
        return s;
    }
    Stereo run(const std::vector<float>& in) { return run(in, [](int) {}); }
};

double blockTime(int b) { return (double)b * kBlock / kSr; }

std::vector<float> sine(double hz, double seconds, float amp = 0.25f)
{
    std::vector<float> v((size_t)(seconds * kSr));
    for (size_t i = 0; i < v.size(); ++i) v[i] = amp * (float)std::sin(2.0 * M_PI * hz * (double)i / kSr);
    return v;
}

std::vector<float> noise(double seconds, float amp = 0.25f, unsigned seed = 42)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> d(-amp, amp);
    std::vector<float> v((size_t)(seconds * kSr));
    for (float& x : v) x = d(rng);
    return v;
}

// A simple 124 BPM loop: kick, noise hat on the off-beats and a saw bass. Peaks near -6 dBFS.
std::vector<float> beat(double seconds)
{
    std::vector<float> v((size_t)(seconds * kSr));
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> d(-1.0f, 1.0f);
    const double beatLen = 60.0 / kBpm;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double t = (double)i / kSr;
        const double inBeat = std::fmod(t, beatLen);
        const double inEighth = std::fmod(t, beatLen * 0.5);
        const double kick = std::sin(2.0 * M_PI * (50.0 * inBeat + 60.0 * (1.0 - std::exp(-inBeat * 30.0)) / 30.0))
                            * std::exp(-inBeat * 8.0);
        const double hat = (inEighth > beatLen * 0.25 ? 1.0 : 0.0) * d(rng) * std::exp(-(inEighth - beatLen * 0.25) * 60.0);
        const int bar16 = (int)(t / (beatLen * 0.25)) % 16;
        const double bassHz = (bar16 < 8 ? 55.0 : 65.4);
        const double saw = 2.0 * std::fmod(t * bassHz, 1.0) - 1.0;
        v[i] = (float)(0.5 * kick + 0.15 * hat + 0.12 * saw);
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

double peak(const Stereo& s)
{
    double p = 0;
    for (float x : s.l) p = std::max(p, (double)std::fabs(x));
    for (float x : s.r) p = std::max(p, (double)std::fabs(x));
    return p;
}

bool finite(const Stereo& s)
{
    for (float x : s.l) if (!std::isfinite(x)) return false;
    for (float x : s.r) if (!std::isfinite(x)) return false;
    return true;
}

// Samples (both channels) that differ from the input from `from` on.
size_t differing(const Stereo& out, const std::vector<float>& in, size_t from = 0)
{
    size_t d = 0;
    for (size_t i = from; i < in.size(); ++i) { if (out.l[i] != in[i]) ++d; if (out.r[i] != in[i]) ++d; }
    return d;
}

// Difference between output and input, in dB relative to the input.
double changeDb(const Stereo& out, const std::vector<float>& in, size_t from = 0)
{
    std::vector<float> diff(in.size() - from);
    for (size_t i = from; i < in.size(); ++i) diff[i - from] = out.l[i] - in[i];
    return rmsDb(diff) - rmsDb(in, from);
}

// Largest sample-to-sample step of the output minus that of the input: a click shows up as
// a step far larger than the signal itself makes.
double extraStep(const std::vector<float>& in, const Stereo& out)
{
    double inMax = 0, outMax = 0;
    for (size_t i = 1; i < in.size(); ++i)
    {
        inMax  = std::max(inMax,  (double)std::fabs(in[i] - in[i - 1]));
        outMax = std::max(outMax, (double)std::fabs(out.l[i] - out.l[i - 1]));
        outMax = std::max(outMax, (double)std::fabs(out.r[i] - out.r[i - 1]));
    }
    return outMax - inMax;
}

double gainAt(int mode, float macro, float character, double hz)
{
    Rig rig(mode, macro, character);
    const std::vector<float> in = sine(hz, 1.0);
    const Stereo out = rig.run(in);
    return rmsDb(out.l, in.size() / 2) - rmsDb(in, in.size() / 2);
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

// --------------------------------------------------------------------------------------
// DJ Filter: the measurements from version 1.0
// --------------------------------------------------------------------------------------
void testDjFilter()
{
    std::printf("\n== DJ Filter: frequency response (Character 30 %%) ==\n");
    const double freqs[] = {50, 200, 1000, 5000, 15000};
    const float macros[] = {-100, -75, -50, -25, -10, 10, 25, 50, 75, 100};
    double g[10][5];
    std::printf("      Macro    ");
    for (double f : freqs) std::printf("%8.0f Hz", f);
    std::printf("\n");
    for (int m = 0; m < 10; ++m)
    {
        std::printf("      %+5.0f %%  ", macros[m]);
        for (int k = 0; k < 5; ++k) { g[m][k] = gainAt(kModeDjFilter, macros[m], 30.0f, freqs[k]); std::printf("%9.1f dB", g[m][k]); }
        std::printf("\n");
    }
    check(g[0][0] > -6.0 && g[0][2] < -40.0, fmt("Macro -100 %%: 50 Hz passes (%.1f dB), 1 kHz is gone (%.1f dB)", g[0][0], g[0][2]));
    check(g[9][4] > -3.0 && g[9][2] < -30.0, fmt("Macro +100 %%: 15 kHz passes (%.1f dB), 1 kHz is gone (%.1f dB)", g[9][4], g[9][2]));
    check(std::fabs(g[4][1]) < 1.0 && std::fabs(g[5][2]) < 1.0, fmt("Macro +-10 %%: the mids are untouched (%.2f dB, %.2f dB)", g[4][1], g[5][2]));

    for (float character : {0.0f, 30.0f, 100.0f})
    {
        double best = -200;
        for (double hz = 300; hz < 5000; hz *= 1.06) best = std::max(best, gainAt(kModeDjFilter, -50.0f, character, hz));
        std::printf("INFO  Character %3.0f %%: resonant peak of the lowpass at Macro -50 %% = %+.1f dB\n", character, best);
        if (character == 0.0f)   check(best < 0.5, fmt("Character 0 %%: no resonant peak (%+.1f dB)", best));
        if (character == 100.0f) check(best > 8.0 && best < 16.0, fmt("Character 100 %%: clear peak, not extreme (%+.1f dB)", best));
    }
}

// --------------------------------------------------------------------------------------
// Checks every mode gets
// --------------------------------------------------------------------------------------
void testCommon(int mode)
{
    std::printf("\n== %s ==\n", kModeNames[mode]);
    const std::vector<float> loop = beat(4.0);

    // 1. Centre: bit-exact.
    {
        Rig rig(mode, 0.0f);
        const Stereo out = rig.run(loop);
        check(differing(out, loop) == 0, fmt("centre: output is bit-identical to the input (%.0f samples differ)", (double)differing(out, loop)));
    }
    // 2. Both ends do something audible.
    for (float macro : {-100.0f, 100.0f})
    {
        Rig rig(mode, macro);
        const Stereo out = rig.run(loop);
        const double change = changeDb(out, loop, (size_t)kSr);
        std::printf("INFO  Macro %+4.0f %%: change vs dry %+.1f dB, output rms %.1f dBFS, peak %.2f\n",
                    macro, change, rmsDb(out.l, (size_t)kSr), peak(out));
        check(change > -20.0, fmt("Macro %+.0f %%: clearly audible (difference %+.1f dB)", macro, change));
        check(peak(out) < 1.5, fmt("Macro %+.0f %%: level stays sane (peak %.2f)", macro, peak(out)));
    }
    // 3. Back to the centre: tails die away and the output is the input again.
    {
        const std::vector<float> in = beat(24.0);
        Rig rig(mode, 0.0f, 100.0f);
        const Stereo out = rig.run(in, [&](int b) {
            const double t = blockTime(b);
            rig.fx.set(kMacro, t < 1.0 ? -100.0f : (t < 2.0 ? 100.0f : 0.0f));
        });
        size_t firstExact = in.size();
        for (size_t i = in.size(); i-- > 0;) { if (out.l[i] != in[i] || out.r[i] != in[i]) break; firstExact = i; }
        const double settle = (double)firstExact / kSr - 2.0;
        std::printf("INFO  after returning to the centre the output is exact dry again after %.2f s\n", settle);
        check(firstExact < in.size() - (size_t)kSr, fmt("back at the centre: exact dry again within 21 s (after %.2f s)", settle));
    }
    // 4. Stress: random knob jumps, random Character, block sizes 32 / 128 / 512 / 7.
    {
        const std::vector<float> in = beat(12.0);
        Rig rig(mode, 0.0f);
        std::mt19937 rng(1234u + (unsigned)mode);
        std::uniform_real_distribution<float> knob(-100.0f, 100.0f), ch(0.0f, 100.0f);
        const Stereo out = rig.run(in, [&](int b) {
            if (b % 37 == 0) rig.fx.set(kMacro, knob(rng));
            if (b % 101 == 0) rig.fx.set(kCharacter, ch(rng));
            if (b % 211 == 0) rig.fx.set(kBeat, (float)(rng() % 17));
        }, {32, 128, 512, 7});
        check(finite(out), "random knob jumps with odd block sizes: output stays finite");
        check(peak(out) < 2.0, fmt("random knob jumps: peak stays below +6 dBFS (%.2f)", peak(out)));
    }
    // 5. Slow full sweep: smooth (no clicks) on a sine.
    {
        const std::vector<float> in = sine(220.0, 8.0);
        Rig rig(mode, 0.0f);
        const Stereo out = rig.run(in, [&](int b) {
            rig.fx.set(kMacro, (float)(-100.0 * std::sin(2.0 * M_PI * blockTime(b) / 8.0)));
        });
        const double step = extraStep(in, out);
        std::printf("INFO  slow sweep over a 220 Hz sine: largest extra sample step %.4f (the sine's own: 0.0078)\n", step);
        // Gate, Crush, Roll and Noise make steps on purpose (chops, quantisation, loop points,
        // white noise).
        const bool stepsByDesign = mode == kModeGate || mode == kModeCrush || mode == kModeRoll || mode == kModeNoise;
        if (!stepsByDesign) check(step < 0.1, fmt("slow sweep: no clicks (extra step %.4f)", step));
    }
}

// --------------------------------------------------------------------------------------
// Mode-specific behaviour
// --------------------------------------------------------------------------------------
void testSpecific()
{
    std::printf("\n== Mode-specific checks ==\n");

    // Dub Echo: the first repeat arrives one Beat (1/8 at 124 BPM) after the input.
    {
        std::vector<float> in((size_t)kSr * 2, 0.0f);
        Rig rig(kModeDubEcho, 60.0f);
        rig.run(std::vector<float>((size_t)kSr, 0.0f));   // let the knob settle
        in[100] = 0.8f;
        const Stereo out = rig.run(in);
        size_t at = 0; float best = 0.0f;
        for (size_t i = 200; i < out.l.size(); ++i) if (std::fabs(out.l[i]) > best) { best = std::fabs(out.l[i]); at = i; }
        const double expect = 100.0 + 0.5 * 60.0 / kBpm * kSr;
        check(std::fabs((double)at - expect) < 40.0, fmt("Dub Echo: first repeat at %.0f samples, expected %.0f (1/8 at 124 BPM)", (double)at, expect));
    }
    // Wash Out: far right freezes the tail; it sustains after the input stops.
    {
        std::vector<float> in = noise(1.5, 0.3f);
        in.resize((size_t)(kSr * 6.0), 0.0f);
        Rig rig(kModeWashOut, 100.0f);
        const Stereo out = rig.run(in);
        const double early = rmsDb(out.l, (size_t)(kSr * 2.0), (size_t)(kSr * 2.5));
        const double late  = rmsDb(out.l, (size_t)(kSr * 5.5), (size_t)(kSr * 6.0));
        check(late > early - 3.0 && late > -50.0, fmt("Wash Out: frozen tail holds (%.1f dB at 2 s, %.1f dB at 5.5 s)", early, late));
    }
    // Tape Stop: far left with Character 0 stops the tape: silence after it has stopped.
    {
        const std::vector<float> in = beat(3.0);
        Rig rig(kModeTapeStop, -100.0f, 0.0f);
        const Stereo out = rig.run(in);
        check(rmsDb(out.l, (size_t)(kSr * 1.0)) < -60.0, fmt("Tape Stop: the tape stands still at the far left (%.1f dBFS)", rmsDb(out.l, (size_t)(kSr * 1.0))));
        Rig slow(kModeTapeStop, -100.0f, 100.0f);
        const Stereo o2 = slow.run(in);
        const double during = rmsDb(o2.l, (size_t)(kSr * 0.2), (size_t)(kSr * 0.6));
        check(during > -30.0, fmt("Tape Stop: Character 100 %% brakes slowly (still %.1f dBFS 0.2-0.6 s in)", during));
    }
    // Roll: the output repeats with the loop length (Macro +60 %: Beat / 2 = 1/16).
    {
        const std::vector<float> in = noise(3.0);
        Rig rig(kModeRoll, 60.0f, 0.0f);
        const Stereo out = rig.run(in);
        const size_t len = (size_t)(2.0 * 0.5 * 60.0 / kBpm * kSr) >> 2;   // 2 x Beat, step 2
        double match = 0, energy = 0;
        for (size_t i = (size_t)kSr; i < (size_t)kSr * 2; ++i)
        {
            match += (double)out.l[i] * out.l[i + len];
            energy += (double)out.l[i] * out.l[i];
        }
        check(match / energy > 0.8, fmt("Roll: output repeats every %.0f samples (1/16; correlation %.2f)", (double)len, match / energy));
    }
    // Gate: far right chops the signal: quiet gaps between pulses.
    {
        const std::vector<float> in = sine(440.0, 3.0);
        Rig rig(kModeGate, 100.0f, 30.0f);
        const Stereo out = rig.run(in);
        double lo = 1e9, hi = -1e9;
        for (size_t s = (size_t)kSr; s + 256 < out.l.size(); s += 256)
        {
            const double r = rmsDb(out.l, s, s + 256);
            lo = std::min(lo, r); hi = std::max(hi, r);
        }
        check(hi - lo > 40.0, fmt("Gate: open %.1f dB vs closed %.1f dB", hi, lo));
    }
    // Mode change: cycling through all modes with the knob held does not click or blow up.
    {
        const std::vector<float> in = sine(220.0, 8.0);
        Rig rig(kModeDjFilter, -60.0f, 30.0f);
        const Stereo out = rig.run(in, [&](int b) { if (b % 25 == 0) rig.fx.set(kMode, (float)((b / 25) % kNumModes)); });
        check(finite(out) && peak(out) < 1.5, fmt("changing modes every 70 ms: finite, peak %.2f", peak(out)));
    }
}

void testCpu()
{
    std::printf("\n== CPU (desktop, for orientation; the knob moves all the time, Character 100 %%) ==\n");
    const std::vector<float> in = beat(10.0);
    for (int mode = 0; mode < kNumModes; ++mode)
    {
        Rig rig(mode, 0.0f, 100.0f);
        const auto t0 = std::chrono::steady_clock::now();
        rig.run(in, [&](int b) { rig.fx.set(kMacro, (float)(100.0 * std::sin(b * 0.01))); });
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("INFO  %-12s %.3f %% of real time\n", kModeNames[mode], secs / 10.0 * 100.0);
    }
}

void writeListeningFiles(const std::string& dir)
{
    std::printf("\n== Listening files ==\n");
    // 16 s of the 124 BPM loop, the knob from 0 to -100 %, back, to +100 % and back.
    const std::vector<float> in = beat(16.0);
    writeWav(dir + "/00_dry.wav", Stereo{in, in});
    for (int mode = 0; mode < kNumModes; ++mode)
    {
        Rig rig(mode, 0.0f, 30.0f);
        const Stereo out = rig.run(in, [&](int b) {
            rig.fx.set(kMacro, (float)(-100.0 * std::sin(2.0 * M_PI * blockTime(b) / 16.0)));
        });
        std::string name = kModeNames[mode];
        for (char& c : name) c = c == ' ' ? '_' : (char)std::tolower((unsigned char)c);
        char path[512];
        std::snprintf(path, sizeof(path), "%s/%02d_%s.wav", dir.c_str(), mode + 1, name.c_str());
        writeWav(path, out);
    }
    std::printf("INFO  wrote 12 WAV files to %s\n", dir.c_str());
}

} // namespace

int main(int argc, char** argv)
{
    const std::string outDir = argc > 1 ? argv[1] : ".";
    testDjFilter();
    for (int mode = 0; mode < kNumModes; ++mode) testCommon(mode);
    testSpecific();
    testCpu();
    writeListeningFiles(outDir);
    std::printf("\nResult: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
