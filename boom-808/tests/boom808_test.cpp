// Measurements for Boom 808, run on the desktop.
//
//   tests/run.sh        (builds and runs this file; writes WAVs to build/tests/)
//
// The SDK's host_sim plays notes with default parameters only, so this drives the plugin
// class directly: it sends MIDI with sample offsets, changes parameters between blocks, runs a
// transport, and checks the numbers. Every Type also renders a short 808 line with slides.

#include "../src/Boom808.cpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr double kSr = 44100.0;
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

struct Ev { long frame; mpc::MidiEvent e; };

struct Rig
{
    Boom808 synth;
    double ppq = 0.0, bpm = 140.0;
    bool playing = false;
    Rig() { synth.prepare(kSr, 512); }

    // Renders `frames` samples (left channel) with the given MIDI, in blocks of `block`.
    // `perBlock(startFrame)` may change parameters before each block.
    template <typename F>
    std::vector<float> run(long frames, std::vector<Ev> evs, F perBlock, int block = 128)
    {
        std::vector<float> outL((size_t)frames), outR((size_t)frames);
        mpc::ScopedDenormalsOff ftz;
        size_t next = 0;
        for (long start = 0; start < frames; start += block)
        {
            perBlock(start);
            const int n = (int)std::min<long>(block, frames - start);
            std::vector<mpc::MidiEvent> midi;
            while (next < evs.size() && evs[next].frame < start + n)
            {
                mpc::MidiEvent e = evs[next].e;
                e.sampleOffset = (int)std::max<long>(0, evs[next].frame - start);
                midi.push_back(e); ++next;
            }
            float* bufs[2] = {outL.data() + start, outR.data() + start};
            mpc::ProcessContext ctx;
            ctx.inputs = nullptr; ctx.outputs = bufs;
            ctx.numInputs = 0; ctx.numOutputs = 2; ctx.numFrames = n; ctx.sampleRate = kSr;
            ctx.midi = midi.data(); ctx.numMidiEvents = (int)midi.size();
            ctx.transport.valid = true; ctx.transport.tempoValid = true; ctx.transport.ppqValid = true;
            ctx.transport.playing = playing; ctx.transport.bpm = bpm; ctx.transport.ppqPos = ppq;
            for (int i = 0; i < n; ++i) bufs[0][i] = bufs[1][i] = 0.0f;
            synth.process(ctx);
            if (playing) ppq += (double)n * bpm / 60.0 / kSr;
        }
        return outL;
    }
    std::vector<float> run(long frames, std::vector<Ev> evs = {}) { return run(frames, std::move(evs), [](long) {}); }
};

long sec(double s) { return (long)(s * kSr); }
Ev on(double s, int note, int vel = 110) { return {sec(s), mpc::MidiEvent::noteOn(0, note, vel)}; }
Ev off(double s, int note) { return {sec(s), mpc::MidiEvent::noteOff(0, note)}; }

double rms(const std::vector<float>& x, double t0, double t1)
{
    long a = std::max(0L, sec(t0)), b = std::min((long)x.size(), sec(t1));
    double s = 0; for (long i = a; i < b; ++i) s += (double)x[(size_t)i] * x[(size_t)i];
    return b > a ? std::sqrt(s / (double)(b - a)) : 0.0;
}
double peak(const std::vector<float>& x) { double p = 0; for (float v : x) p = std::max(p, (double)std::fabs(v)); return p; }
bool finite(const std::vector<float>& x) { for (float v : x) if (!std::isfinite(v)) return false; return true; }
double db(double r) { return 20.0 * std::log10(std::max(r, 1e-12)); }

// Frequency from rising zero crossings (linear interpolation), between t0 and t1.
double pitchHz(const std::vector<float>& x, double t0, double t1)
{
    long a = sec(t0), b = std::min((long)x.size() - 1, sec(t1));
    double first = -1, last = -1; int count = 0;
    for (long i = a; i < b; ++i)
        if (x[(size_t)i] <= 0.0f && x[(size_t)i + 1] > 0.0f)
        {
            const double t = (double)i + x[(size_t)i] / (double)(x[(size_t)i] - x[(size_t)i + 1]);
            if (first < 0) first = t; else ++count;
            last = t;
        }
    return count > 0 ? kSr * count / (last - first) : 0.0;
}
double midiHz(double n) { return 440.0 * std::pow(2.0, (n - 69.0) / 12.0); }

