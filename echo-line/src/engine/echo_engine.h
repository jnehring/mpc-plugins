// engine/echo_engine.h - the whole delay: memory, machines, feedback, routing, freeze,
// capture and the LOOP effects. EchoLine.cpp turns parameters into Controls once per
// chunk and calls process(); nothing here touches plugin parameters.
//
// Signal flow (per channel; Ping-Pong crosses the feedback between the channels)
//
//   in --+------------------------------------------------------------ dry -----+
//        |                                                                       |
//        +-> send / throw -> (+) -> limit -> memory -> machine read -> colour ---+--> wet
//                             ^                                       |          |
//                             +-- DC block <- damping <- low cut <- feedback <---+
//
//   wet -> [Pitch / Voices when FX Pos = Out] -> Return -> Duck -> Insert mix or Send add
//
// Freeze stops writing the memory and plays the frozen piece with a loop player
// (Length, Position, Speed, overdub with Throw). Capture records exactly one loop length
// once the input gets loud, then freezes. Delay and loop paths crossfade in 10 ms.

#ifndef ECHOLINE_ECHO_ENGINE_H
#define ECHOLINE_ECHO_ENGINE_H

#include "machines.h"
#include "ring.h"
#include "dsp/math.h"
#include "dsp/onepole.h"
#include "dsp/smoother.h"
#include "dsp/svf.h"

#include <cmath>

