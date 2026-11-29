// DJ Effects - an MPC insert effect plugin by Jan Nehring
//
// One big Macro knob, eleven modes (see spec/concept-note.md). Each mode is a complete
// effect that runs from neutral (Macro at 0) to extreme (Macro at -100 % or +100 %).
// Left and right of the centre are two directions of the same effect.
//
// Signal flow
//
//   in --> [ copy chunk ] --+--> active mode ------------+--> mode crossfade --> Volume --> out
//                           +--> previous mode (50 ms) --+
//
//   * The host's buffer is cut into chunks of 64 frames. Macro and Character are smoothed
//     per frame (25 ms) and handed to the mode with the chunk (modes/common.h).
//   * Changing Mode crossfades from the old mode to the new one over 50 ms; the new mode
//     starts from a clean state. The old mode's tail ends with the fade.
//   * Every mode leaves the signal untouched at the centre once its tail (echo, reverb)
//     has died away: the output is then bit for bit the input.
//
// The modes, in Mode order (never reorder: projects save the index):
//   1 DJ Filter    modes/dj_filter.h     7 Roll         modes/roll.h
//   2 Space        modes/space.h         8 Jet          modes/jet.h
//   3 Dub Echo     modes/dub_echo.h      9 Barber Pole  modes/barber_pole.h
//   4 Noise        modes/noise.h        10 Wash Out     modes/wash_out.h
//   5 Crush        modes/crush.h        11 Tape Stop    modes/tape_stop.h
//   6 Gate         modes/gate.h
//
// Memory: about 4.5 MB per instance (Dub Echo 4 s, Roll 3 s, Tape Stop 5.9 s of stereo
// buffer, allocated in prepare()). CPU: see README.md.

#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/smoother.h"
#include "dsp/tempo.h"

#include "modes/common.h"
#include "modes/barber_pole.h"
#include "modes/crush.h"
#include "modes/dj_filter.h"
#include "modes/dub_echo.h"
#include "modes/gate.h"
#include "modes/jet.h"
#include "modes/noise.h"
#include "modes/roll.h"
#include "modes/space.h"
#include "modes/tape_stop.h"
#include "modes/wash_out.h"

#include <cmath>

namespace {

using namespace mpc::dsp;

// Parameter order is permanent once projects use the plugin: append only.
// The MPC Sample's Knob FX mapping in plugin.json refers to these indices.
enum ParamIndex
{
    kVolume = 0,   // dB, output level. Parameter 0 is nudged by the host on load: harmless here.
    kMacro,        // %, -100..+100. The effect amount; 0 = neutral.
    kMode,         // choice, which effect sits on the Macro knob.
    kCharacter,    // %, 0..100. A per-mode fine control (see each mode's header).
    kBeat,         // note division for Dub Echo, Gate and Roll.
    kNumParams
};

enum ModeIndex
{
    kModeDjFilter = 0,
    kModeSpace,
    kModeDubEcho,
    kModeNoise,
    kModeCrush,
    kModeGate,
    kModeRoll,
    kModeJet,
    kModeBarberPole,
    kModeWashOut,
    kModeTapeStop,
    kNumModes
};

constexpr float kModeFadeSeconds = 0.05f;

} // namespace

