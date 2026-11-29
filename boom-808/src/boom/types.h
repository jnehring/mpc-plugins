// Boom 808 - the twelve Types.
//
// A Type is a finished sound. It fixes the character (oscillator mix, drive curve, how hard
// the pitch sweep hits, click colour) and it carries start values for seven knobs. Choosing a
// Type loads those values; after that the knobs are free (spec/concept-note.md, "Die 12 Types").
//
// Order is permanent (projects store the index) and runs from clean to dirty so that turning
// the Type Q-Link moves in one direction.

#ifndef BOOM808_TYPES_H
#define BOOM808_TYPES_H

namespace boom {

enum class Curve { Soft, Tape, Tube, TubeAsym, Fuzz, HardClip, Fold, Crush };
enum class Wave2 { Triangle, Square, Saw };

// Start values loaded by a Type change, in plain parameter units.
struct Preset
{
    float drive;     // %
    float toneHz;    // Hz
    float punch;     // %
    float click;     // %
    float decayS;    // s; kDecayHold (12) = Hold
    float glideMs;   // ms
    float sub;       // %
};

struct Type
{
    const char* name;
    Curve curve;
    float h2;          // level of the second harmonic (sine at twice the pitch)
    Wave2 wave2;       // second oscillator
    float mix2;        // its level
    float detune2;     // its detune in cents (Reese)
    float punchScale;  // how far and how fast the pitch sweep goes
    float clickHz;     // colour of the click transient
    Preset preset;
};

constexpr float kDecayHold = 12.0f;   // top of the Decay range; >= kDecayHoldFrom reads "Hold"
constexpr float kDecayHoldFrom = 10.0f;

constexpr int kNumTypes = 12;
constexpr int kDefaultType = 6;       // Dirty

//                name       curve             h2     wave2           mix2   det    pScale click   drive  tone   punch click decay       glide sub
constexpr Type kTypes[kNumTypes] = {
    {"Clean",   Curve::Soft,     0.00f, Wave2::Triangle, 0.00f,  0.0f, 0.6f, 1800.f, { 0.f, 2000.f, 25.f,  5.f, kDecayHold,  80.f, 60.f}},
    {"Deep",    Curve::Tape,     0.00f, Wave2::Triangle, 0.18f,  0.0f, 0.7f, 1500.f, {15.f, 1500.f, 30.f, 10.f, kDecayHold, 120.f, 70.f}},
    {"Reese",   Curve::Tape,     0.00f, Wave2::Saw,      0.45f, 14.0f, 0.7f, 1500.f, {25.f, 2500.f, 20.f, 10.f, kDecayHold, 120.f, 60.f}},
    {"Punch",   Curve::Tube,     0.00f, Wave2::Triangle, 0.05f,  0.0f, 1.5f, 2500.f, {30.f, 4000.f, 70.f, 30.f, 0.8f,        60.f, 50.f}},
    {"Knock",   Curve::TubeAsym, 0.12f, Wave2::Triangle, 0.10f,  0.0f, 1.1f, 3500.f, {45.f, 5000.f, 55.f, 60.f, 0.5f,        40.f, 40.f}},
    {"Pluck",   Curve::Tape,     0.15f, Wave2::Triangle, 0.10f,  0.0f, 1.3f, 3000.f, {20.f, 5000.f, 60.f, 40.f, 0.25f,       30.f, 40.f}},
    {"Dirty",   Curve::Tape,     0.25f, Wave2::Triangle, 0.00f,  0.0f, 1.0f, 2200.f, {35.f, 4000.f, 40.f, 20.f, kDecayHold,  80.f, 50.f}},
    {"Square",  Curve::Tube,     0.00f, Wave2::Square,   0.45f,  0.0f, 1.0f, 2000.f, {30.f, 3000.f, 35.f, 15.f, kDecayHold,  80.f, 50.f}},
    {"Drill",   Curve::HardClip, 0.15f, Wave2::Triangle, 0.00f,  0.0f, 1.2f, 4500.f, {55.f, 8000.f, 50.f, 45.f, kDecayHold, 150.f, 45.f}},
    {"Fuzz",    Curve::Fuzz,     0.20f, Wave2::Triangle, 0.10f,  0.0f, 1.0f, 2200.f, {70.f, 6000.f, 40.f, 20.f, kDecayHold,  80.f, 55.f}},
    {"Growl",   Curve::Fold,     0.10f, Wave2::Triangle, 0.12f,  0.0f, 0.9f, 2000.f, {60.f, 3000.f, 35.f, 15.f, kDecayHold,  90.f, 50.f}},
    {"Crushed", Curve::Crush,    0.20f, Wave2::Triangle, 0.00f,  0.0f, 1.0f, 2500.f, {50.f, 7000.f, 40.f, 25.f, kDecayHold,  70.f, 50.f}},
};

} // namespace boom

#endif // BOOM808_TYPES_H
