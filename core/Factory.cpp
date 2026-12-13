/* SPDX-License-Identifier: MPL-2.0 */
/* The empty project and the factory projects: each shows a side of T0X1C (polymeter, harmonize, accumulators,
 * ratchets, STOCH, conditions, FLOW). */
#include "Engine.h"
#include "Gen.h"
#include "Theory.h"

namespace tx
{
static const uint8_t kDrumNotes[kLanes] = {36, 38, 39, 42, 46, 45, 37, 56};

/* (in place, field by field: a Project is about a megabyte, too big for a temporary on a plugin thread's stack) */
static void resetTrack(Track &tr)
{
    tr.name.clear();
    tr.mode = Mode::Mono;
    tr.channel = 1;
    tr.rate = 2;
    tr.dir = Dir::Forward;
    tr.swing = 50;
    tr.human = 0;
    tr.transpose = 0;
    tr.octave = 0;
    tr.gateScale = 100;
    tr.velScale = 100;
    tr.follow = -1;
    tr.keys = false;
    tr.mute = tr.solo = false;
    tr.flow = Flow::Ratchet2;
    tr.viewBase = 0;
    tr.pattern = 0;
    tr.voice = 0;
    tr.device.clear();
    for (auto &m : tr.mods)
        m = ModLane{};
    tr.lfo = Lfo{};
    tr.stoch = Stoch{};
    for (auto &pat : tr.patterns) {
        pat.length = 16;
        for (auto &ln : pat.lanes) {
            ln.mute = false;
            for (auto &st : ln.steps)
                st = Step{};
        }
    }
}

void initProject(Project &p)
{
    p.name = "INIT";
    p.root = 0;
    p.scale = 2;
    p.bpm = 120.0;
    p.seed = 0x70C1C;
    p.sceneQuant = 1;
    for (auto &s : p.scenes)
        s = Scene{};
    ScaleMap sc(p.root, p.scale);
    static const Mode modes[kTracks] = {Mode::Drum, Mode::Mono, Mode::Chord, Mode::Mono, Mode::Poly, Mode::Stoch, Mode::Mono, Mode::Mono};
    static const char *names[kTracks] = {"DRUMS", "BASS", "CHORDS", "LEAD", "KEYS", "STOCH", "TRACK 7", "TRACK 8"};
    for (int t = 0; t < kTracks; t++) {
        Track &tr = p.tracks[(size_t)t];
        resetTrack(tr);
        tr.name = names[t];
        tr.mode = modes[t];
        tr.channel = (uint8_t)(t == 0 ? 10 : t + 1);
        tr.viewBase = (uint8_t)sc.index(t == 1 ? 36 : 48);
        for (auto &pat : tr.patterns)
            for (int l = 0; l < kLanes; l++)
                pat.lanes[(size_t)l].note = kDrumNotes[l];
    }
    p.tracks[1].rate = 2;
    p.tracks[2].rate = 2;
    p.tracks[5].stoch.density = 0;     /* INIT is silent: the STOCH track plays nothing until DENSITY is turned up */
    p.scenes[0].used = true;
    p.scenes[0].pattern.fill(0);
}

int factoryCount() { return 7; }
const char *factoryName(int i)
{
    static const char *n[] = {"INIT", "TOXIC TECHNO", "CHORD FOG", "ACID WASTE", "EUCLID TRIBE", "STOCHASTIC RAIN", "HAZMAT HOUSE"};
    return n[i < 0 || i >= factoryCount() ? 0 : i];
}

static Step &st(Project &p, int t, int i, int lane = 0) { return p.tracks[(size_t)t].pat().lanes[(size_t)lane].steps[(size_t)i]; }
static void note(Project &p, int t, int i, int n, int vel = 100, int gate = 50)
{
    Step &s = st(p, t, i);
    s.on = true;
    s.n = 1;
    s.note[0] = (uint8_t)n;
    s.vel = (uint8_t)vel;
    s.gate = (uint16_t)gate;
}
static void hit(Project &p, int t, int lane, int i, int vel = 100)
{
    Step &s = st(p, t, i, lane);
    s.on = true;
    s.vel = (uint8_t)vel;
    s.gate = 25;
}

void factoryProject(int which, Project &p)
{
    initProject(p);
    p.name = factoryName(which);
    if (which <= 0)
        return;
    p.tracks[5].stoch.density = Stoch{}.density;   /* the factory songs keep the STOCH track playing */
    ScaleMap sc;
    switch (which) {
    case 1: { /* TOXIC TECHNO: drums, a rolling bass with an accumulator, chord stabs, a STOCH lead harmonized to them */
        gen::setKey(p, 9, 2);
        p.bpm = 132;
        sc = ScaleMap(p.root, p.scale);
        gen::randomDrums(p, 0, 0, 7);
        p.tracks[1].pat().length = 16;
        for (int i = 0; i < 16; i++)
            if (i % 4 != 0)
                note(p, 1, i, 45 + (i % 4 == 3 ? 12 : 0), i % 4 == 2 ? 115 : 90, 40);
        st(p, 1, 7).accum = 2;
        st(p, 1, 7).accumRange = 7;
        st(p, 1, 14).ratchet = 2;
        st(p, 1, 15).cond = Cond::R2_2;
        p.tracks[2].rate = 2;
        p.tracks[2].pat().length = 32;
        for (int i : {2, 10, 18, 26}) {
            note(p, 2, i, i < 16 ? 57 : 53, 95, 60);
            st(p, 2, i).chord = ChordType::Auto4;
            st(p, 2, i).spread = 1;
        }
        st(p, 2, 26).note[0] = 55;
        st(p, 2, 13).on = true;
        st(p, 2, 13).n = 1;
        st(p, 2, 13).note[0] = 57;
        st(p, 2, 13).chord = ChordType::Auto3;
        st(p, 2, 13).prob = 40;
        p.tracks[5].follow = 2;
        p.tracks[5].rate = 2;
        p.tracks[5].pat().length = 12;   /* (against the 16 of the rest: polymeter) */
        p.tracks[5].stoch.density = 45;
        p.tracks[5].stoch.change = 15;
        p.tracks[5].viewBase = (uint8_t)sc.index(69);
        p.tracks[5].mods[0].cc = 74;
        p.tracks[1].lfo = {0, 6, 70, 64, 74};
        p.tracks[3].mute = true;
        p.tracks[4].mute = true;
        break;
    }
    case 2: { /* CHORD FOG: a slow progression, keys and a bass that follow it, STOCH sparkles */
        gen::setKey(p, 2, 3);
        p.bpm = 92;
        sc = ScaleMap(p.root, p.scale);
        p.tracks[2].rate = 2;
        gen::chordProgression(p, 2, 0, 3);
        for (int i = 0; i < 64; i += 16) {
            st(p, 2, i).strum = 35;
            st(p, 2, i).chord = ChordType::Auto5;
        }
        p.tracks[1].rate = 5;
        p.tracks[1].follow = 2;
        p.tracks[1].pat().length = 8;
        for (int i = 0; i < 8; i++)
            if (i != 3 && i != 7)
                note(p, 1, i, 38, 100, i == 6 ? 180 : 70);
        p.tracks[4].rate = 2;
        p.tracks[4].follow = 2;
        p.tracks[4].pat().length = 10;
        for (int i : {0, 3, 6, 8}) {
            note(p, 4, i, 62 + (i % 3) * 3, 80, 90);
            st(p, 4, i).prob = i == 0 ? 100 : 70;
        }
        p.tracks[5].follow = 2;
        p.tracks[5].rate = 2;
        p.tracks[5].stoch.density = 25;
        p.tracks[5].stoch.change = 40;
        p.tracks[5].stoch.octaves = 2;
        p.tracks[5].viewBase = (uint8_t)sc.index(74);
        for (int i = 0; i < 16; i++) {
            Step &s = st(p, 5, i);
            s.ratchet = (i % 7 == 3) ? 3 : 1;
            s.ramp = -60;
        }
        p.tracks[0].mute = true;
        p.tracks[3].mute = true;
        break;
    }
    case 3: { /* ACID WASTE: a 303 line with ties, accents, accumulator and the cutoff on a mod lane */
        gen::setKey(p, 4, 4);
        p.bpm = 128;
        gen::randomDrums(p, 0, 1, 21);
        const int line[16] = {40, 40, 52, 40, 43, 40, 41, 52, 40, 47, 40, 52, 43, 41, 40, 38};
        const int cut[16] = {40, 52, 90, 45, 70, 50, 60, 100, 42, 80, 48, 110, 64, 58, 50, 75};
        for (int i = 0; i < 16; i++) {
            if (i == 3 || i == 10)
                continue;
            note(p, 1, i, line[i], (i % 4 == 2 || i == 7) ? 125 : 85, (i == 5 || i == 12) ? 130 : 45);
            st(p, 1, i).mod[0] = (int8_t)cut[i];
        }
        st(p, 1, 9).accum = 1;
        st(p, 1, 9).accumRange = 5;
        st(p, 1, 15).ratchet = 2;
        st(p, 1, 15).cond = Cond::R4_4;
        p.tracks[1].mods[0].cc = 74;
        p.tracks[1].lfo = {1, 7, 40, 64, 71};
        p.tracks[1].flow = Flow::Stutter;
        for (int t : {2, 3, 4, 5})
            p.tracks[(size_t)t].mute = true;
        break;
    }
    case 4: { /* EUCLID TRIBE: drum lanes as Euclid rhythms of different lengths (polymeter), a bass in 7 */
        gen::setKey(p, 7, 11);
        p.bpm = 118;
        sc = ScaleMap(p.root, p.scale);
        Pattern &d = p.tracks[0].pat();
        d.length = 16;
        auto lane = [&](int l, int k, int n, int rot, int vel) {
            auto e = gen::euclid(k, n, rot);
            for (int i = 0; i < 16; i++)
                if (e[(size_t)(i % n)])
                    hit(p, 0, l, i, vel);
        };
        lane(0, 4, 16, 0, 120);
        lane(6, 5, 16, 2, 90);
        lane(3, 7, 16, 0, 75);
        lane(5, 3, 8, 1, 95);
        lane(7, 5, 12, 0, 85);
        st(p, 0, 15, 3).ratchet = 3;
        st(p, 0, 15, 3).cond = Cond::Fill;
        p.tracks[0].human = 25;
        p.tracks[1].pat().length = 7;
        for (int i : {0, 2, 3, 5})
            note(p, 1, i, sc.note(sc.index(31) + (i == 3 ? 2 : i == 5 ? 4 : 0)), 100, 60);
        p.tracks[3].pat().length = 5;
        p.tracks[3].rate = 5;
        note(p, 3, 0, 67, 90, 80);
        note(p, 3, 2, 74, 80, 60);
        st(p, 3, 2).accum = 1;
        st(p, 3, 2).accumRange = 4;
        st(p, 3, 4).on = true;
        st(p, 3, 4).n = 1;
        st(p, 3, 4).note[0] = 70;
        st(p, 3, 4).prob = 50;
        for (int t : {2, 4, 5})
            p.tracks[(size_t)t].mute = true;
        break;
    }
    case 5: { /* STOCHASTIC RAIN: three STOCH tracks at different rates, held together by the scale */
        gen::setKey(p, 0, 10);
        p.bpm = 100;
        sc = ScaleMap(p.root, p.scale);
        for (int t : {3, 5, 6}) {
            Track &tr = p.tracks[(size_t)t];
            tr.mode = Mode::Stoch;
            tr.stoch.change = t == 3 ? 10 : t == 5 ? 35 : 70;
            tr.stoch.density = t == 3 ? 50 : t == 5 ? 30 : 20;
            tr.rate = t == 3 ? 5 : t == 5 ? 2 : 3;
            tr.pat().length = t == 3 ? 8 : t == 5 ? 13 : 9;
            tr.stoch.octaves = t == 6 ? 2 : 1;
            tr.viewBase = (uint8_t)sc.index(t == 3 ? 48 : t == 5 ? 60 : 72);
        }
        p.tracks[3].name = "STOCH LOW";
        p.tracks[6].name = "STOCH HIGH";
        p.tracks[2].rate = 2;
        gen::chordProgression(p, 2, 2, 5);
        for (int t : {0, 1, 4, 7})
            p.tracks[(size_t)t].mute = true;
        break;
    }
    case 6: { /* HAZMAT HOUSE: house drums, an offbeat bass, organ stabs; scenes 1-3 build it up */
        gen::setKey(p, 5, 2);
        p.bpm = 124;
        gen::randomDrums(p, 0, 1, 33);
        for (int i = 0; i < 16; i++)
            if (i % 4 == 2)
                note(p, 1, i, 41, 110, 45);
        st(p, 1, 14).note[0] = 44;
        p.tracks[2].pat().length = 16;
        for (int i : {3, 6, 11}) {
            note(p, 2, i, 65, 100, 30);
            st(p, 2, i).chord = ChordType::Min7;
        }
        st(p, 2, 11).prob = 60;
        p.tracks[4].follow = 2;
        /* pattern 2 of the drums: the same with more hats; pattern 2 of the bass: walking */
        p.tracks[0].patterns[1] = p.tracks[0].patterns[0];
        for (int i = 1; i < 16; i += 2) {
            Step &s = p.tracks[0].patterns[1].lanes[3].steps[(size_t)i];
            s.on = true;
            s.vel = 70;
            s.gate = 25;
            s.prob = 100;
        }
        p.tracks[1].patterns[1] = p.tracks[1].patterns[0];
        for (int i : {6, 10})
            p.tracks[1].patterns[1].lanes[0].steps[(size_t)i] = p.tracks[1].patterns[0].lanes[0].steps[2];
        p.tracks[1].patterns[1].lanes[0].steps[10].note[0] = 48;
        p.scenes[0].pattern = {{0, 0, 0, 0, 0, 0, 0, 0}};
        p.scenes[1].used = true;
        p.scenes[1].pattern = {{1, 0, 0, 0, 0, 0, 0, 0}};
        p.scenes[2].used = true;
        p.scenes[2].pattern = {{1, 1, 0, 0, 0, 0, 0, 0}};
        for (int t : {3, 5})
            p.tracks[(size_t)t].mute = true;
        break;
    }
    default: break;
    }
}
} // namespace tx
