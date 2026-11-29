/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* T0X1C - the engine: turns the project into MIDI events for a span of the song (in quarter notes, "ppq"). Every step's
 * place follows from the song position alone (polymeter, swing, accumulators, the "random" of probability and STOCH:
 * all hashed from the seed and the position), so jumping around in the DAW plays what it played before, and a bounce
 * is exactly what you heard. Only the hanging notes and pending pattern changes are state. */
#include "Model.h"
#include "Theory.h"
#include <vector>

namespace tx
{
struct Event {
    enum Type : uint8_t { NoteOn, NoteOff, CC, PitchBend, Pressure };
    double ppq = 0;
    Type type = NoteOn;
    uint8_t ch = 1;        /* 1..16 */
    uint8_t a = 0, b = 0;  /* note and velocity, or CC number and value */
    int16_t bend = 0;      /* -8192..8191 */
    uint8_t track = 0, lane = 0;
};

inline uint32_t hash32(uint32_t a, uint32_t b, uint32_t c = 0, uint32_t d = 0)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du ^ (d + 0x27D4EB2Fu) * 0x9E3779B9u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}
inline double hashUnit(uint32_t a, uint32_t b, uint32_t c = 0, uint32_t d = 0) { return (hash32(a, b, c, d) >> 8) * (1.0 / 16777216.0); }

class Engine
{
public:
    Engine() { hanging.reserve(512); }
    Project p;
    double beatsPerBar = 4.0;
    bool fill = false;            /* FILL held */
    bool flow = false;            /* FLOW held or latched */
    int keyShift = 0;             /* the keys played into T0X1C (for tracks with KEYS on) */

    void requestPattern(int track, int pattern);   /* switches at the project's quantization */
    void requestScene(int scene);
    int pendingPattern(int track) const { return pending[(size_t)track]; }
    int pendingScene() const { return sceneQ; }
    int currentScene() const { return scene; }

    /* the events of [from, to), in time order */
    void render(double from, double to, std::vector<Event> &out);
    /* every hanging note off (stop, a jump in the song) */
    void allOff(double at, std::vector<Event> &out);
    /* a track's pattern starts again from here (pattern changes do this by themselves) */
    void restart(int track, double at) { anchor[(size_t)track] = at; }
    void resetAnchors() { anchor.fill(0.0); }
    double anchorOf(int track) const { return anchor[(size_t)track]; }

    /* where a track's playhead is at ppq: the step of its pattern, -1 before it starts */
    int stepAt(int track, double ppq) const;
    /* the pitch classes of the chord a CHORD track plays at ppq (0: none) */
    uint16_t chordMaskAt(int track, double ppq) const;
    /* the notes a step plays (before the probability), for display and the preview */
    int stepNotes(int track, int lane, int idx, long cycle, int *out) const;

    double stepBeats(int track) const;

private:
    struct Hanging {
        double off;
        uint8_t ch, note, track, lane;
    };
    std::vector<Hanging> hanging;
    std::array<double, kTracks> anchor{};
    std::array<int, kTracks> pending{{-1, -1, -1, -1, -1, -1, -1, -1}};
    std::array<bool, kTracks> lastCond{};
    struct Decided {
        long c = -1;
        bool ok = true;
    };
    std::array<std::array<Decided, kLanes>, kTracks> decided{};
    std::array<int, kTracks> lfoLast{{-1, -1, -1, -1, -1, -1, -1, -1}};
    int sceneQ = -1, scene = -1;

    void renderSpan(double from, double to, std::vector<Event> &out);
    void renderTrack(int t, double from, double to, std::vector<Event> &out);
    void renderLfo(int t, double from, double to, std::vector<Event> &out);
    double boundary(double from) const;
    int position(int t, long c, long &cycle) const;
    bool condOk(int t, const Step &s, long cycle, long c, int lane);
    void noteOn(double at, double len, int ch, int note, int vel, int t, int lane, std::vector<Event> &out);
    int stochNote(int t, int idx, long cycle, int &vel, int &gate, bool &plays) const;
    bool audible(int t) const;
};
} // namespace tx