void writeWav(const std::string& path, const std::vector<float>& x)
{
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
    auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = (uint32_t)x.size() * 4;
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32((uint32_t)kSr); u32((uint32_t)kSr * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (float v : x) { int16_t s = (int16_t)std::lround(mpc::clamp(v, -1.0f, 1.0f) * 32767.0f); std::fwrite(&s, 2, 1, f); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}

// Two bars at 140 BPM in F minor with slides (overlapping notes) and octave jumps.
std::vector<Ev> demoLine(int bars = 2)
{
    const double st = 60.0 / 140.0 / 4.0;
    const int pat[][3] = {{0, 41, 7}, {6, 48, 2}, {10, 41, 2}, {12, 44, 3}, {16, 41, 4}, {19, 53, 2},
                          {22, 41, 2}, {24, 46, 4}, {27, 44, 2}, {28, 43, 4}};
    std::vector<Ev> ev;
    for (int b = 0; b < bars; ++b)
        for (auto& p : pat) { ev.push_back(on((b * 32 + p[0]) * st, p[1])); ev.push_back(off((b * 32 + p[0] + p[2]) * st, p[1])); }
    std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) {
        if (a.frame != b.frame) return a.frame < b.frame;
        return a.e.isNoteOff() && !b.e.isNoteOff();    // note off before note on at the same time
    });
    return ev;
}

