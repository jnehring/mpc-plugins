// Boom 808 - an MPC instrument plugin by Jan Nehring
//
// A monophonic synthesizer for modern 808 basses (spec/concept-note.md). Twelve Types,
// eight knobs, slides from overlapping notes, a built-in duck for the kick.
//
// Signal flow (one voice, last note wins)
//
//              +-- 2x oversampled -----------------------------------------------+
//   pitch -->  | sine + 2nd harmonic + osc 2 --> drive curve --> Tone LP --> AA LP | --> DC block --+
//   (glide,    +------------------------------------------------------------------+               |
//    punch,                                                                                       +--> amp env
//    bend)  --> clean sine (Sub) --------------------------------------------------------------+     |
//                                                                                                     v
//                                                       click --> (+) --> Duck --> Volume --> Limiter --> out L/R
//
//   * Pitch runs in semitones at a control rate of one update per 16 samples; the phase
//     increment is interpolated in between. Glide is linear in semitones (exponential in Hz).
//   * Punch is a pitch envelope: the note starts up to two octaves higher and falls back.
//   * A new note (not a slide) resets the phase so every hit has the same punch. If the
//     previous note still sounds it is faded out over 3 ms first.
//   * Choosing a Type loads seven knob values (types.h) and crossfades the character over 30 ms.
//   * Duck lowers the 808 for the kick: on every quarter note (Beat, needs the MPC playing)
//     or on a MIDI note on this track (Note, default C0; that note makes no sound).

#include "mpc_plugin.h"
#include "dsp/biquad.h"
#include "dsp/math.h"
#include "dsp/noise.h"
#include "dsp/smoother.h"
#include "dsp/tempo.h"

#include "boom/shapers.h"
#include "boom/types.h"

#include <cmath>

