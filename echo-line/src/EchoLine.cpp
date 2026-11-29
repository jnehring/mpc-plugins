// Echo Line - an MPC delay plugin by Jan Nehring
//
// A delay whose time is one continuous line from 1 ms to 10 s, with the note values marked
// on it (spec/concept-note.md). Six machines (Digital, Tape, BBD, Lo-Fi, Reverse, Shimmer),
// Insert or Send routing on a single track, and a LOOP page that captures a short piece,
// freezes it and reshapes it (Length, Position, Pitch, Speed, Voices).
//
// Files
//   engine/time_scale.h    the Time line and its note marks
//   engine/ring.h          delay memory (Hermite reads) and the pitch shifter
//   engine/machines.h      the six machines: reading, modulation, colour
//   engine/echo_engine.h   feedback, routing, freeze, capture, loop player, LOOP effects
//
// This file owns the parameters. Once per chunk of 64 frames it turns them into
// echoline::Controls. A few parameters are written back by the plugin itself (and the MPC
// is told): Feedback when Freeze switches, Color 1..4 when Machine changes (each machine
// keeps its own four values), Time and Grid after Tap, Freeze after a capture, and the two
// display-only parameters Tempo and Loop State.
//
// Memory: about 4 MB of delay memory (2 x 11 s, rounded up to 2 x 2^19 floats) plus about
// 1 MB for pitch shifters and diffusers, all allocated in prepare().

#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/smoother.h"
#include "dsp/tempo.h"

#include "engine/echo_engine.h"
#include "engine/time_scale.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

using namespace mpc::dsp;
using namespace echoline;

// Parameter order is permanent once projects use the plugin: append only.
// plugin.json (MPC Sample knobs) and skins/Q-Links.json refer to these indices.
enum ParamIndex
{
    kTime = 0,     // position 0..1 on the Time line
    kFeedback,     // %, 0..150
    kMix,          // %, 0..100: Insert = wet amount, Send = send level (50 % = 0 dB)
    kMachine,      // choice
    kColor1, kColor2, kColor3, kColor4,   // %, meaning per machine
    kGrid,         // Free, Sync
    kLowCut,       // Hz
    kDamping,      // Hz (high cut in the feedback)
    kReturn,       // %, 0..100 (50 % = 0 dB)
    kRouting,      // Insert, Send
    kStereoMode,   // Mono, Stereo, Ping-Pong
    kSpread,       // %, 0..100
    kDuck,         // %, 0..100
    kFreeze,       // switch
    kThrow,        // momentary: on while the key is held (the skin resets it when the finger lifts)
    kTap,          // key: the plugin switches it off again after 0.15 s
    kTempo,        // display only: the MPC tempo, picks the frame of the Time scale
    kCapture,      // key: the plugin switches it off again after 0.15 s
    kLength,       // choice: the loop window
    kPosition,     // %, 0..100
    kPitch,        // semitones -24..24
    kSpeed,        // -2..2
    kVoices,       // choice
    kVoiceMix,     // %, 0..100
    kFxPos,        // Out, Loop
    kLoopState,    // display only: Empty, Armed, Rec, Loop, Overdub
    kTimeLine,     // display only: where the red line sits (the snapped time with Grid = Sync)
    kNumParams
};

constexpr int kChunk = 64;

const char* const kMachineNames[kNumMachines] = {"Digital", "Tape", "BBD", "Lo-Fi", "Reverse", "Shimmer"};
const char* const kColorNames[kNumMachines][4] = {
    {"Mod", "Diffuse", "Drive", "Fade"},
    {"Wobble", "Saturation", "Age", "Motor"},
    {"Chorus", "Drive", "Age", "Glide"},
    {"Bits", "Rate", "Warble", "Glide"},
    {"Mod", "Swell", "Forward", "Fade"},
    {"Interval", "Amount", "Diffuse", "Fade"},
};
// Each machine's own starting colours (percent).
const float kColorDefaults[kNumMachines][4] = {
    {10, 20, 10, 30}, {25, 30, 20, 40}, {30, 25, 20, 40}, {40, 40, 20, 40}, {10, 50, 0, 30}, {60, 50, 60, 30},
};