void loadType(Rig& r, int t) { r.synth.set(kType, (float)t); r.run(64); }   // one block applies the preset

} // namespace

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : ".";

    // ---- silence ---------------------------------------------------------------------------
    {
        Rig r; auto y = r.run(sec(1.0));
        check(peak(y) == 0.0, "no notes: output is exactly silent");
    }

    // ---- every Type: level, finite, fundamental, a WAV to listen to -----------------------------
    for (int t = 0; t < kNumTypes; ++t)
    {
        Rig r; loadType(r, t);
        auto y = r.run(sec(1.2), {on(0.0, 41), off(1.0, 41)});
        const double p = peak(y), body = rms(y, 0.1, 0.2);
        check(finite(y) && p <= 1.0 && p > 0.2 && body > 0.05,
              std::string(kTypes[t].name) + fmt(": peak %.2f, body %.1f dBFS, finite", p, db(body)));
        Rig d; loadType(d, t);
        char file[48]; std::snprintf(file, sizeof(file), "/type_%02d_%s.wav", t + 1, kTypes[t].name);
        writeWav(out + file,d.run(sec(60.0 / 140.0 * 8.0 + 0.5), demoLine()));
    }

    // ---- pitch -------------------------------------------------------------------------------
    {
        Rig r; loadType(r, 0); r.synth.set(kPunch, 0.0f); r.synth.set(kClick, 0.0f);
        auto y = r.run(sec(1.0), {on(0.0, 45)});
        const double hz = pitchHz(y, 0.3, 0.9), want = midiHz(45);
        check(std::fabs(hz / want - 1.0) < 0.003, fmt("Clean A1: %.2f Hz (want %.2f)", hz, want));
        Rig q; loadType(q, 0); q.synth.set(kPunch, 0.0f); q.synth.set(kTune, 7.0f); q.synth.set(kOctave, -1.0f);
        auto z = q.run(sec(1.0), {on(0.0, 45)});
        const double hz2 = pitchHz(z, 0.3, 0.9), want2 = midiHz(45 + 7 - 12);
        check(std::fabs(hz2 / want2 - 1.0) < 0.003, fmt("Tune +7, Octave -1: %.2f Hz (want %.2f)", hz2, want2));
    }

    // ---- punch: the note starts high and falls ----------------------------------------------------
    {
        Rig r; loadType(r, 3);   // Punch
        r.synth.set(kClick, 0.0f);
        auto y = r.run(sec(0.6), {on(0.0, 41)});
        const double early = pitchHz(y, 0.0, 0.03), late = pitchHz(y, 0.3, 0.55);
        check(early > late * 1.5, fmt("Punch sweep: %.0f Hz in the first 30 ms, %.1f Hz later", early, late));
    }

    // ---- slide: overlapping notes glide, no new attack -------------------------------------------
    {
        Rig r; loadType(r, 0); r.synth.set(kPunch, 0.0f); r.synth.set(kClick, 0.0f); r.synth.set(kGlide, 100.0f);
        auto y = r.run(sec(1.4), {on(0.0, 41), on(0.6, 48), off(1.0, 48), off(1.3, 41)});
        const double a = pitchHz(y, 0.3, 0.58), b = pitchHz(y, 0.75, 0.98), c = pitchHz(y, 1.15, 1.29);
        check(std::fabs(a / midiHz(41) - 1) < 0.005 && std::fabs(b / midiHz(48) - 1) < 0.005,
              fmt("Slide F1 -> C2: %.1f Hz -> %.1f Hz", a, b));
        check(std::fabs(c / midiHz(41) - 1) < 0.005, fmt("Releasing C2 while F1 is held slides back: %.1f Hz", c));
        double minEnv = 1e9;
        for (double t = 0.55; t < 0.75; t += 0.005) minEnv = std::min(minEnv, rms(y, t, t + 0.03));
        const double before = rms(y, 0.4, 0.55);
        check(minEnv > 0.7 * before, fmt("No new attack during the slide (level stays at %.0f %% or more)", 100 * minEnv / before));
        const double mid = pitchHz(y, 0.62, 0.66);
        check(mid > midiHz(41) * 1.02 && mid < midiHz(48) * 0.98, fmt("Halfway through the 100 ms slide: %.1f Hz", mid));
    }

    // ---- glide mode Off: overlap retriggers, no slide ----------------------------------------------
    {
        Rig r; loadType(r, 0); r.synth.set(kPunch, 0.0f); r.synth.set(kClick, 0.0f); r.synth.set(kGlideMode, (float)kGlideOff);
        auto y = r.run(sec(1.0), {on(0.0, 41), on(0.5, 48)});
        const double just = pitchHz(y, 0.51, 0.56);
        check(std::fabs(just / midiHz(48) - 1) < 0.01, fmt("Glide Mode Off: the new note is there at once (%.1f Hz)", just));
    }

    // ---- glide mode Always: separate notes glide too ---------------------------------------------
    {
        Rig r; loadType(r, 0); r.synth.set(kPunch, 0.0f); r.synth.set(kClick, 0.0f);
        r.synth.set(kGlideMode, (float)kGlideAlways); r.synth.set(kGlide, 200.0f);
        auto y = r.run(sec(1.2), {on(0.0, 41), off(0.4, 41), on(0.5, 53)});
        const double early = pitchHz(y, 0.51, 0.58), late = pitchHz(y, 0.9, 1.15);
        check(early < midiHz(53) * 0.9 && std::fabs(late / midiHz(53) - 1) < 0.005,
              fmt("Glide Mode Always: starts low (%.1f Hz), arrives at F2 (%.1f Hz)", early, late));
    }

    // ---- glide sync follows the tempo -------------------------------------------------------
    {
        Rig r; loadType(r, 0); r.synth.set(kPunch, 0.0f); r.synth.set(kClick, 0.0f);
        r.synth.set(kGlideSync, 9.0f);   // 1/4 at 140 BPM = 429 ms
        auto y = r.run(sec(1.6), {on(0.0, 41), on(0.5, 53)});
        const double mid = pitchHz(y, 0.68, 0.74), end = pitchHz(y, 1.1, 1.5);
        check(mid < midiHz(53) * 0.93 && std::fabs(end / midiHz(53) - 1) < 0.005,
              fmt("Glide Sync 1/4: still sliding after 200 ms (%.1f Hz), there after 600 ms (%.1f Hz)", mid, end));
    }

    // ---- pitch bend ------------------------------------------------------------------------------
    {
        Rig r; loadType(r, 0); r.synth.set(kPunch, 0.0f); r.synth.set(kClick, 0.0f);
        mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 0x7F; pb.data[2] = 0x7F;   // full up
        auto y = r.run(sec(1.0), {on(0.0, 41), {sec(0.3), pb}});
        const double hz = pitchHz(y, 0.6, 0.95);
        check(std::fabs(hz / midiHz(53) - 1) < 0.01, fmt("Pitch bend full up, range 12: %.1f Hz (want %.1f)", hz, midiHz(53)));
    }

    // ---- Type change loads the knobs; a loaded project keeps its own ----------------------------
    {
        Rig r; loadType(r, 2);   // Reese
        const boom::Preset& p = kTypes[2].preset;
        const bool ok = std::fabs(r.synth.get(kDrive) - p.drive) < 0.01f && std::fabs(r.synth.get(kTone) - p.toneHz) < 1.0f &&
                        std::fabs(r.synth.get(kGlide) - p.glideMs) < 0.1f && std::fabs(r.synth.get(kSub) - p.sub) < 0.01f &&
                        r.synth.get(kDecay) >= boom::kDecayHoldFrom;
        check(ok, fmt("Choosing Reese loads its knobs (Drive %.0f %%, Tone %.0f Hz, Glide %.0f ms)", r.synth.get(kDrive), r.synth.get(kTone), r.synth.get(kGlide)));
        r.synth.set(kDrive, 77.0f); r.run(64);
        check(std::fabs(r.synth.get(kDrive) - 77.0f) < 0.01f, "Turning Drive after the Type change sticks (77 %)");

        std::vector<uint8_t> state = r.synth.internalSaveState();
        Rig s; s.synth.internalLoadState(state.data(), state.size()); s.synth.internalResume(); s.run(256);
        check(s.synth.getInt(kType) == 2 && std::fabs(s.synth.get(kDrive) - 77.0f) < 0.01f,
              fmt("Loading a project keeps Type Reese and Drive %.0f %%", s.synth.get(kDrive)));

        Rig pr; pr.synth.setProgram(4); pr.synth.internalResume(); pr.run(64);
        check(pr.synth.getInt(kType) == 4 && std::fabs(pr.synth.get(kDecay) - 0.5f) < 0.001f, "Program Knock sets Type and Decay 0.5 s");
    }

    // ---- decay: Hold sustains, Pluck dies while held; release ends the note --------------------------
    {
        Rig r; loadType(r, 6);   // Dirty, Hold
        auto y = r.run(sec(3.5), {on(0.0, 41), off(3.0, 41)});
        const double drop = db(rms(y, 2.5, 2.9)) - db(rms(y, 0.2, 0.6));
        check(drop > -3.0, fmt("Decay Hold: %.1f dB after 2.5 s while held", drop));
        check(rms(y, 3.3, 3.5) < 1e-4, fmt("Release 60 ms: silent 300 ms after note off (%.0f dBFS)", db(rms(y, 3.3, 3.5))));
        Rig q; loadType(q, 5);   // Pluck, 0.25 s
        auto z = q.run(sec(1.0), {on(0.0, 41)});
        const double dz = db(rms(z, 0.3, 0.4)) - db(rms(z, 0.01, 0.05));
        check(dz < -30.0, fmt("Pluck decays while held: %.0f dB at 0.3 s", dz));
    }

    // ---- duck --------------------------------------------------------------------------------------
    {
        Rig r; loadType(r, 0); r.synth.set(kPunch, 0.0f); r.synth.set(kClick, 0.0f);
        r.synth.set(kDuckSource, (float)kDuckNoteSrc);
        auto y = r.run(sec(1.5), {on(0.0, 41), on(1.0, 24), off(1.05, 24)});
        const double before = rms(y, 0.8, 0.98), dip = rms(y, 1.004, 1.012), after = rms(y, 1.4, 1.5);
        check(dip / before < 0.5 && dip / before > 0.3, fmt("Duck Note C0, depth 60 %%: level falls to %.0f %%", 100 * dip / before));
        check(after / before > 0.95, fmt("... and recovers within 400 ms (%.0f %%)", 100 * after / before));
        check(std::fabs(pitchHz(y, 1.1, 1.45) / midiHz(41) - 1) < 0.005, "The duck note makes no sound and does not change the pitch");

        Rig b; loadType(b, 0); b.synth.set(kPunch, 0.0f); b.synth.set(kClick, 0.0f);
        b.synth.set(kDuckSource, (float)kDuckBeat); b.playing = true; b.bpm = 120.0;
        auto z = b.run(sec(2.2), {on(0.0, 41)});
        double low = 1e9, high = 0;
        for (double t = 0.5; t < 2.0; t += 0.002) { const double e = rms(z, t, t + 0.004); low = std::min(low, e); high = std::max(high, e); }
        const double atBeat = rms(z, 1.002, 1.010), offBeat = rms(z, 1.35, 1.45);
        check(atBeat / offBeat < 0.5 && low / high < 0.5, fmt("Duck Beat at 120 BPM: %.0f %% on the beat, %.0f %% between", 100 * atBeat / offBeat, 100.0));
        Rig s; loadType(s, 0); s.synth.set(kDuckSource, (float)kDuckBeat);   // MPC stopped
        auto w = s.run(sec(1.2), {on(0.0, 41)});
        double lo = 1e9; for (double t = 0.3; t < 1.1; t += 0.002) lo = std::min(lo, rms(w, t, t + 0.004));
        check(lo / rms(w, 0.3, 1.1) > 0.6, "Duck Beat does nothing while the MPC is stopped");
    }

    // ---- limiter: worst case stays below full scale -------------------------------------------------
    {
        Rig r; loadType(r, 9);   // Fuzz
        r.synth.set(kDrive, 100.0f); r.synth.set(kVolume, 6.0f); r.synth.set(kClick, 100.0f); r.synth.set(kSub, 100.0f);
        r.synth.set(kPunch, 100.0f);
        auto y = r.run(sec(2.0), demoLine(1));
        check(peak(y) <= 0.95 && finite(y), fmt("Fuzz, everything at maximum, Volume +6 dB: peak %.2f", peak(y)));
    }

    // ---- block size does not change the sound -------------------------------------------------------
    {
        Rig a; loadType(a, 8); Rig b; loadType(b, 8);
        auto ya = a.run(sec(2.0), demoLine(1), [](long) {}, 32);
        auto yb = b.run(sec(2.0), demoLine(1), [](long) {}, 512);
        double diff = 0; for (size_t i = 0; i < ya.size(); ++i) diff = std::max(diff, (double)std::fabs(ya[i] - yb[i]));
        check(diff < 1e-5, fmt("Blocks of 32 and 512 frames give the same output (max difference %.1e)", diff));
    }

    // ---- knob and Type changes while playing: no NaN, no jumps over full scale ----------------------
    {
        Rig r;
        auto y = r.run(sec(4.0), demoLine(2), [&r](long start) {
            const int blk = (int)(start / 128);
            r.synth.set(kDrive, (float)((blk * 7) % 101));
            r.synth.set(kTone, 200.0f + (float)((blk * 131) % 11800));
            if (blk % 40 == 0) r.synth.set(kType, (float)((blk / 40) % kNumTypes));
        });
        check(finite(y) && peak(y) <= 1.0, fmt("Fast knob moves and Type changes while playing: peak %.2f, finite", peak(y)));
        writeWav(out + "/knob_moves.wav", y);
    }

    // ---- CPU on this computer ---------------------------------------------------------------------
    {
        Rig r; loadType(r, 10);   // Growl: the most expensive curve
        const double seconds = 20.0;
        std::vector<Ev> ev; for (int k = 0; k < 9; ++k) { auto d = demoLine(); for (auto e : d) { e.frame += sec(k * 60.0 / 140.0 * 8.0); ev.push_back(e); } }
        const auto t0 = std::chrono::steady_clock::now();
        r.run(sec(seconds), ev);
        const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("INFO  CPU on this computer: %.2f %% of one core (Growl, notes playing)\n", 100.0 * used / seconds);
    }

    std::printf("\n%s: %d failure(s). WAVs in %s\n", failures ? "FAILED" : "OK", failures, out.c_str());
    return failures ? 1 : 0;
}