namespace echoline {

enum Routing { kInsert = 0, kSend };
enum StereoMode { kMono = 0, kStereo, kPingPong };
enum LoopState { kStateEmpty = 0, kStateArmed, kStateRec, kStateLoop, kStateOverdub };
enum FxPos { kFxOut = 0, kFxLoop };

constexpr int   kNumVoiceSets = 7;
constexpr int   kVoiceIntervals[kNumVoiceSets][2] = {{0, 0}, {12, 0}, {7, 0}, {4, 7}, {3, 7}, {5, 7}, {7, 12}};
constexpr int   kVoiceCount[kNumVoiceSets] = {0, 1, 1, 2, 2, 2, 2};
constexpr float kCaptureThreshold = 0.0316f;    // -30 dBFS
constexpr float kMemorySeconds = 11.0f;         // 10 s plus room for modulation and crossfades

struct Controls
{
    float delayMs = 375.0f;       // target time after snapping
    float feedback = 0.4f;        // 0 .. 1.1
    float mix = 0.3f;             // Insert: wet amount 0..1
    float sendGain = 0.6f;        // Send: linear
    float returnGain = 1.0f;      // linear
    int   routing = kInsert, stereo = kStereo;
    float spread = 0.5f;          // 0..1
    float duck = 0.0f;            // 0..1
    MachineParams machine;
    float lowCutHz = 80.0f, dampingHz = 6000.0f;
    bool  freeze = false, throwOn = false, capture = false;   // capture: true on the rising edge only
    // LOOP page
    int   lengthDiv = 0;          // window = loop length / 2^lengthDiv
    float position = 0.0f;        // 0..1
    float pitch = 0.0f;           // semitones
    float speed = 1.0f;           // -2..2
    int   voices = 0;             // index into kVoiceIntervals
    float voiceMix = 0.5f;        // 0..1
    int   fxPos = kFxOut;
    // transport, for starting a captured loop on the grid
    bool  sync = true, playing = false, ppqValid = false;
    double bpm = 120.0, ppq = 0.0;   // ppq at the chunk's first frame
};

// Pitch / Voices: up to three shifted copies, faded in and out so switching never clicks.
class LoopFx
{
public:
    void prepare(double sr) { for (PitchShifter& s : sh_) s.prepare(); amount_.setTime(10.0f, sr); reset(); }
    void reset() { for (PitchShifter& s : sh_) s.reset(); amount_.snap(0.0f); }
    void setup(float pitch, int voices, float voiceMix)
    {
        voices = voices < 0 ? 0 : (voices >= kNumVoiceSets ? kNumVoiceSets - 1 : voices);
        active_ = pitch != 0.0f || voices != 0;
        amount_.setTarget(active_ ? 1.0f : 0.0f);
        pitch_ = pitch; n_ = kVoiceCount[voices]; mix_ = voiceMix;
        sh_[0].setSemitones(pitch);
        sh_[1].setSemitones(pitch + (float)kVoiceIntervals[voices][0]);
        sh_[2].setSemitones(pitch + (float)kVoiceIntervals[voices][1]);
    }
    bool busy() const { return active_ || amount_.value() > 0.0f; }
    float process(float x)
    {
        const float a = amount_.process();
        if (a <= 0.0f) return x;
        const float main = sh_[0].process(x);
        float sum = 0.0f;
        const float v1 = sh_[1].process(x), v2 = sh_[2].process(x);
        if (n_ >= 1) sum += v1;
        if (n_ >= 2) sum += v2;
        const float m = pitch_ == 0.0f ? x : main;
        const float y = (m + mix_ * sum) / (1.0f + 0.5f * mix_ * (float)n_);
        return x + a * (y - x);
    }

private:
    PitchShifter sh_[3];
    Smoother amount_;
    bool active_ = false;
    float pitch_ = 0.0f, mix_ = 0.5f;
    int n_ = 0;
};

// Transparent below 0.8, rises smoothly to at most 1.0 above it.
inline float kneeLimit(float x)
{
    const float a = std::fabs(x);
    if (a <= 0.8f) return x;
    const float y = 0.8f + 0.2f * fastTanh((a - 0.8f) * 5.0f);
    return x < 0.0f ? -y : y;
}

class EchoEngine
{
public:
    void prepare(double sampleRate)
    {
        sr_ = (float)sampleRate;
        const int size = (int)(kMemorySeconds * sr_);
        for (int c = 0; c < 2; ++c)
        {
            ring_[c].prepare(size);
            for (int m = 0; m < kNumMachines; ++m) st_[m][c].prepare(sampleRate, c);
            loopSt_[c].prepare(sampleRate, c);
            fx_[c].prepare(sampleRate);
            loopFx_[c].prepare(sampleRate);
            loopLc_[c].setSampleRate(sampleRate);
            loopDa_[c].setSampleRate(sampleRate);
            lowCut_[c].setSampleRate(sampleRate);
            damping_[c].setSampleRate(sampleRate);
            dc_[c].prepare(sampleRate, 8.0f);
        }
        feedback_.setTime(20.0f, sampleRate);
        mix_.setTime(20.0f, sampleRate);
        send_.setTime(10.0f, sampleRate);
        ret_.setTime(20.0f, sampleRate);
        spread_.setTime(50.0f, sampleRate);
        lowCutHz_.setTime(30.0f, sampleRate);
        dampHz_.setTime(30.0f, sampleRate);
        pathFade_ = 1.0f / (0.010f * sr_);
        machineFade_ = 1.0f / (0.050f * sr_);
        reset();
    }

    void reset()
    {
        const float d = c_.delayMs * 0.001f * sr_;
        for (int c = 0; c < 2; ++c)
        {
            ring_[c].reset();
            for (int m = 0; m < kNumMachines; ++m) st_[m][c].reset(d);
            loopSt_[c].reset(d);
            fx_[c].reset();
            loopFx_[c].reset();
            loopLc_[c].reset(); loopDa_[c].reset();
            lowCut_[c].reset(); damping_[c].reset(); dc_[c].reset();
            fbOut_[c] = 0.0f;
        }
        feedback_.snap(c_.feedback);
        mix_.snap(c_.mix);
        send_.snap(c_.throwOn ? 1.0f : c_.sendGain);
        ret_.snap(c_.returnGain);
        spread_.snap(c_.spread);
        lowCutHz_.snap(c_.lowCutHz);
        dampHz_.snap(c_.dampingHz);
        updateFilters();
        machine_ = prevMachine_ = c_.machine.machine;
        machineX_ = 1.0f;
        phase_ = kRunning;
        armed_ = false;
        delayMix_ = 1.0f; loopMix_ = 0.0f;
        duckEnv_ = 0.0f;
        freezeRequest_ = false;
        loopGain_ = 1.0f;
        ctrlCount_ = 0;
    }