namespace {

using namespace mpc::dsp;
using boom::kTypes;
using boom::kNumTypes;

// Parameter order is permanent once projects use the plugin: append only.
enum ParamIndex
{
    kVolume = 0,   // dB, output level before the limiter. Parameter 0 is nudged by the host on load.
    kType,         // which of the twelve Types; changing it loads Drive..Glide and Sub
    kDrive,        // %, saturation amount
    kTone,         // Hz, lowpass after the drive
    kPunch,        // %, depth and length of the pitch sweep at the start of a note
    kClick,        // %, level of the attack transient
    kDecay,        // s, fade of a held note; 10 s and above = Hold (no fade while held)
    kGlide,        // ms, slide time
    kTune,         // semitones
    kGlideMode,    // Legato / Always / Off
    kGlideSync,    // Off or a note value: glide time follows the tempo
    kBendRange,    // semitones of the pitch-bend wheel
    kRelease,      // ms, fade after note off
    kOctave,       // octaves
    kVelocity,     // %, how much velocity changes level and drive
    kSub,          // %, clean sine under the driven signal
    kDuckSource,   // Off / Beat / Note
    kDuckDepth,    // %
    kDuckTime,     // ms, recovery time
    kDuckNote,     // MIDI note that triggers the duck (Source = Note)
    kNumParams
};

enum GlideMode { kGlideLegato = 0, kGlideAlways, kGlideOff };
enum DuckSource { kDuckOff = 0, kDuckBeat, kDuckNoteSrc };

// Glide Sync choices and their length in quarter notes.
const char* const kSyncNames[] = {"Off", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4"};
constexpr float kSyncBeats[] = {0.0f, 0.0625f, 0.083333f, 0.125f, 0.166667f, 0.25f, 0.333333f, 0.5f, 0.666667f, 1.0f};
constexpr int kNumSyncs = (int)(sizeof(kSyncBeats) / sizeof(kSyncBeats[0]));

constexpr int   kOversample   = 2;
constexpr int   kControlEvery = 16;       // samples per control update
constexpr int   kMaxHeld      = 16;       // note stack
constexpr float kTypeFadeS    = 0.030f;
constexpr float kKillS        = 0.003f;   // fade-out before a re-strike
constexpr float kAttackS      = 0.0015f;
constexpr float kClickS       = 0.006f;
constexpr float kDuckAttackS  = 0.002f;
constexpr float kDuckHoldS    = 0.008f;
constexpr float kLimitThresh  = 0.891f;   // -1 dBFS
constexpr float kDrivenLevel  = 0.6f;
constexpr float kSubLevel     = 0.55f;

const char* const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

} // namespace

class Boom808 : public mpc::Plugin
{
public:
    Boom808() : mpc::Plugin(makeInfo())
    {
        std::vector<std::string> typeNames, syncNames;
        for (const boom::Type& t : kTypes) typeNames.push_back(t.name);
        for (const char* s : kSyncNames) syncNames.push_back(s);
        const boom::Preset& d = kTypes[boom::kDefaultType].preset;

        addParam(mpc::floatParam("volume", "Volume", -24.0f, 6.0f, 0.0f, "dB", 1));
        addParam(mpc::choiceParam("type", "Type", typeNames, boom::kDefaultType));
        addParam(mpc::floatParam("drive", "Drive", 0.0f, 100.0f, d.drive, "%", 0));
        addParam(mpc::logParam("tone", "Tone", 200.0f, 12000.0f, d.toneHz, "", 0));
        addParam(mpc::floatParam("punch", "Punch", 0.0f, 100.0f, d.punch, "%", 0));
        addParam(mpc::floatParam("click", "Click", 0.0f, 100.0f, d.click, "%", 0));
        addParam(mpc::logParam("decay", "Decay", 0.1f, boom::kDecayHold, d.decayS, "", 2));
        addParam(mpc::floatParam("glide", "Glide", 0.0f, 500.0f, d.glideMs, "", 0, 0.5f));
        addParam(mpc::intParam("tune", "Tune", -12, 12, 0, "st"));
        addParam(mpc::choiceParam("glide_mode", "Glide Mode", {"Legato", "Always", "Off"}, kGlideLegato));
        addParam(mpc::choiceParam("glide_sync", "Glide Sync", syncNames, 0));
        addParam(mpc::intParam("bend_range", "Bend Range", 1, 24, 12, "st"));
        addParam(mpc::logParam("release", "Release", 5.0f, 2000.0f, 60.0f, "", 0));
        addParam(mpc::intParam("octave", "Octave", -2, 2, 0, ""));
        addParam(mpc::floatParam("velocity", "Velocity", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam("sub", "Sub", 0.0f, 100.0f, d.sub, "%", 0));
        addParam(mpc::choiceParam("duck_source", "Duck Source", {"Off", "Beat", "Note"}, kDuckOff));
        addParam(mpc::floatParam("duck_depth", "Duck Depth", 0.0f, 100.0f, 60.0f, "%", 0));
        addParam(mpc::logParam("duck_time", "Duck Time", 20.0f, 500.0f, 120.0f, "", 0));
        addParam(mpc::intParam("duck_note", "Duck Note", 0, 127, 24, ""));

        // One built-in program per Type (the MPC's preset list). Plain values in parameter order.
        for (int i = 0; i < kNumTypes; ++i)
        {
            const boom::Preset& p = kTypes[i].preset;
            addProgram(kTypes[i].name, {0.0f, (float)i, p.drive, p.toneHz, p.punch, p.click, p.decayS, p.glideMs,
                                        0.0f, (float)kGlideLegato, 0.0f, 12.0f, 60.0f, 0.0f, 50.0f, p.sub,
                                        (float)kDuckOff, 60.0f, 120.0f, 24.0f});
        }
    }

    // ------------------------------------------------------------------------------------------
    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sr_ = (float)sampleRate;
        osr_ = sr_ * (float)kOversample;
        drive_.setTime(20.0f, sampleRate);
        sub_.setTime(20.0f, sampleRate);
        tone_.setTime(20.0f, sampleRate);
        volume_.setTime(20.0f, sampleRate);
        // 4th-order Butterworth at 0.45 x sr, run at the oversampled rate before decimation.
        aa1_.setCoeffs(BiquadCoeffs::lowpass(osr_, 0.45f * sr_, 0.5412f));
        aa2_.setCoeffs(BiquadCoeffs::lowpass(osr_, 0.45f * sr_, 1.3066f));
        dcR_ = 1.0f - 6.2831853f * 10.0f / sr_;
        limRelease_ = std::exp(-1.0f / (0.12f * sr_));
        reset();
    }

