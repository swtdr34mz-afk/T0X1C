/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* T0X1C - the data: a project of eight sequencers ("tracks"), each with eight patterns, each pattern with up to eight
 * lanes of up to 64 steps (the melodic modes use lane 0, DRUM uses all eight). Plain C++, no JUCE: the engine, the
 * generators and the tests use it as it is. */
#include <array>
#include <cstdint>
#include <string>

namespace tx
{
constexpr int kTracks = 8;
constexpr int kPatterns = 8;
constexpr int kLanes = 8;
constexpr int kSteps = 64;
constexpr int kScenes = 8;
constexpr int kModLanes = 4;
constexpr int kPolyNotes = 6;

enum class Mode : uint8_t { Mono, Poly, Chord, Drum, Stoch, Count };
inline const char *modeName(Mode m)
{
    static const char *n[] = {"MONO", "POLY", "CHORD", "DRUM", "STOCH"};
    return n[(int)m < (int)Mode::Count ? (int)m : 0];
}

/* when a step plays (besides its probability) */
enum class Cond : uint8_t {
    Always, Fill, NotFill, First, NotFirst, Pre, NotPre,
    /* A:B - plays on cycle A of every B (1:2 ... 8:8) */
    R1_2, R2_2, R1_3, R2_3, R3_3, R1_4, R2_4, R3_4, R4_4, R1_8, R2_8, R3_8, R4_8, R5_8, R6_8, R7_8, R8_8, Count
};
inline const char *condName(Cond c)
{
    static const char *n[] = {"ALWAYS", "FILL", "!FILL", "FIRST", "!FIRST", "PRE", "!PRE", "1:2", "2:2", "1:3", "2:3",
                              "3:3", "1:4", "2:4", "3:4", "4:4", "1:8", "2:8", "3:8", "4:8", "5:8", "6:8", "7:8", "8:8"};
    return n[(int)c < (int)Cond::Count ? (int)c : 0];
}

/* the step's chord (CHORD mode): AUTO stacks thirds of the scale (smart chords: always in key) */
enum class ChordType : uint8_t { Auto3, Auto4, Auto5, Maj, Min, Dim, Aug, Sus2, Sus4, Dom7, Maj7, Min7, Min9, Add9, Power, Count };
inline const char *chordName(ChordType c)
{
    static const char *n[] = {"TRIAD", "7TH", "9TH", "MAJ", "MIN", "DIM", "AUG", "SUS2", "SUS4", "7", "MAJ7", "MIN7", "MIN9", "ADD9", "POWER"};
    return n[(int)c < (int)ChordType::Count ? (int)c : 0];
}

/* how the playhead walks */
enum class Dir : uint8_t { Forward, Backward, PingPong, Random, Count };
inline const char *dirName(Dir d)
{
    static const char *n[] = {"FWD", "BWD", "PING", "RND"};
    return n[(int)d < (int)Dir::Count ? (int)d : 0];
}

/* what FLOW (the performance layer, held or latched) does to a track */
enum class Flow : uint8_t { Off, Ratchet2, Ratchet3, Ratchet4, Reverse, OctUp, OctDown, Half, Double, Stutter, Random, Mute, Count };
inline const char *flowName(Flow f)
{
    static const char *n[] = {"OFF", "RATCH x2", "RATCH x3", "RATCH x4", "REVERSE", "OCT +", "OCT -", "HALF", "DOUBLE", "STUTTER", "RANDOM", "MUTE"};
    return n[(int)f < (int)Flow::Count ? (int)f : 0];
}

/* step rates: steps per quarter note, as a fraction */
constexpr int kRates = 12;
inline double rateBeats(int r)   /* one step's length in quarter notes */
{
    static const double b[kRates] = {1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1.0, 2.0, 4.0, 8.0};
    return b[r < 0 ? 0 : (r >= kRates ? kRates - 1 : r)];
}
inline const char *rateName(int r)
{
    static const char *n[kRates] = {"1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2", "1 BAR", "2 BARS"};
    return n[r < 0 ? 0 : (r >= kRates ? kRates - 1 : r)];
}

struct Step {
    bool on = false;
    uint8_t n = 0;                     /* notes used (MONO: 0/1, POLY: up to 6; CHORD: the root in note[0]) */
    std::array<uint8_t, kPolyNotes> note{{60, 60, 60, 60, 60, 60}};
    uint8_t vel = 100;                 /* 1..127 */
    uint16_t gate = 50;                /* % of a step, 5..1600 (over 100: tied across the next steps) */
    uint8_t prob = 100;                /* 0..100 */
    Cond cond = Cond::Always;
    uint8_t ratchet = 1;               /* 1..8 hits in the step */
    int8_t ramp = 0;                   /* -100..100: the hits' velocity falls or rises */
    int8_t accel = 0;                  /* -100..100: the hits speed up or slow down (bouncing) */
    int8_t accum = 0;                  /* -12..12 semitones (scale degrees in a scale) added every cycle */
    uint8_t accumRange = 12;           /* the accumulator wraps after this many (1..36) */
    int8_t micro = 0;                  /* -50..50 % of a step: early or late */
    ChordType chord = ChordType::Auto3;
    uint8_t inversion = 0;             /* 0..3 */
    uint8_t spread = 0;                /* 0..2: close, open, wide */
    uint8_t strum = 0;                 /* 0..100: the notes of a chord one after another (up to a step) */
    std::array<int8_t, kModLanes> mod{{-1, -1, -1, -1}};   /* -1: nothing sent at this step */
};

/* (the big ones get their constructors in Model.cpp, out of line, and their arrays without "{}": value-initialising
 * nested arrays of these in a header made GCC 11 take forever in every file that includes it) */
struct Lane {
    Lane();
    uint8_t note = 36;                 /* DRUM: the lane's note */
    bool mute = false;
    std::array<Step, kSteps> steps;
};

struct Pattern {
    Pattern();
    uint8_t length = 16;               /* 1..64 */
    std::array<Lane, kLanes> lanes;
};

struct ModLane {
    uint8_t cc = 0;                    /* 0 off, 1..127 the CC (128: pitch bend, 129: aftertouch) */
};

struct Lfo {
    uint8_t shape = 0;                 /* sine, triangle, saw up, saw down, square, random (sample & hold) */
    uint8_t rate = 4;                  /* 0..9: 1/16, 1/8, 1/4, 1/2, 1 bar, 2, 4, 8, 16, 32 bars */
    uint8_t depth = 0;                 /* 0..127 */
    uint8_t center = 64;
    uint8_t cc = 0;                    /* 0: off */
};
inline double lfoBeats(int r)
{
    static const double b[] = {0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 128};
    return b[r < 0 ? 0 : (r > 9 ? 9 : r)];
}
inline const char *lfoRateName(int r)
{
    static const char *n[] = {"1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS", "32 BARS"};
    return n[r < 0 ? 0 : (r > 9 ? 9 : r)];
}
inline const char *lfoShapeName(int s)
{
    static const char *n[] = {"SINE", "TRI", "SAW UP", "SAW DN", "SQUARE", "S&H"};
    return n[s < 0 ? 0 : (s > 5 ? 5 : s)];
}

/* STOCH mode: which scale degrees come how often, how many steps play, how much changes every cycle */
struct Stoch {
    std::array<uint8_t, 12> weight{{8, 2, 5, 2, 6, 3, 1, 4, 2, 3, 1, 1}};   /* per scale degree (row), 0..8 */
    uint8_t density = 60;              /* % of steps that play */
    uint8_t change = 30;               /* % of steps that change every cycle (0: locked loop, 100: always new) */
    uint8_t octaves = 1;               /* 1..3 */
    uint8_t velVar = 20;               /* % velocity variation */
    uint8_t gateVar = 20;
};

struct Track {
    Track();
    std::string name;
    Mode mode = Mode::Mono;
    uint8_t channel = 1;               /* 1..16 */
    uint8_t rate = 2;                  /* 1/16 */
    Dir dir = Dir::Forward;
    uint8_t swing = 50;                /* 50..75 % */
    uint8_t human = 0;                 /* 0..100 humanize (timing and velocity) */
    int8_t transpose = 0;              /* -24..24 semitones */
    int8_t octave = 0;                 /* -3..3 */
    uint8_t gateScale = 100;           /* 10..200 % */
    uint8_t velScale = 100;            /* 10..200 % */
    int8_t follow = -1;                /* harmonize: -1 off, else the chord track it follows (0..7) */
    bool keys = false;                 /* transposed by the keys played into T0X1C */
    bool mute = false, solo = false;
    Flow flow = Flow::Ratchet2;
    uint8_t viewBase = 0;              /* the grid's lowest row: scale index (melodic modes) */
    uint8_t pattern = 0;               /* the pattern playing */
    uint8_t voice = 0;                 /* preview sound: 0 auto (by mode), 1 pluck, 2 pad, 3 bass, 4 drums */
    std::string device;                /* BR41NROD device it plays (port name), empty: none */
    std::array<ModLane, kModLanes> mods{};
    Lfo lfo{};
    Stoch stoch{};
    std::array<Pattern, kPatterns> patterns;
    Pattern &pat() { return patterns[pattern % kPatterns]; }
    const Pattern &pat() const { return patterns[pattern % kPatterns]; }
};

/* a scene: the pattern of every track (-1: leaves it as it is) */
struct Scene {
    std::array<int8_t, kTracks> pattern{{-1, -1, -1, -1, -1, -1, -1, -1}};
    bool used = false;
};

constexpr int kScales = 16;
inline const char *scaleName(int s)
{
    static const char *n[kScales] = {"CHROMATIC", "MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYDIAN", "LOCRIAN",
                                     "HARM MINOR", "MEL MINOR", "MAJ PENTA", "MIN PENTA", "BLUES", "WHOLE TONE", "HIRAJOSHI", "PHRYG DOM"};
    return n[s < 0 ? 0 : (s >= kScales ? kScales - 1 : s)];
}
/* the scale's semitones; returns how many */
inline int scaleNotes(int s, int *out)
{
    static const int sz[kScales] = {12, 7, 7, 7, 7, 7, 7, 7, 7, 7, 5, 5, 6, 6, 5, 7};
    static const int iv[kScales][12] = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10},
                                        {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10},
                                        {0, 1, 3, 5, 6, 8, 10}, {0, 2, 3, 5, 7, 8, 11}, {0, 2, 3, 5, 7, 9, 11}, {0, 2, 4, 7, 9},
                                        {0, 3, 5, 7, 10}, {0, 3, 5, 6, 7, 10}, {0, 2, 4, 6, 8, 10}, {0, 2, 3, 7, 8}, {0, 1, 4, 5, 7, 8, 10}};
    s = s < 0 ? 0 : (s >= kScales ? kScales - 1 : s);
    for (int i = 0; i < sz[s]; i++)
        out[i] = iv[s][i];
    return sz[s];
}

struct Project {
    Project();
    std::string name = "INIT";
    uint8_t root = 0;                  /* 0 = C */
    uint8_t scale = 2;                 /* minor */
    double bpm = 120.0;                /* the standalone's tempo (in a DAW: the host's) */
    uint32_t seed = 0x70C1C;           /* the randomness: the same seed plays the same "random" */
    uint8_t sceneQuant = 1;            /* scene and pattern changes: 0 at once, 1 next bar, 2 end of pattern */
    std::array<Track, kTracks> tracks;
    std::array<Scene, kScenes> scenes{};
};

/* the note name, "C3" = 60 (the Yamaha / Cubase convention) */
inline std::string noteName(int n)
{
    static const char *nm[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (n < 0 || n > 127)
        return "--";
    return std::string(nm[n % 12]) + std::to_string(n / 12 - 2);
}

void initProject(Project &p);          /* (Factory.cpp) the empty project: 8 tracks with names and channels */
} // namespace tx