    void setControls(const Controls& c)
    {
        c_ = c;
        feedback_.setTarget(c.feedback);
        mix_.setTarget(c.mix);
        send_.setTarget(c.throwOn ? 1.0f : c.sendGain);
        ret_.setTarget(c.returnGain);
        spread_.setTarget(c.spread);
        lowCutHz_.setTarget(c.lowCutHz);
        dampHz_.setTarget(c.dampingHz);
        for (int ch = 0; ch < 2; ++ch) { fx_[ch].setup(c.pitch, c.voices, c.voiceMix); loopFx_[ch].setup(c.pitch, c.voices, c.voiceMix); }

        // machine change: hand the current delay over and crossfade 50 ms
        if (c.machine.machine != machine_ && machineX_ >= 1.0f)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const float d = st_[machine_][ch].currentDelay(machine_);
                st_[c.machine.machine][ch].reset(d);
            }
            loopSt_[0].reset(loopSt_[0].glide.d); loopSt_[1].reset(loopSt_[1].glide.d);
            prevMachine_ = machine_;
            machine_ = c.machine.machine;
            machineX_ = 0.0f;
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            MachineParams p = c.machine; p.sr = sr_;
            p.machine = machine_;
            st_[machine_][ch].glide.setTime(glideSeconds(p), sr_);
            if (prevMachine_ != machine_) st_[prevMachine_][ch].glide.setTime(glideSeconds(p), sr_);
        }

        // freeze from the parameter
        if (c.freeze && phase_ == kRunning) enterFreeze(false);
        if (!c.freeze && phase_ == kFrozen && !freezeRequest_) exitFreeze();
        if (c.freeze) freezeRequest_ = false;   // the plugin has caught up with a capture

        // capture: arm, cancel, or re-arm over a playing loop
        if (c.capture)
        {
            if (phase_ == kRecording) {}
            else armed_ = !armed_;
        }
        chunkFrame_ = 0;
    }

    // In and out may alias (the plugin copies the input first anyway).
    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (--ctrlCount_ <= 0) { ctrlCount_ = 16; updateFilters(); }
            const float dryL = inL[i], dryR = inR[i];
            float wetL = 0.0f, wetR = 0.0f;
            processFrame(dryL, dryR, wetL, wetR);

            // Duck: the echoes step back while the input plays
            const float a = std::fmax(std::fabs(dryL), std::fabs(dryR));
            duckEnv_ += (a - duckEnv_) * (a > duckEnv_ ? 0.0075f : 0.00011f);
            const float duckGain = 1.0f - c_.duck * 0.9f * std::fmin(1.0f, duckEnv_ * 8.0f);
            const float g = ret_.process() * duckGain;
            wetL = kneeLimit(wetL * g);
            wetR = kneeLimit(wetR * g);

            if (c_.routing == kSend) { outL[i] = dryL + wetL; outR[i] = dryR + wetR; }
            else
            {
                const float m = mix_.process();
                const float gd = std::cos(m * kHalfPi), gw = std::sin(m * kHalfPi);
                outL[i] = dryL * gd + wetL * gw;
                outR[i] = dryR * gd + wetR * gw;
            }
            ++chunkFrame_;
        }
    }

    int loopState() const
    {
        if (phase_ == kRecording) return kStateRec;
        if (armed_) return kStateArmed;
        if (phase_ == kFrozen) return c_.throwOn ? kStateOverdub : kStateLoop;
        return kStateEmpty;
    }
    // True once after a capture finished: the plugin should switch the Freeze parameter on.
    bool takeFreezeRequest() { const bool r = freezeRequest_ && !freezeReported_; if (r) freezeReported_ = true; return r; }
    bool frozen() const { return phase_ == kFrozen; }
    float loopLengthMs() const { return (float)loopLen_ * 1000.0f / sr_; }