    void reset() override
    {
        appliedType_ = clampType(getInt(kType));   // a loaded project keeps its own knob values
        charType_ = prevType_ = appliedType_;
        typeFade_ = 1.0f;

        held_ = 0; lastNote_ = -1; pendingGlideNote_ = -1;
        stage_ = kStIdle; level_ = 0.0f; pending_ = false;
        phase_ = phase2_ = 0.0f; inc_ = incStep_ = 0.0f; ctrlCount_ = 0;
        pitch_ = glideTarget_ = 36.0f; glideRate_ = 0.0f; punchEnv_ = 0.0f;
        bend_ = bendTarget_ = 0.0f;
        clickPos_ = clickLen_ = 0; clickPhase_ = 0.0f;
        duckEnv_ = 0.0f; duckStage_ = 0; duckCount_ = 0; lastBeat_ = -1.0e9;
        dcX1_ = dcY1_ = 0.0f; limEnv_ = 0.0f;
        aa1_.reset(); aa2_.reset(); toneF_.reset();
        drive_.snap(get(kDrive) * 0.01f);
        sub_.snap(get(kSub) * 0.01f);
        tone_.snap(get(kTone));
        volume_.snap(dbToGain(get(kVolume)));
        lastToneHz_ = -1.0f; lastK_ = -1.0f;
        updateFilters(true);
        noise_.reseed(0x808u);
    }

    // ------------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
        applyTypeChange();

        bpm_ = ctx.transport.tempoValid ? ctx.transport.bpm : 120.0;
        drive_.setTarget(get(kDrive) * 0.01f);
        sub_.setTarget(get(kSub) * 0.01f);
        tone_.setTarget(get(kTone));
        volume_.setTarget(dbToGain(get(kVolume)));
        decayHold_ = get(kDecay) >= boom::kDecayHoldFrom;
        decayCoef_ = decayHold_ ? 1.0f : std::exp(-4.0f / (get(kDecay) * sr_));
        releaseCoef_ = std::exp(-4.0f / (get(kRelease) * 0.001f * sr_));
        duckSource_ = getInt(kDuckSource);
        duckDepth_ = get(kDuckDepth) * 0.01f;
        duckDecay_ = std::exp(-3.0f / (get(kDuckTime) * 0.001f * sr_));
        velAmount_ = get(kVelocity) * 0.01f;
        clickAmount_ = get(kClick) * 0.014f;

        const bool beatDuck = duckSource_ == kDuckBeat && ctx.transport.playing && ctx.transport.ppqValid;
        const double ppqPerFrame = safeBpm(bpm_) / 60.0 / (double)sr_;
        if (!beatDuck) lastBeat_ = -1.0e9;

        const int n = ctx.numFrames;
        const int numCh = mpc::clamp(ctx.numOutputs, 0, 2);
        int ev = 0;
        for (int i = 0; i < n; ++i)
        {
            while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= i) handleMidi(ctx.midi[ev++]);
            if (beatDuck)
            {
                const double beat = std::floor(ctx.transport.ppqPos + ppqPerFrame * (double)i + 1.0e-7);
                if (beat != lastBeat_) { lastBeat_ = beat; triggerDuck(); }
            }
            const float y = renderSample();
            if (numCh > 0) ctx.outputs[0][i] = y;
            if (numCh > 1) ctx.outputs[1][i] = y;
        }
        while (ev < ctx.numMidiEvents) handleMidi(ctx.midi[ev++]);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[32];
        switch (index)
        {
            case kTone:
                if (v >= 1000.0f) std::snprintf(buf, sizeof(buf), "%.1f kHz", (double)v * 0.001);
                else std::snprintf(buf, sizeof(buf), "%d Hz", (int)std::lround(v));
                break;
            case kDecay:
                if (v >= boom::kDecayHoldFrom) { out = "Hold"; return true; }
                if (v < 1.0f) std::snprintf(buf, sizeof(buf), "%d ms", (int)std::lround(v * 1000.0f));
                else std::snprintf(buf, sizeof(buf), "%.1f s", (double)v);
                break;
            case kGlide:
                if (getInt(kGlideSync) > 0) { out = kSyncNames[mpc::clamp(getInt(kGlideSync), 0, kNumSyncs - 1)]; return true; }
                if (v < 1.0f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof(buf), "%d ms", (int)std::lround(v));
                break;
            case kRelease:
            case kDuckTime:
                if (v < 1000.0f) std::snprintf(buf, sizeof(buf), "%d ms", (int)std::lround(v));
                else std::snprintf(buf, sizeof(buf), "%.2f s", (double)v * 0.001);
                break;
            case kTune:
                std::snprintf(buf, sizeof(buf), "%+d", (int)std::lround(v));
                if (std::lround(v) == 0) std::snprintf(buf, sizeof(buf), "0");
                break;
            case kOctave:
                std::snprintf(buf, sizeof(buf), "%+d", (int)std::lround(v));
                if (std::lround(v) == 0) std::snprintf(buf, sizeof(buf), "0");
                break;
            case kDuckNote:
            {
                const int note = mpc::clamp((int)std::lround(v), 0, 127);
                std::snprintf(buf, sizeof(buf), "%s%d", kNoteNames[note % 12], note / 12 - 2);   // MPC: 36 = C1
                break;
            }
            default:
                return false;
        }
        out = buf;
        return true;
    }