class DJEffects : public mpc::Plugin
{
public:
    DJEffects() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam("volume", "Volume", -24.0f, 6.0f, 0.0f, "dB", 1));
        addParam(mpc::floatParam("macro", "Macro", -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("mode", "Mode",
                                  {"DJ Filter", "Space", "Dub Echo", "Noise", "Crush", "Gate",
                                   "Roll", "Jet", "Barber", "Wash Out", "Tape Stop"},
                                  kModeDjFilter));
        addParam(mpc::floatParam("character", "Character", 0.0f, 100.0f, 30.0f, "%", 0));
        addParam(mpc::choiceParam("beat", "Beat", divisionNames(), kDivisionEighth));

        modes_[kModeDjFilter]   = &djFilter_;
        modes_[kModeSpace]      = &space_;
        modes_[kModeDubEcho]    = &dubEcho_;
        modes_[kModeNoise]      = &noise_;
        modes_[kModeCrush]      = &crush_;
        modes_[kModeGate]       = &gate_;
        modes_[kModeRoll]       = &roll_;
        modes_[kModeJet]        = &jet_;
        modes_[kModeBarberPole] = &barberPole_;
        modes_[kModeWashOut]    = &washOut_;
        modes_[kModeTapeStop]   = &tapeStop_;

        // Built-in programs: plain values in parameter order
        // (Volume, Macro, Mode, Character, Beat).
        const float e = (float)kDivisionEighth, s = (float)kDivisionSixteenth;
        const float dottedEighth = 9.0f;   // "1/8D" in dsp/tempo.h
        addProgram("DJ Filter",   {0.0f, 0.0f, (float)kModeDjFilter,   30.0f, e});
        addProgram("Resonant",    {0.0f, 0.0f, (float)kModeDjFilter,   70.0f, e});
        addProgram("Space",       {0.0f, 0.0f, (float)kModeSpace,      40.0f, e});
        addProgram("Dub Echo",    {0.0f, 0.0f, (float)kModeDubEcho,    50.0f, dottedEighth});
        addProgram("Noise Riser", {0.0f, 0.0f, (float)kModeNoise,      40.0f, e});
        addProgram("Crush",       {0.0f, 0.0f, (float)kModeCrush,      30.0f, e});
        addProgram("Gate 1/16",   {0.0f, 0.0f, (float)kModeGate,       40.0f, s});
        addProgram("Roll",        {0.0f, 0.0f, (float)kModeRoll,        0.0f, e});
        addProgram("Jet",         {0.0f, 0.0f, (float)kModeJet,        30.0f, e});
        addProgram("Barber Pole", {0.0f, 0.0f, (float)kModeBarberPole, 70.0f, e});
        addProgram("Wash Out",    {0.0f, 0.0f, (float)kModeWashOut,    30.0f, e});
        addProgram("Tape Stop",   {0.0f, 0.0f, (float)kModeTapeStop,   40.0f, e});
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sampleRate_ = (float)sampleRate;
        for (djfx::Mode* m : modes_) m->prepare(sampleRate);
        macro_.setTime(25.0f, sampleRate);
        character_.setTime(25.0f, sampleRate);
        fadeStep_ = (float)(1.0 / (kModeFadeSeconds * sampleRate));
        reset();
    }

    void reset() override
    {
        for (djfx::Mode* m : modes_) m->reset();
        macro_.snap(get(kMacro) * 0.01f);
        character_.snap(get(kCharacter) * 0.01f);
        volume_.snap(dbToGain(get(kVolume)));
        current_ = clampMode(getInt(kMode));
        previous_ = current_;
        fade_ = 1.0f;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int numFrames   = ctx.numFrames;
        const int numChannels = mpc::clamp(ctx.numOutputs, 0, 2);

        // A mode change starts a crossfade (one at a time: a newer change waits for it).
        const int wanted = clampMode(getInt(kMode));
        if (wanted != current_ && fade_ >= 1.0f)
        {
            previous_ = current_;
            current_ = wanted;
            modes_[current_]->reset();
            fade_ = 0.0f;
        }

        macro_.setTarget(get(kMacro) * 0.01f);
        character_.setTarget(get(kCharacter) * 0.01f);
        volume_.setTarget(dbToGain(get(kVolume)), numFrames);

        djfx::Block b;
        b.beats = divisionBeats(getInt(kBeat));
        b.bpm = ctx.transport.tempoValid ? ctx.transport.bpm : 120.0;
        b.playing = ctx.transport.playing;
        b.ppqValid = ctx.transport.ppqValid;
        b.sampleRate = sampleRate_;
        const double ppqPerFrame = safeBpm(b.bpm) / 60.0 / (double)sampleRate_;

        for (int start = 0; start < numFrames; start += djfx::kChunk)
        {
            const int n = std::min(djfx::kChunk, numFrames - start);
            // Copy the input first: the host processes in place and two modes may read it.
            for (int i = 0; i < n; ++i)
            {
                inL_[i] = input(ctx, 0, start + i);
                inR_[i] = numChannels > 1 ? input(ctx, 1, start + i) : inL_[i];
                macroBuf_[i] = macro_.process();
                character_.process();
            }
            b.inL = inL_; b.inR = inR_; b.n = n; b.macro = macroBuf_;
            b.character = character_.value();
            b.ppq = ctx.transport.ppqPos + ppqPerFrame * (double)start;

            b.outL = outL_; b.outR = outR_;
            modes_[current_]->process(b);

            if (fade_ < 1.0f)
            {
                b.outL = oldL_; b.outR = oldR_;
                modes_[previous_]->process(b);
                for (int i = 0; i < n; ++i)
                {
                    fade_ = std::fmin(1.0f, fade_ + fadeStep_);
                    outL_[i] = oldL_[i] + fade_ * (outL_[i] - oldL_[i]);
                    outR_[i] = oldR_[i] + fade_ * (outR_[i] - oldR_[i]);
                }
                if (fade_ >= 1.0f) modes_[previous_]->reset();
            }

            for (int i = 0; i < n; ++i)
            {
                const float gain = volume_.next();
                const float l = gain == 1.0f ? outL_[i] : outL_[i] * gain;
                const float r = gain == 1.0f ? outR_[i] : outR_[i] * gain;
                if (numChannels > 0) ctx.outputs[0][start + i] = l;
                if (numChannels > 1) ctx.outputs[1][start + i] = r;
            }
        }
    }

    bool formatValue(int index, float plainValue, std::string& out) override
    {
        if (index != kMacro) return false;
        // "L 40" / "Off" / "R 40": which side is active and how far. DJ Filter says LP / HP.
        const float amount = std::fabs(plainValue);
        if (amount <= djfx::kDeadZone * 100.0f) { out = "Off"; return true; }
        const bool filter = clampMode(getInt(kMode)) == kModeDjFilter;
        const char* side = plainValue < 0.0f ? (filter ? "LP" : "L") : (filter ? "HP" : "R");
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%s %d", side, (int)std::lround(amount));
        out = buf;
        return true;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "DJ Effects";
        info.vendor       = "Jan Nehring";   // must match plugin.json "manufacturer"
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);   // must match plugin.json "uid"
        info.version      = 1000;            // 1.0.0.0
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.tailSamples  = 8 * 44100;       // Wash Out's longest decay
        return info;
    }

    static constexpr char kUid[5] = "Jwkd";

    static int clampMode(int m) { return mpc::clamp(m, 0, (int)kNumModes - 1); }

    static float input(const mpc::ProcessContext& ctx, int ch, int i)
    {
        return (ctx.inputs != nullptr && ch < ctx.numInputs && ctx.inputs[ch] != nullptr) ? ctx.inputs[ch][i] : 0.0f;
    }

    djfx::DjFilterMode   djFilter_;
    djfx::SpaceMode      space_;
    djfx::DubEchoMode    dubEcho_;
    djfx::NoiseMode      noise_;
    djfx::CrushMode      crush_;
    djfx::GateMode       gate_;
    djfx::RollMode       roll_;
    djfx::JetMode        jet_;
    djfx::BarberPoleMode barberPole_;
    djfx::WashOutMode    washOut_;
    djfx::TapeStopMode   tapeStop_;
    djfx::Mode*          modes_[kNumModes] = {};

    Smoother   macro_, character_;
    LinearRamp volume_;
    float      sampleRate_ = 44100.0f;
    int        current_ = kModeDjFilter, previous_ = kModeDjFilter;
    float      fade_ = 1.0f, fadeStep_ = 0.0005f;

    float inL_[djfx::kChunk] = {}, inR_[djfx::kChunk] = {};
    float outL_[djfx::kChunk] = {}, outR_[djfx::kChunk] = {};
    float oldL_[djfx::kChunk] = {}, oldR_[djfx::kChunk] = {};
    float macroBuf_[djfx::kChunk] = {};
};

MPC_PLUGIN_ENTRY(DJEffects)