private:
    enum Phase { kRunning, kRecording, kFrozen };

    void updateFilters()
    {
        const float lc = lowCutHz_.process(), dh = dampHz_.process();
        for (int c = 0; c < 2; ++c)
        {
            lowCut_[c].set(lc, 0.1f); damping_[c].set(dh, 0.1f);
            loopLc_[c].set(lc, 0.1f); loopDa_[c].set(dh, 0.1f);
        }
    }

    float targetDelay(int ch) const
    {
        float d = c_.delayMs * 0.001f * sr_;
        if (ch == 1 && c_.stereo == kStereo) d *= 1.0f + (spreadNow_ - 0.5f);
        const float maxD = 10.0f * sr_;
        return d < 2.0f ? 2.0f : (d > maxD ? maxD : d);
    }

    // One machine's wet sample for a channel.
    float wetOf(int m, int ch, float d)
    {
        MachineParams p = c_.machine; p.machine = m; p.sr = sr_;
        MachineState& s = st_[m][ch];
        const float raw = machineRead(s, p, ring_[ch], d);
        return machineColour(s, p, raw, d);
    }

    void processFrame(float dryL, float dryR, float& wetL, float& wetR)
    {
        spreadNow_ = spread_.process();
        const float fb = feedback_.process();
        const float sendNow = send_.process();
        const float send = c_.routing == kSend ? sendNow : 1.0f;   // Insert: everything goes in

        // what goes into the memory
        float inL, inR;
        if (c_.stereo == kMono) { inL = inR = 0.5f * (dryL + dryR); }
        else if (c_.stereo == kPingPong) { inL = 0.5f * (dryL + dryR); inR = 0.0f; }
        else { inL = dryL; inR = dryR; }

        // ---- capture: wait for the input, record one loop length, then freeze -------
        if (armed_ && phase_ != kRecording && std::fmax(std::fabs(dryL), std::fabs(dryR)) > kCaptureThreshold)
        {
            armed_ = false;
            phase_ = kRecording;   // a playing loop fades out; the memory takes the new piece
            recLen_ = (int)(targetDelay(0) + 0.5f);
            if (recLen_ < 32) recLen_ = 32;
            recCount_ = 0;
            recStart_ = ring_[0].head();
        }

        // ---- delay path -------------------------------------------------------------
        float dl = 0.0f, dr = 0.0f;
        if (phase_ == kRecording)
        {
            ring_[0].write(kneeLimit(inL));
            ring_[1].write(kneeLimit(c_.stereo == kPingPong ? 0.5f * (dryL + dryR) : inR));
            if (++recCount_ >= recLen_) finishCapture();
        }
        else if (phase_ == kRunning || delayMix_ > 0.0f)
        {
            const float dL = targetDelay(0), dR = targetDelay(1);
            float wl = wetOf(machine_, 0, dL), wr = wetOf(machine_, 1, dR);
            if (machineX_ < 1.0f)
            {
                const float ol = wetOf(prevMachine_, 0, dL), orr = wetOf(prevMachine_, 1, dR);
                wl = ol + machineX_ * (wl - ol);
                wr = orr + machineX_ * (wr - orr);
                machineX_ += machineFade_;
                if (machineX_ >= 1.0f) { machineX_ = 1.0f; prevMachine_ = machine_; }
            }
            // feedback (Ping-Pong crosses over)
            float fl = c_.stereo == kPingPong ? wr : wl;
            float fr = c_.stereo == kPingPong ? wl : wr;
            if (c_.fxPos == kFxLoop) { fl = fx_[0].process(fl); fr = fx_[1].process(fr); }
            fl = dc_[0].process(damping_[0].process(lowCut_[0].process(fl * fb, SVF::Mode::Highpass), SVF::Mode::Lowpass));
            fr = dc_[1].process(damping_[1].process(lowCut_[1].process(fr * fb, SVF::Mode::Highpass), SVF::Mode::Lowpass));
            fl = flushDenormal(fl); fr = flushDenormal(fr);
            const float s = phase_ == kFrozen ? 0.0f : send;
            ring_[0].write(kneeLimit(inL * s + fl));
            ring_[1].write(kneeLimit(inR * s + fr));
            dl = wl; dr = wr;
            if (c_.fxPos == kFxOut) { dl = fx_[0].process(dl); dr = fx_[1].process(dr); }
        }

        // ---- loop path --------------------------------------------------------------
        float ll = 0.0f, lr = 0.0f;
        if (loopMix_ > 0.0f || phase_ == kFrozen) loopFrame(dryL, dryR, inL, inR, ll, lr);

        // ---- crossfade between the paths --------------------------------------------
        const float wantDelay = phase_ == kRunning ? 1.0f : 0.0f;
        const float wantLoop = phase_ == kFrozen ? 1.0f : 0.0f;
        delayMix_ = approach(delayMix_, wantDelay, pathFade_);
        loopMix_ = approach(loopMix_, wantLoop, pathFade_);
        wetL = dl * (phase_ == kRecording ? 0.0f : delayMix_) + ll * loopMix_;
        wetR = dr * (phase_ == kRecording ? 0.0f : delayMix_) + lr * loopMix_;

        // Ping-Pong width (Spread)
        if (c_.stereo == kPingPong)
        {
            const float w = spreadNow_;
            const float a = 0.5f + 0.5f * w, b = 0.5f - 0.5f * w;
            const float l = wetL * a + wetR * b, r = wetR * a + wetL * b;
            wetL = l; wetR = r;
        }
    }

    // The frozen piece, played with Length, Position and Speed; Throw overdubs into it.
    void loopFrame(float dryL, float dryR, float inL, float inR, float& outL, float& outR)
    {
        (void)dryL; (void)dryR;
        if (loopLen_ <= 0) return;
        if (waitFrames_ > 0) { --waitFrames_; return; }
        int winLen = loopLen_ >> c_.lengthDiv;
        if (winLen < 32) winLen = 32;
        if (winLen > loopLen_) winLen = loopLen_;
        const int winStart = (int)(c_.position * (float)(loopLen_ - winLen) + 0.5f);
        if (ph_ >= (float)winLen) ph_ = std::fmod(ph_, (float)winLen);
        if (ph_ < 0.0f) ph_ += (float)winLen;

        const float speed = c_.speed;
        const float base = (float)(loopStart_ + winStart);
        const float seam = std::fmin(0.003f * sr_, (float)winLen * 0.25f);
        MachineParams p = c_.machine; p.machine = machine_; p.sr = sr_;
        const float mod = machineModLoop(p);

        float y[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const Ring& r = ring_[ch];
            float v = r.readAbs(base + ph_ + mod);
            if (speed >= 0.0f && ph_ > (float)winLen - seam)
            {
                const float t = ((float)winLen - ph_) / seam;
                v = v * t + r.readAbs(base + ph_ - (float)winLen + mod) * (1.0f - t);
            }
            else if (speed < 0.0f && ph_ < seam)
            {
                const float t = ph_ / seam;
                v = v * t + r.readAbs(base + ph_ + (float)winLen + mod) * (1.0f - t);
            }
            y[ch] = v;
        }

        const float fbF = std::fmin(1.0f, feedback_.value());
        const bool writeBack = c_.fxPos == kFxLoop && std::fabs(std::fabs(speed) - 1.0f) < 1e-3f;
        const int idx = (int)(base + ph_);
        const float still = std::fmin(1.0f, std::fabs(speed) * 8.0f);
        for (int ch = 0; ch < 2; ++ch)
        {
            float v = y[ch];
            if (writeBack)
            {
                v = loopFx_[ch].process(v);
                ring_[ch].ref(idx) = kneeLimit(v * fbF);
            }
            else
            {
                v = loopFx_[ch].process(v * loopGain_);
            }
            if (c_.throwOn)
            {
                const float add = ch == 0 ? inL : (c_.stereo == kPingPong ? inL : inR);
                ring_[ch].ref(idx) = kneeLimit(ring_[ch].at(idx) + add);
            }
            MachineParams pc = p;
            v = machineColour(loopSt_[ch], pc, v, (float)loopLen_);
            v = loopDa_[ch].process(loopLc_[ch].process(v, SVF::Mode::Highpass), SVF::Mode::Lowpass);
            y[ch] = v * still;
        }
        outL = y[0]; outR = y[1];

        ph_ += speed;
        if (ph_ >= (float)winLen || ph_ < 0.0f)
        {
            if (!writeBack && fbF < 1.0f) loopGain_ *= fbF;
            if (ph_ >= (float)winLen) ph_ -= (float)winLen; else ph_ += (float)winLen;
        }
    }

    float machineModLoop(const MachineParams& p)
    {
        return machineMod(loopSt_[0], p, (float)loopLen_);
    }

    void enterFreeze(bool captured)
    {
        if (!captured)
        {
            loopLen_ = (int)(st_[machine_][0].currentDelay(machine_) + 0.5f);
            if (loopLen_ < 32) loopLen_ = 32;
            loopStart_ = ring_[0].head() - loopLen_;
            waitFrames_ = 0;
        }
        ph_ = 0.0f;
        loopGain_ = 1.0f;
        phase_ = kFrozen;
        for (int c = 0; c < 2; ++c) loopSt_[c].reset((float)loopLen_);
    }

    void exitFreeze()
    {
        phase_ = kRunning;
        armed_ = false;
        const float d = (float)loopLen_;
        for (int c = 0; c < 2; ++c) st_[machine_][c].reset(d < 2.0f ? 2.0f : d);
    }

    void finishCapture()
    {
        loopLen_ = recLen_;
        loopStart_ = recStart_;
        // start on the next multiple of the loop length in the song, if the MPC plays
        waitFrames_ = 0;
        if (c_.sync && c_.playing && c_.ppqValid && c_.bpm > 1.0)
        {
            const double beatsPerFrame = c_.bpm / 60.0 / (double)sr_;
            const double loopBeats = (double)loopLen_ * beatsPerFrame;
            const double now = c_.ppq + (double)chunkFrame_ * beatsPerFrame;
            if (loopBeats > 1e-6)
            {
                const double next = std::ceil(now / loopBeats - 1e-9) * loopBeats;
                waitFrames_ = (int)((next - now) / beatsPerFrame + 0.5);
            }
        }
        enterFreeze(true);
        freezeRequest_ = true;
        freezeReported_ = false;
    }

    static float approach(float v, float target, float step)
    {
        if (v < target) return std::fmin(target, v + step);
        if (v > target) return std::fmax(target, v - step);
        return v;
    }

    float sr_ = 44100.0f;
    Controls c_;
    Ring ring_[2];
    MachineState st_[kNumMachines][2];
    MachineState loopSt_[2];
    LoopFx fx_[2], loopFx_[2];
    SVF lowCut_[2], damping_[2], loopLc_[2], loopDa_[2];
    DCBlocker dc_[2];
    float fbOut_[2] = {};

    Smoother feedback_, mix_, send_, ret_, spread_, lowCutHz_, dampHz_;
    float spreadNow_ = 0.5f;
    int machine_ = kTape, prevMachine_ = kTape;
    float machineX_ = 1.0f, machineFade_ = 0.0005f, pathFade_ = 0.002f;
    float delayMix_ = 1.0f, loopMix_ = 0.0f;
    float duckEnv_ = 0.0f;
    int ctrlCount_ = 0;

    Phase phase_ = kRunning;
    bool armed_ = false, freezeRequest_ = false, freezeReported_ = false;
    int recLen_ = 0, recCount_ = 0, recStart_ = 0;
    int loopStart_ = 0, loopLen_ = 0, waitFrames_ = 0;
    float ph_ = 0.0f, loopGain_ = 1.0f;
    int chunkFrame_ = 0;
};

} // namespace echoline

#endif // ECHOLINE_ECHO_ENGINE_H