private:
    enum Stage { kStIdle, kStAttack, kStHold, kStRelease, kStKill };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Boom 808";
        info.vendor       = "Jan Nehring";   // must match plugin.json "manufacturer"
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);   // must match plugin.json "uid"
        info.version      = 1000;            // 1.0.0.0
        info.isInstrument = true;
        info.numInputs    = 0;
        info.numOutputs   = 2;
        info.tailSamples  = 3 * 44100;       // longest release (2 s) plus the limiter
        return info;
    }

    static constexpr char kUid[5] = "J2jI";

    static int clampType(int t) { return mpc::clamp(t, 0, kNumTypes - 1); }

    // ---- Type change: load the Type's knob values and crossfade the character ----------------
    void applyTypeChange()
    {
        const int t = clampType(getInt(kType));
        if (t == appliedType_) return;
        appliedType_ = t;
        const boom::Preset& p = kTypes[t].preset;
        const int idx[] = {kDrive, kTone, kPunch, kClick, kDecay, kGlide, kSub};
        const float val[] = {p.drive, p.toneHz, p.punch, p.click, p.decayS, p.glideMs, p.sub};
        for (int k = 0; k < 7; ++k)
        {
            set(idx[k], val[k]);
            notifyHostParameterChanged(idx[k]);
        }
        prevType_ = typeFade_ < 1.0f ? (typeFade_ < 0.5f ? prevType_ : charType_) : charType_;
        charType_ = t;
        typeFade_ = 0.0f;
    }

    // ---- MIDI ----------------------------------------------------------------------------------
    void handleMidi(const mpc::MidiEvent& e)
    {
        if (e.isNoteOn()) noteOn(e.note(), (float)e.velocity() / 127.0f);
        else if (e.isNoteOff()) noteOff(e.note());
        else if (e.isPitchBend()) bendTarget_ = (float)e.pitchBend() / 8192.0f * (float)getInt(kBendRange);
        else if (e.isAllNotesOff()) { held_ = 0; if (stage_ != kStIdle && stage_ != kStKill) stage_ = kStRelease; pending_ = false; }
    }

    void noteOn(int note, float vel)
    {
        if (duckSource_ == kDuckNoteSrc && note == getInt(kDuckNote)) { triggerDuck(); return; }

        const bool legato = held_ > 0 && stage_ != kStIdle;
        removeHeld(note);
        if (held_ < kMaxHeld) heldNotes_[held_++] = note;
        const int last = lastNote_;
        lastNote_ = note;

        const float glideS = glideSeconds();
        const int mode = getInt(kGlideMode);
        if (mode == kGlideLegato && legato && glideS > 0.0f)
        {
            slideTo(note, glideS);
        }
        else if (mode == kGlideAlways && last >= 0 && glideS > 0.0f)
        {
            if (legato) slideTo(note, glideS);
            else { strike(last, vel); slideTo(note, glideS); }   // a new hit on the old pitch, then the slide
        }
        else
        {
            strike(note, vel);
        }
    }

    void noteOff(int note)
    {
        if (duckSource_ == kDuckNoteSrc && note == getInt(kDuckNote)) return;
        const bool wasTop = held_ > 0 && heldNotes_[held_ - 1] == note;
        removeHeld(note);
        if (!wasTop || stage_ == kStIdle) return;
        if (held_ > 0)
        {
            const int back = heldNotes_[held_ - 1];
            const float glideS = getInt(kGlideMode) == kGlideOff ? 0.0f : glideSeconds();
            slideTo(back, glideS);
            lastNote_ = back;
            return;
        }
        if (stage_ == kStKill) { pending_ = false; return; }
        stage_ = kStRelease;
    }

    void removeHeld(int note)
    {
        int w = 0;
        for (int r = 0; r < held_; ++r) if (heldNotes_[r] != note) heldNotes_[w++] = heldNotes_[r];
        held_ = w;
    }

    float glideSeconds() const
    {
        const int sync = mpc::clamp(getInt(kGlideSync), 0, kNumSyncs - 1);
        if (sync > 0) return beatsToSeconds(kSyncBeats[sync], bpm_);
        return get(kGlide) * 0.001f;
    }

    // Slide now, or right after the 3 ms fade if a new hit is waiting for it.
    void slideTo(int note, float seconds)
    {
        if (stage_ == kStKill && pending_) { pendingGlideNote_ = note; pendingGlideS_ = seconds; return; }
        glideTo((float)note, seconds);
    }

    void glideTo(float note, float seconds)
    {
        glideTarget_ = note;
        const float ticks = seconds * sr_ / (float)kControlEvery;
        if (ticks < 1.0f) { pitch_ = note; glideRate_ = 0.0f; }
        else glideRate_ = std::fabs(note - pitch_) / ticks;
        ctrlCount_ = 0;
    }

    // A new hit. If the voice still sounds, fade it out over 3 ms first, then start.
    void strike(int note, float vel)
    {
        pendingNote_ = note; pendingVel_ = vel; pendingGlideNote_ = -1;
        if (stage_ != kStIdle && level_ > 1.0e-3f) { stage_ = kStKill; pending_ = true; killStep_ = level_ / (kKillS * sr_); return; }
        start(note, vel);
    }

    void start(int note, float vel)
    {
        pending_ = false;
        phase_ = phase2_ = 0.0f;
        pitch_ = glideTarget_ = (float)note; glideRate_ = 0.0f;
        punchEnv_ = 1.0f;
        velGain_ = 1.0f - velAmount_ + velAmount_ * vel;
        velDrive_ = 1.0f - 0.5f * velAmount_ + 0.5f * velAmount_ * vel;
        stage_ = kStAttack; level_ = 0.0f;
        clickPos_ = 0; clickLen_ = (int)(kClickS * sr_); clickPhase_ = 0.0f;
        ctrlCount_ = 0; snapInc_ = true;
        if (pendingGlideNote_ >= 0) { glideTo((float)pendingGlideNote_, pendingGlideS_); pendingGlideNote_ = -1; }
    }

    void triggerDuck() { duckStage_ = 1; duckCount_ = 0; }

    // ---- control rate --------------------------------------------------------------------------
    void control()
    {
        ctrlCount_ = kControlEvery;
        const boom::Type& t = kTypes[charType_];

        // glide (semitones per tick) and pitch bend
        if (glideRate_ > 0.0f)
        {
            const float d = glideTarget_ - pitch_;
            if (std::fabs(d) <= glideRate_) { pitch_ = glideTarget_; glideRate_ = 0.0f; }
            else pitch_ += d > 0.0f ? glideRate_ : -glideRate_;
        }
        bend_ += (bendTarget_ - bend_) * 0.25f;

        // punch: up to two octaves (scaled by the Type), falling with a time constant of 12..62 ms
        const float punch = get(kPunch) * 0.01f;
        const float octaves = 2.0f * punch * t.punchScale;
        const float tau = (0.012f + 0.05f * punch) / std::fmax(0.6f, t.punchScale) / 2.3f;
        const float semis = pitch_ + 12.0f * octaves * punchEnv_ + bend_ + (float)getInt(kTune) + 12.0f * (float)getInt(kOctave);
        punchEnv_ *= std::exp(-(float)kControlEvery / (tau * sr_));
        if (punchEnv_ < 1.0e-4f) punchEnv_ = 0.0f;

        const float hz = mpc::clamp(440.0f * std::exp2((semis - 69.0f) * (1.0f / 12.0f)), 5.0f, 0.4f * sr_);
        const float target = hz / osr_;
        if (snapInc_) { inc_ = target; incStep_ = 0.0f; snapInc_ = false; }
        else incStep_ = (target - inc_) / (float)(kControlEvery * kOversample);

        ratio2_ = std::exp2(t.detune2 * (1.0f / 1200.0f));
        updateFilters(false);
    }

    void updateFilters(bool force)
    {
        const float hz = tone_.value();
        if (force || std::fabs(hz - lastToneHz_) > 0.002f * lastToneHz_)
        {
            lastToneHz_ = hz;
            toneF_.setCoeffs(BiquadCoeffs::lowpass(osr_, mpc::clamp(hz, 20.0f, 0.45f * osr_), 0.65f));
        }
        const float k = 1.0f + 14.0f * drive_.value();
        if (force || std::fabs(k - lastK_) > 0.002f || normType_ != charType_ || normPrev_ != prevType_)
        {
            lastK_ = k; normType_ = charType_; normPrev_ = prevType_;
            norm_ = boom::shapeNorm(kTypes[charType_].curve, k);
            normOld_ = boom::shapeNorm(kTypes[prevType_].curve, k);
        }
    }

    // ---- audio rate ----------------------------------------------------------------------------
    float oscMix(const boom::Type& t, float p, float p2, float dt2) const
    {
        float x = boom::sin2pi(p);
        if (t.h2 > 0.0f) x += t.h2 * boom::sin2pi(2.0f * p);
        if (t.mix2 > 0.0f) x += t.mix2 * boom::wave2(t.wave2, p2, dt2);
        return x;
    }

    float renderSample()
    {
        drive_.process(); sub_.process(); tone_.process();
        const float vol = volume_.process();
        if (--ctrlCount_ <= 0) control();

        // amplitude envelope
        switch (stage_)
        {
            case kStIdle:    level_ = 0.0f; break;
            case kStAttack:  level_ += 1.0f / (kAttackS * sr_); if (level_ >= 1.0f) { level_ = 1.0f; stage_ = kStHold; } break;
            case kStHold:    level_ *= decayCoef_; if (!decayHold_ && level_ < 1.0e-5f) stage_ = kStIdle; break;
            case kStRelease: level_ *= releaseCoef_; if (level_ < 1.0e-5f) stage_ = kStIdle; break;
            case kStKill:
                level_ -= killStep_;
                if (level_ <= 0.0f) { level_ = 0.0f; if (pending_) start(pendingNote_, pendingVel_); else stage_ = kStIdle; }
                break;
        }

        float out = 0.0f;
        if (stage_ != kStIdle)
        {
            const boom::Type& t = kTypes[charType_];
            const boom::Type& o = kTypes[prevType_];
            const float k = (1.0f + 14.0f * drive_.value()) * velDrive_ * 0.9f;
            const float ratio2 = ratio2_;
            float driven = 0.0f, clean = 0.0f;
            for (int s = 0; s < kOversample; ++s)
            {
                inc_ += incStep_;
                const float dt2 = inc_ * ratio2;
                const float x = oscMix(t, phase_, phase2_, dt2);
                float y = boom::shape(t.curve, x * k) * norm_;
                if (typeFade_ < 1.0f)
                {
                    const float xo = oscMix(o, phase_, phase2_, dt2);
                    const float yo = boom::shape(o.curve, xo * k) * normOld_;
                    y = yo + (y - yo) * typeFade_;
                }
                if (s == 0) clean = boom::sin2pi(phase_);
                phase_ += inc_; if (phase_ >= 1.0f) phase_ -= 1.0f;
                phase2_ += dt2; if (phase2_ >= 1.0f) phase2_ -= 1.0f;
                y = toneF_.process(y);
                y = aa2_.process(aa1_.process(y));
                if (s == kOversample - 1) driven = y;
            }
            if (typeFade_ < 1.0f) typeFade_ = std::fmin(1.0f, typeFade_ + 1.0f / (kTypeFadeS * sr_));

            // DC block on the driven part (asymmetric curves)
            const float dc = driven - dcX1_ + dcR_ * dcY1_;
            dcX1_ = driven; dcY1_ = dc;

            const float sub = sub_.value();
            out = (kDrivenLevel * (1.0f - 0.35f * sub) * dc + kSubLevel * sub * clean) * level_ * velGain_;
        }
        else
        {
            // keep the filters quiet while idle
            dcX1_ = dcY1_ = 0.0f;
            if (typeFade_ < 1.0f) typeFade_ = 1.0f;
        }

        // click
        if (clickPos_ < clickLen_)
        {
            const float tt = (float)clickPos_ / (float)clickLen_;
            const float env = (1.0f - tt) * (1.0f - tt);
            clickPhase_ += kTypes[charType_].clickHz / sr_;
            const float c = (0.7f * boom::sin2pi(clickPhase_) + 0.3f * noise_.process()) * env;
            out += c * clickAmount_ * velGain_;
            ++clickPos_;
        }

        // duck
        if (duckStage_ == 1) { duckEnv_ += 1.0f / (kDuckAttackS * sr_); if (duckEnv_ >= 1.0f) { duckEnv_ = 1.0f; duckStage_ = 2; duckCount_ = 0; } }
        else if (duckStage_ == 2) { if (++duckCount_ >= (int)(kDuckHoldS * sr_)) duckStage_ = 3; }
        else if (duckStage_ == 3) { duckEnv_ *= duckDecay_; if (duckEnv_ < 1.0e-4f) { duckEnv_ = 0.0f; duckStage_ = 0; } }
        if (duckSource_ == kDuckOff) { duckEnv_ = 0.0f; duckStage_ = 0; }
        out *= 1.0f - duckDepth_ * duckEnv_;

        // volume and limiter
        out *= vol;
        const float a = std::fabs(out);
        limEnv_ = a > limEnv_ ? a : a + (limEnv_ - a) * limRelease_;   // instant attack: never above the threshold
        if (limEnv_ > kLimitThresh) out *= kLimitThresh / limEnv_;
        return mpc::clamp(out, -1.0f, 1.0f);
    }

    // ---- state ---------------------------------------------------------------------------------
    float sr_ = 44100.0f, osr_ = 88200.0f;
    double bpm_ = 120.0;

    int appliedType_ = boom::kDefaultType, charType_ = boom::kDefaultType, prevType_ = boom::kDefaultType;
    float typeFade_ = 1.0f;

    int heldNotes_[kMaxHeld] = {};
    int held_ = 0, lastNote_ = -1;

    Stage stage_ = kStIdle;
    float level_ = 0.0f, killStep_ = 0.0f;
    bool pending_ = false;
    int pendingNote_ = 36, pendingGlideNote_ = -1;
    float pendingGlideS_ = 0.0f;
    float pendingVel_ = 1.0f, velGain_ = 1.0f, velDrive_ = 1.0f, velAmount_ = 0.5f;
    bool decayHold_ = true;
    float decayCoef_ = 1.0f, releaseCoef_ = 0.99f;

    float phase_ = 0.0f, phase2_ = 0.0f, inc_ = 0.0f, incStep_ = 0.0f;
    bool snapInc_ = false;
    int ctrlCount_ = 0;
    float pitch_ = 36.0f, glideTarget_ = 36.0f, glideRate_ = 0.0f, punchEnv_ = 0.0f;
    float bend_ = 0.0f, bendTarget_ = 0.0f;

    int clickPos_ = 0, clickLen_ = 0;
    float clickPhase_ = 0.0f, clickAmount_ = 0.28f, ratio2_ = 1.0f;
    WhiteNoise noise_;

    int duckSource_ = kDuckOff, duckStage_ = 0, duckCount_ = 0;
    float duckEnv_ = 0.0f, duckDepth_ = 0.6f, duckDecay_ = 0.999f;
    double lastBeat_ = -1.0e9;

    Smoother drive_, sub_, tone_, volume_;
    Biquad toneF_, aa1_, aa2_;
    float lastToneHz_ = -1.0f, lastK_ = -1.0f, norm_ = 1.0f, normOld_ = 1.0f;
    int normType_ = -1, normPrev_ = -1;
    float dcX1_ = 0.0f, dcY1_ = 0.0f, dcR_ = 0.9986f;
    float limEnv_ = 0.0f, limRelease_ = 0.9998f;
};

MPC_PLUGIN_ENTRY(Boom808)