// 0..100 % -> linear gain, 50 % = 0 dB, 100 % = +6 dB, 0 = silence.
inline float levelGain(float percent) { return clamp(percent, 0.0f, 100.0f) * 0.02f; }

} // namespace

class EchoLine : public mpc::Plugin
{
public:
    EchoLine() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam("time", "Time", 0.0f, 1.0f, positionOfMs(375.0f), "", 4));
        addParam(mpc::floatParam("feedback", "Feedback", 0.0f, 150.0f, 40.0f, "", 0));
        addParam(mpc::floatParam("mix", "Mix", 0.0f, 100.0f, 30.0f, "", 0));
        addParam(mpc::choiceParam("machine", "Machine", {"Digital", "Tape", "BBD", "Lo-Fi", "Reverse", "Shimmer"}, kTape));
        for (int i = 0; i < 4; ++i)
        {
            static const char* ids[4] = {"color1", "color2", "color3", "color4"};
            static const char* names[4] = {"Color 1", "Color 2", "Color 3", "Color 4"};
            addParam(mpc::floatParam(ids[i], names[i], 0.0f, 100.0f, kColorDefaults[kTape][i], "", 0));
        }
        addParam(mpc::choiceParam("grid", "Grid", {"Free", "Sync"}, 1));
        addParam(mpc::logParam("lowcut", "Low Cut", 20.0f, 1000.0f, 80.0f, "", 0));
        addParam(mpc::logParam("damping", "Damping", 20000.0f, 500.0f, 6000.0f, "", 0));
        addParam(mpc::floatParam("return", "Return", 0.0f, 100.0f, 50.0f, "", 0));
        addParam(mpc::choiceParam("routing", "Routing", {"Insert", "Send"}, kInsert));
        addParam(mpc::choiceParam("stereo", "Stereo", {"Mono", "Stereo", "Ping-Pong"}, kStereo));
        addParam(mpc::floatParam("spread", "Spread", 0.0f, 100.0f, 50.0f, "", 0));
        addParam(mpc::floatParam("duck", "Duck", 0.0f, 100.0f, 0.0f, "", 0));
        addParam(mpc::boolParam("freeze", "Freeze", false));
        addParam(mpc::boolParam("throw", "Throw", false));
        addParam(mpc::boolParam("tap", "Tap", false));
        mpc::Param tempo = mpc::intParam("tempo", "Tempo", 60, 200, 120, "BPM");
        tempo.automatable = false;
        addParam(tempo);
        addParam(mpc::boolParam("capture", "Capture", false));
        addParam(mpc::choiceParam("length", "Length", {"Full", "1/2", "1/4", "1/8", "1/16", "1/32"}, 0));
        addParam(mpc::floatParam("position", "Position", 0.0f, 100.0f, 0.0f, "", 0));
        addParam(mpc::intParam("pitch", "Pitch", -24, 24, 0, "st"));
        addParam(mpc::floatParam("speed", "Speed", -2.0f, 2.0f, 1.0f, "", 2));
        addParam(mpc::choiceParam("voices", "Voices", {"Off", "Oct", "5th", "Major", "Minor", "Sus", "Oct+5"}, 0));
        addParam(mpc::floatParam("voicemix", "Voice Mix", 0.0f, 100.0f, 50.0f, "", 0));
        addParam(mpc::choiceParam("fxpos", "FX Pos", {"Out", "Loop"}, kFxOut));
        mpc::Param state = mpc::choiceParam("loopstate", "Loop State", {"Empty", "Armed", "Rec", "Loop", "Overdub"}, 0);
        state.automatable = false;
        addParam(state);
        mpc::Param line = mpc::floatParam("timeline", "Time Line", 0.0f, 1.0f, positionOfMs(375.0f), "", 4);
        line.automatable = false;
        addParam(line);

        for (int m = 0; m < kNumMachines; ++m)
            for (int i = 0; i < 4; ++i) colorMemory_[m][i] = kColorDefaults[m][i];

        // Built-in programs (plain values in parameter order). Times are positions on the line.
        const float p375 = positionOfMs(375.0f), p110 = positionOfMs(110.0f), p500 = positionOfMs(500.0f);
        const float p4ms = positionOfMs(4.0f), p4s = positionOfMs(4000.0f), p250 = positionOfMs(250.0f);
        program("Tape Echo 1/8D",     p375, 40, 30, kTape,    nullptr, 1, kInsert, kStereo, 50);
        program("Dub Throw",          p375, 70, 0,  kTape,    nullptr, 1, kSend,   kPingPong, 80);
        program("Slapback",           p110, 10, 35, kTape,    nullptr, 0, kInsert, kMono, 50);
        program("BBD Chorus Echo",    p375, 45, 30, kBBD,     nullptr, 1, kInsert, kStereo, 55);
        program("Digital Ping-Pong",  p500, 50, 30, kDigital, nullptr, 1, kInsert, kPingPong, 100);
        program("Lo-Fi Crunch",       p250, 50, 35, kLoFi,    nullptr, 1, kInsert, kStereo, 50);
        const float flanger[4] = {30, 25, 20, 10};
        program("Flanger Line",       p4ms, 80, 50, kBBD,     flanger, 0, kInsert, kMono, 50);
        const float ambient[4] = {20, 70, 0, 40};
        program("Ambient 4 s",        p4s, 60, 40, kDigital,  ambient, 0, kInsert, kStereo, 60);
        program("Reverse Swell",      p500, 35, 40, kReverse, nullptr, 1, kInsert, kStereo, 50);
        program("Shimmer Octave",     p500, 60, 35, kShimmer, nullptr, 1, kInsert, kStereo, 55);
        program("Runaway",            p375, 105, 30, kTape,   nullptr, 1, kInsert, kStereo, 50);
        program("Scream Catcher",     positionOfMs(125.0f), 40, 0, kTape, nullptr, 1, kSend, kStereo, 50);
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sampleRate_ = (float)sampleRate;
        engine_.prepare(sampleRate);
        reset();
    }

    void reset() override
    {
        lastMachine_ = clampMachine(getInt(kMachine));
        for (int i = 0; i < 4; ++i) colorMemory_[lastMachine_][i] = get(kColor1 + i);
        lastFreeze_ = getBool(kFreeze);
        lastThrow_ = throwOn(); throwMovedSend_ = false;
        lastTap_ = getBool(kTap);
        lastCapture_ = getBool(kCapture);
        tapCount_ = 0; sinceTap_ = 1e9;
        snappedValid_ = false;
        Controls c = makeControls(120.0, false, false, 0.0);
        c.capture = false;
        engine_.setControls(c);
        engine_.reset();
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int numFrames = ctx.numFrames;
        const int numOut = mpc::clamp(ctx.numOutputs, 0, 2);
        const double bpm = ctx.transport.tempoValid ? (double)safeBpm(ctx.transport.bpm) : 120.0;
        const double framesToPpq = bpm / 60.0 / (double)sampleRate_;

        housekeeping(bpm, numFrames);

        for (int start = 0; start < numFrames; start += kChunk)
        {
            const int n = numFrames - start < kChunk ? numFrames - start : kChunk;
            const bool captureEdge = risingEdge(kCapture, lastCapture_);
            Controls c = makeControls(bpm, ctx.transport.playing, ctx.transport.ppqValid,
                                      ctx.transport.ppqPos + framesToPpq * (double)start);
            c.capture = captureEdge;
            engine_.setControls(c);

            for (int i = 0; i < n; ++i)
            {
                inL_[i] = input(ctx, 0, start + i);
                inR_[i] = ctx.numInputs > 1 ? input(ctx, 1, start + i) : inL_[i];
            }
            engine_.process(inL_, inR_, outL_, outR_, n);
            for (int i = 0; i < n; ++i)
            {
                if (numOut > 0) ctx.outputs[0][start + i] = outL_[i];
                if (numOut > 1) ctx.outputs[1][start + i] = outR_[i];
            }
            if (engine_.takeFreezeRequest()) writeParam(kFreeze, 1.0f);
        }

        const int state = engine_.loopState();
        if (state != getInt(kLoopState)) writeParam(kLoopState, (float)state);

        // The red line on the screen: the time you hear, so with Sync it sits on the mark.
        const float line = getInt(kGrid) == 1 ? positionOfMs(lastDelayMs_) : get(kTime);
        if (std::fabs(line - get(kTimeLine)) > 1.0e-4f) writeParam(kTimeLine, line);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[48];
        const int machine = clampMachine(getInt(kMachine));
        switch (index)
        {
            case kTime: case kTimeLine:
            {
                const float ms = index == kTime ? timeMs(v, displayBpm_, getInt(kGrid) == 1) : msOfPosition(v);
                char t[24]; formatMs(ms, t, sizeof(t));
                Mark m;
                if (nearestMark(ms, displayBpm_, m) && std::fabs(std::log2(ms / m.ms)) < 0.01f)
                {
                    char name[16]; markName(m, name, sizeof(name));
                    std::snprintf(buf, sizeof(buf), "%s %s", name, t);
                }
                else std::snprintf(buf, sizeof(buf), "%s", t);
                out = buf; return true;
            }
            case kFeedback:
                std::snprintf(buf, sizeof(buf), "%d%%%s", (int)std::lround(v), v > 100.5f ? " RUN" : ""); out = buf; return true;
            case kMix:
                if (getInt(kRouting) == kSend) { out = dbText(levelGain(v)); return true; }
                std::snprintf(buf, sizeof(buf), "%d%%", (int)std::lround(v)); out = buf; return true;
            case kReturn:
                out = dbText(levelGain(v)); return true;
            case kColor1: case kColor2: case kColor3: case kColor4:
                out = colorText(machine, index - kColor1, v * 0.01f); return true;
            case kLowCut: case kDamping:
                if (v >= 1000.0f) std::snprintf(buf, sizeof(buf), "%.1f kHz", (double)(v * 0.001f));
                else std::snprintf(buf, sizeof(buf), "%d Hz", (int)std::lround(v));
                out = buf; return true;
            case kSpread:
            {
                const int st = getInt(kStereoMode);
                if (st == kMono) out = "Off";
                else if (st == kStereo) { std::snprintf(buf, sizeof(buf), "R %+d%%", (int)std::lround(v - 50.0f)); out = buf; }
                else { std::snprintf(buf, sizeof(buf), "%d%% wide", (int)std::lround(v)); out = buf; }
                return true;
            }
            case kPitch:
                std::snprintf(buf, sizeof(buf), "%+d st", (int)std::lround(v)); out = buf; return true;
            case kSpeed:
            {
                const float s = speedDetent(v);
                if (std::fabs(s) < 0.005f) out = "Stop";
                else { std::snprintf(buf, sizeof(buf), "x%.2f%s", (double)std::fabs(s), s < 0.0f ? " Rev" : ""); out = buf; }
                return true;
            }
            case kThrow:
                out = throwOn() ? "On" : "Off"; return true;
            case kPosition: case kDuck: case kVoiceMix:
                std::snprintf(buf, sizeof(buf), "%d%%", (int)std::lround(v)); out = buf; return true;
            default: return false;
        }
    }

    // Each machine's colour memory travels with the project.
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.push_back('E'); out.push_back('L'); out.push_back(1);
        for (int m = 0; m < kNumMachines; ++m)
            for (int i = 0; i < 4; ++i)
            {
                const uint8_t q = (uint8_t)std::lround(clamp(colorMemory_[m][i], 0.0f, 100.0f) * 2.0f);
                out.push_back(q);
            }
    }
    void loadExtraState(const uint8_t* data, size_t size) override
    {
        if (size < 3 + 4 * kNumMachines || data[0] != 'E' || data[1] != 'L' || data[2] != 1) return;
        for (int m = 0; m < kNumMachines; ++m)
            for (int i = 0; i < 4; ++i) colorMemory_[m][i] = (float)data[3 + m * 4 + i] * 0.5f;
    }

    // Used by the tests.
    const EchoEngine& engine() const { return engine_; }
    float colorMemory(int m, int i) const { return colorMemory_[m][i]; }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Echo Line";
        info.vendor       = "Jan Nehring";   // must match plugin.json "manufacturer"
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);   // must match plugin.json "uid"
        info.version      = 1000;            // 1.0.0.0
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.tailSamples  = 30 * 44100;      // long echoes at high feedback
        return info;
    }

    static constexpr char kUid[5] = "JnEl";

    static int clampMachine(int m) { return mpc::clamp(m, 0, (int)kNumMachines - 1); }

    static float input(const mpc::ProcessContext& ctx, int ch, int i)
    {
        return (ctx.inputs != nullptr && ch < ctx.numInputs && ctx.inputs[ch] != nullptr) ? ctx.inputs[ch][i] : 0.0f;
    }

    void program(const char* name, float timePos, float fb, float mix, int machine, const float* colors,
                 int grid, int routing, int stereo, float spread)
    {
        std::vector<float> v((size_t)kNumParams, 0.0f);
        for (int i = 0; i < kNumParams; ++i) v[(size_t)i] = param(i).def;
        v[kTime] = timePos; v[kFeedback] = fb; v[kMix] = mix; v[kMachine] = (float)machine;
        for (int i = 0; i < 4; ++i) v[(size_t)(kColor1 + i)] = colors ? colors[i] : kColorDefaults[machine][i];
        v[kGrid] = (float)grid; v[kRouting] = (float)routing; v[kStereoMode] = (float)stereo; v[kSpread] = spread;
        addProgram(name, v);
    }

    // Writes a parameter from inside the plugin and tells the MPC.
    void writeParam(int index, float plain)
    {
        set(index, plain);
        notifyHostParameterChanged(index);
    }

    bool risingEdge(int index, bool& last)
    {
        const bool now = getBool(index);
        const bool edge = now && !last;
        last = now;
        return edge;
    }

    // Once per host block: tempo display, colour memory, freeze feedback, tap.
    void housekeeping(double bpm, int numFrames)
    {
        displayBpm_ = (float)bpm;
        const int t = mpc::clamp((int)std::lround(bpm), 60, 200);
        if (t != getInt(kTempo)) writeParam(kTempo, (float)t);

        // Machine change: remember the old machine's colours, bring back the new one's.
        const int machine = clampMachine(getInt(kMachine));
        if (machine != lastMachine_)
        {
            for (int i = 0; i < 4; ++i) colorMemory_[lastMachine_][i] = get(kColor1 + i);
            for (int i = 0; i < 4; ++i) writeParam(kColor1 + i, colorMemory_[machine][i]);
            lastMachine_ = machine;
        }
        else
            for (int i = 0; i < 4; ++i) colorMemory_[machine][i] = get(kColor1 + i);

        // Freeze switches Feedback to 100 % and gives the old value back afterwards.
        const bool freeze = getBool(kFreeze);
        if (freeze != lastFreeze_)
        {
            if (freeze) { feedbackBeforeFreeze_ = get(kFeedback); writeParam(kFeedback, 100.0f); }
            else writeParam(kFeedback, feedbackBeforeFreeze_);
            lastFreeze_ = freeze;
        }

        // Throw: with Routing = Send the Send knob shows 0 dB while Throw is held, and gets
        // its old value back afterwards.
        const bool thr = throwOn();
        if (thr != lastThrow_)
        {
            if (thr && getInt(kRouting) == kSend) { sendBeforeThrow_ = get(kMix); throwMovedSend_ = true; writeParam(kMix, 50.0f); }
            else if (!thr && throwMovedSend_) { writeParam(kMix, sendBeforeThrow_); throwMovedSend_ = false; }
            lastThrow_ = thr;
        }

        // Tap and Capture are keys: whatever the screen does, the plugin switches them off
        // 0.15 s after they went on (the short flash is the feedback on the screen).
        releaseKey(kTap, tapHeld_, numFrames);
        releaseKey(kCapture, captureHeld_, numFrames);

        // Tap: Time = the mean of the last tap intervals, Grid to Free.
        sinceTap_ += numFrames;
        if (risingEdge(kTap, lastTap_))
        {
            if (sinceTap_ > 2.0 * sampleRate_) tapCount_ = 0;
            else
            {
                taps_[tapCount_ % 4] = sinceTap_;
                ++tapCount_;
                const int k = tapCount_ < 4 ? tapCount_ : 4;
                double sum = 0.0;
                for (int i = 0; i < k; ++i) sum += taps_[i];
                const float ms = (float)(sum / k / sampleRate_ * 1000.0);
                if (ms >= 1.0f && ms <= 10000.0f)
                {
                    writeParam(kGrid, 0.0f);
                    writeParam(kTime, positionOfMs(ms));
                }
            }
            sinceTap_ = 0.0;
        }
    }

    // Throw counts as on for any value above zero, so a fader or knob that springs back to
    // zero when the finger lifts can drive it as well as a key.
    bool throwOn() const { return getNormalised(kThrow) > 0.02f; }

    void releaseKey(int index, int& held, int numFrames)
    {
        if (!getBool(index)) { held = 0; return; }
        held += numFrames;
        if (held > (int)(0.15f * sampleRate_)) { writeParam(index, 0.0f); held = 0; }
    }

    // Time in ms for a position, snapped to the nearest mark with Grid = Sync.
    float timeMs(float pos, float bpm, bool sync) const
    {
        const float ms = msOfPosition(pos);
        if (!sync) return ms;
        Mark m;
        return nearestMark(ms, bpm, m) ? m.ms : ms;
    }

    // Snapping with hysteresis: stay on the current mark until another one is clearly nearer.
    float snappedMs(float pos, float bpm)
    {
        const float ms = msOfPosition(pos);
        Mark m;
        if (!nearestMark(ms, bpm, m)) return ms;
        if (snappedValid_ && (m.base != snapped_.base || m.kind != snapped_.kind))
        {
            const float cur = markMs(snapped_.base, snapped_.kind, bpm);
            const float p = positionOfMs(ms);
            const float dOld = std::fabs(positionOfMs(cur) - p), dNew = std::fabs(positionOfMs(m.ms) - p);
            if (cur >= 1.0f && cur <= 10000.0f && dOld - dNew < 0.002f) return cur;
        }
        snapped_ = m; snappedValid_ = true;
        return m.ms;
    }

    Controls makeControls(double bpm, bool playing, bool ppqValid, double ppq)
    {
        Controls c;
        const bool sync = getInt(kGrid) == 1;
        c.delayMs = sync ? snappedMs(get(kTime), (float)bpm) : msOfPosition(get(kTime));
        lastDelayMs_ = c.delayMs;
        c.feedback = get(kFeedback) * 0.01f;
        c.mix = get(kMix) * 0.01f;
        c.sendGain = levelGain(get(kMix));
        c.returnGain = levelGain(get(kReturn));
        c.routing = getInt(kRouting);
        c.stereo = getInt(kStereoMode);
        c.spread = get(kSpread) * 0.01f;
        c.duck = get(kDuck) * 0.01f;
        c.machine.machine = clampMachine(getInt(kMachine));
        for (int i = 0; i < 4; ++i) c.machine.c[i] = get(kColor1 + i) * 0.01f;
        c.machine.sr = sampleRate_;
        c.lowCutHz = get(kLowCut);
        c.dampingHz = get(kDamping);
        c.freeze = getBool(kFreeze);
        c.throwOn = throwOn();
        c.lengthDiv = mpc::clamp(getInt(kLength), 0, 5);
        c.position = get(kPosition) * 0.01f;
        c.pitch = (float)getInt(kPitch);
        c.speed = speedDetent(get(kSpeed));
        c.voices = getInt(kVoices);
        c.voiceMix = get(kVoiceMix) * 0.01f;
        c.fxPos = getInt(kFxPos);
        c.sync = sync; c.playing = playing; c.ppqValid = ppqValid; c.bpm = bpm; c.ppq = ppq;
        return c;
    }

    // Speed rests on -2, -1, -1/2, 1/2, 1 and 2.
    static float speedDetent(float s)
    {
        static const float d[6] = {-2.0f, -1.0f, -0.5f, 0.5f, 1.0f, 2.0f};
        for (float v : d) if (std::fabs(s - v) < 0.06f) return v;
        return s;
    }

    static std::string dbText(float gain)
    {
        if (gain <= 0.001f) return "-inf dB";
        char buf[24];
        const float db = 20.0f * std::log10(gain);
        std::snprintf(buf, sizeof(buf), "%+.1f dB", (double)(std::fabs(db) < 0.05f ? 0.0f : db));
        return buf;
    }

    static std::string colorText(int machine, int slot, float v)
    {
        char buf[24];
        const char* name = kColorNames[machine][slot];
        if (!std::strcmp(name, "Fade")) { char t[16]; formatMs(5.0f * std::pow(200.0f, v), t, sizeof(t)); return t; }
        if (!std::strcmp(name, "Motor") || !std::strcmp(name, "Glide")) { formatMs(glideSecondsOf(v) * 1000.0f, buf, sizeof(buf)); return buf; }
        if (!std::strcmp(name, "Bits")) { std::snprintf(buf, sizeof(buf), "%d bit", (int)std::lround(16.0f - 12.0f * v)); return buf; }
        if (!std::strcmp(name, "Rate")) { std::snprintf(buf, sizeof(buf), "%.1f kHz", (double)(44.1f * std::pow(4.0f / 44.1f, v))); return buf; }
        if (!std::strcmp(name, "Interval")) { std::snprintf(buf, sizeof(buf), "%+d st", shimmerInterval(v)); return buf; }
        std::snprintf(buf, sizeof(buf), "%d%%", (int)std::lround(v * 100.0f));
        return buf;
    }

    EchoEngine engine_;
    float sampleRate_ = 44100.0f, displayBpm_ = 120.0f, lastDelayMs_ = 375.0f;
    float colorMemory_[kNumMachines][4] = {};
    int lastMachine_ = kTape;
    bool lastFreeze_ = false, lastTap_ = false, lastCapture_ = false;
    float feedbackBeforeFreeze_ = 40.0f, sendBeforeThrow_ = 0.0f;
    bool lastThrow_ = false, throwMovedSend_ = false;
    double taps_[4] = {}, sinceTap_ = 1e9;
    int tapCount_ = 0, tapHeld_ = 0, captureHeld_ = 0;
    Mark snapped_;
    bool snappedValid_ = false;

    float inL_[kChunk] = {}, inR_[kChunk] = {}, outL_[kChunk] = {}, outR_[kChunk] = {};
};

MPC_PLUGIN_ENTRY(EchoLine)
