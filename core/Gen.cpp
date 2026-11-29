/* SPDX-License-Identifier: MPL-2.0 */
#include "Gen.h"
#include "Engine.h"
#include "Theory.h"
#include <algorithm>
#include <cmath>

namespace tx
{
namespace gen
{
std::vector<bool> euclid(int hits, int steps, int rotate)
{
    steps = std::clamp(steps, 1, kSteps);
    hits = std::clamp(hits, 0, steps);
    std::vector<bool> v((size_t)steps, false);
    for (int i = 0; i < steps; i++)
        v[(size_t)i] = ((i * hits) % steps) < hits;   /* (Bresenham: the same spacing as Bjorklund) */
    std::vector<bool> r((size_t)steps);
    for (int i = 0; i < steps; i++)
        r[(size_t)((i + rotate % steps + steps) % steps)] = v[(size_t)i];
    return r;
}

static int laneCount(const Track &t) { return t.mode == Mode::Drum ? kLanes : 1; }

void euclidFill(Project &p, int track, int lane, int hits, int steps, int rotate)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    lane = t.mode == Mode::Drum ? std::clamp(lane, 0, kLanes - 1) : 0;
    auto e = euclid(hits, steps, rotate);
    pat.length = (uint8_t)std::clamp(steps, 1, kSteps);
    ScaleMap sc(p.root, p.scale);
    for (int i = 0; i < kSteps; i++) {
        Step &s = pat.lanes[(size_t)lane].steps[(size_t)i];
        bool on = i < steps && e[(size_t)i];
        if (on && !s.on && t.mode != Mode::Drum && s.n == 0) {
            s.n = 1;
            s.note[0] = (uint8_t)sc.note(t.viewBase);
        }
        s.on = on;
    }
}

void randomMelody(Project &p, int track, int density, int range, uint32_t seed)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    ScaleMap sc(p.root, p.scale);
    range = std::clamp(range, 1, 24);
    int idx = 0;
    for (int i = 0; i < pat.length; i++) {
        Step s;
        s.on = hashUnit(seed, (uint32_t)track, (uint32_t)i, 1) * 100.0 < density || i == 0;
        /* a walk, not white noise: mostly small moves, sometimes a leap */
        double r = hashUnit(seed, (uint32_t)track, (uint32_t)i, 2);
        int move = r < 0.35 ? 0 : r < 0.65 ? 1 : r < 0.85 ? -1 : r < 0.93 ? 2 : -2;
        if (hashUnit(seed, (uint32_t)track, (uint32_t)i, 3) < 0.08)
            move = (hashUnit(seed, (uint32_t)track, (uint32_t)i, 4) < 0.5 ? -1 : 1) * sc.size;
        idx = std::clamp(idx + move, 0, range - 1);
        s.n = 1;
        s.note[0] = (uint8_t)std::clamp(sc.note(t.viewBase + idx), 0, 127);
        s.vel = (uint8_t)(80 + (int)(hashUnit(seed, (uint32_t)track, (uint32_t)i, 5) * 40));
        s.gate = (uint16_t)(hashUnit(seed, (uint32_t)track, (uint32_t)i, 6) < 0.15 ? 150 : 50);
        if (t.mode == Mode::Chord) {
            s.chord = ChordType::Auto3;
            s.on = s.on && (i % 4 == 0);
        }
        if (t.mode == Mode::Poly && hashUnit(seed, (uint32_t)track, (uint32_t)i, 7) < 0.3) {
            s.n = 2;
            s.note[1] = (uint8_t)std::clamp(sc.note(t.viewBase + idx + 2), 0, 127);
        }
        pat.lanes[0].steps[(size_t)i] = s;
    }
}

void randomDrums(Project &p, int track, int style, uint32_t seed)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    const int L = pat.length;
    auto u = [&](int lane, int i, int salt) { return hashUnit(seed, (uint32_t)(track * 8 + lane), (uint32_t)i, (uint32_t)salt); };
    for (int l = 0; l < kLanes; l++)
        for (int i = 0; i < kSteps; i++)
            pat.lanes[(size_t)l].steps[(size_t)i] = Step{};
    auto set = [&](int l, int i, int vel, int prob = 100) {
        if (i >= L)
            return;
        Step &s = pat.lanes[(size_t)l].steps[(size_t)i];
        s.on = true;
        s.vel = (uint8_t)std::clamp(vel, 1, 127);
        s.prob = (uint8_t)prob;
        s.gate = 25;
    };
    /* lanes: 0 kick, 1 snare, 2 clap, 3 closed hat, 4 open hat, 5 tom, 6 rim, 7 perc */
    for (int i = 0; i < L; i++) {
        int b = i % 16;
        switch (style) {
        case 0: /* techno */
            if (b % 4 == 0) set(0, i, 120);
            if (b == 4 || b == 12) set(2, i, 105);
            if (b % 4 == 2) set(4, i, 95);
            set(3, i, b % 2 ? 70 : 90, b % 4 == 2 ? 0 : 80);
            if (u(7, i, 1) < 0.18) set(7, i, 80, 60);
            if (u(6, i, 2) < 0.12) set(6, i, 75, 70);
            break;
        case 1: /* house */
            if (b % 4 == 0) set(0, i, 118);
            if (b == 4 || b == 12) set(1, i, 100);
            if (b % 4 == 2) set(4, i, 100);
            if (b % 2 == 1) set(3, i, 70, 85);
            if (b == 7 || b == 15) set(2, i, 80, 50);
            break;
        case 2: /* breaks */
            if (b == 0 || b == 10 || (b == 7 && u(0, i, 3) < 0.6)) set(0, i, 120);
            if (b == 4 || b == 12) set(1, i, 115);
            if (b == 15 && u(1, i, 4) < 0.5) set(1, i, 70);
            if (b % 2 == 0) set(3, i, 85);
            if (u(5, i, 5) < 0.1) set(5, i, 90, 70);
            break;
        default: /* sparse */
            if (b == 0 || (b == 11 && u(0, i, 6) < 0.7)) set(0, i, 115);
            if (b == 8) set(6, i, 90);
            if (u(3, i, 7) < 0.35) set(3, i, 60 + (int)(u(3, i, 8) * 40), 75);
            if (u(7, i, 9) < 0.15) set(7, i, 85, 60);
            break;
        }
    }
    /* a roll before the end, on the fill only */
    Step &r = pat.lanes[3].steps[(size_t)std::max(0, L - 1)];
    r.on = true;
    r.ratchet = 4;
    r.ramp = 60;
    r.cond = Cond::Fill;
    r.vel = 100;
}

void mutate(Project &p, int track, int amount, uint32_t seed)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    ScaleMap sc(p.root, p.scale);
    const double a = std::clamp(amount, 0, 100) / 100.0;
    for (int l = 0; l < laneCount(t); l++)
        for (int i = 0; i < pat.length; i++) {
            Step &s = pat.lanes[(size_t)l].steps[(size_t)i];
            if (hashUnit(seed, (uint32_t)track, (uint32_t)(l * 64 + i), 1) < a * 0.25) {
                s.on = !s.on;
                if (s.on && s.n == 0 && t.mode != Mode::Drum) {
                    s.n = 1;
                    s.note[0] = (uint8_t)sc.note(t.viewBase);
                }
            }
            if (s.on && t.mode != Mode::Drum && hashUnit(seed, (uint32_t)track, (uint32_t)(l * 64 + i), 2) < a * 0.4)
                for (int k = 0; k < s.n; k++) {
                    int mv = hashUnit(seed, (uint32_t)track, (uint32_t)(l * 64 + i), 3 + (uint32_t)k) < 0.5 ? -1 : 1;
                    int n = s.note[(size_t)k];
                    s.note[(size_t)k] = (uint8_t)std::clamp(sc.contains(n) ? sc.note(sc.index(n) + mv) : n + mv, 0, 127);
                }
            if (s.on && hashUnit(seed, (uint32_t)track, (uint32_t)(l * 64 + i), 9) < a * 0.3)
                s.vel = (uint8_t)std::clamp((int)s.vel + (int)((hashUnit(seed, (uint32_t)track, (uint32_t)i, 10) - 0.5) * 50), 20, 127);
        }
}

void shift(Project &p, int track, int lane, int by)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    const int L = pat.length;
    for (int l = 0; l < laneCount(t); l++) {
        if (lane >= 0 && l != lane && t.mode == Mode::Drum)
            continue;
        auto &st = pat.lanes[(size_t)l].steps;
        std::array<Step, kSteps> c = st;
        for (int i = 0; i < L; i++)
            st[(size_t)(((i + by) % L + L) % L)] = c[(size_t)i];
    }
}

void reverse(Project &p, int track, int lane)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    for (int l = 0; l < laneCount(t); l++) {
        if (lane >= 0 && l != lane && t.mode == Mode::Drum)
            continue;
        std::reverse(pat.lanes[(size_t)l].steps.begin(), pat.lanes[(size_t)l].steps.begin() + pat.length);
    }
}

void doubleLength(Project &p, int track)
{
    Pattern &pat = p.tracks[(size_t)track].pat();
    int L = pat.length;
    if (L * 2 > kSteps)
        return;
    for (auto &ln : pat.lanes)
        for (int i = 0; i < L; i++)
            ln.steps[(size_t)(i + L)] = ln.steps[(size_t)i];
    pat.length = (uint8_t)(L * 2);
}

void halfLength(Project &p, int track)
{
    Pattern &pat = p.tracks[(size_t)track].pat();
    pat.length = (uint8_t)std::max(1, pat.length / 2);
}

void clear(Project &p, int track, int lane)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    for (int l = 0; l < kLanes; l++) {
        if (lane >= 0 && l != lane && t.mode == Mode::Drum)
            continue;
        for (auto &s : pat.lanes[(size_t)l].steps)
            s = Step{};
    }
}

void setKey(Project &p, int root, int scale)
{
    ScaleMap from(p.root, p.scale), to(root, scale);
    for (auto &t : p.tracks)
        t.viewBase = (uint8_t)std::clamp(to.index(from.note(t.viewBase)), 0, 200);
    p.root = (uint8_t)std::clamp(root, 0, 11);
    p.scale = (uint8_t)std::clamp(scale, 0, kScales - 1);
}

const char *drumStyleName(int s)
{
    static const char *n[] = {"TECHNO", "HOUSE", "BREAKS", "SPARSE"};
    return n[std::clamp(s, 0, kDrumStyles - 1)];
}

const char *progressionName(int s)
{
    static const char *n[] = {"i-VI-III-VII", "i-iv-v-i", "I-V-vi-IV", "ii-V-I-I", "i-VII-VI-VII", "RANDOM"};
    return n[std::clamp(s, 0, kProgressions - 1)];
}

void chordProgression(Project &p, int track, int which, uint32_t seed)
{
    Track &t = p.tracks[(size_t)track];
    Pattern &pat = t.pat();
    ScaleMap sc(p.root, p.scale);
    static const int deg[5][4] = {{0, 5, 2, 6}, {0, 3, 4, 0}, {0, 4, 5, 3}, {1, 4, 0, 0}, {0, 6, 5, 6}};
    const double sb = rateBeats(t.rate);
    int per = std::max(1, (int)std::lround(4.0 / sb));   /* one chord per bar */
    if (per * 4 > kSteps)
        per = kSteps / 4;
    pat.length = (uint8_t)std::min(kSteps, per * 4);
    for (auto &s : pat.lanes[0].steps)
        s = Step{};
    int base = sc.index(48 + p.root);   /* (degree 0: the key's tonic, octave 2) */
    for (int k = 0; k < 4; k++) {
        int d = which < 5 ? deg[which][k] : (int)(hashUnit(seed, (uint32_t)track, (uint32_t)k, 1) * 7);
        Step &s = pat.lanes[0].steps[(size_t)(k * per)];
        s.on = true;
        s.n = 1;
        s.note[0] = (uint8_t)sc.note(base + d);
        s.chord = ChordType::Auto4;
        s.gate = (uint16_t)std::min(1600, per * 100 - 5);
        s.vel = 90;
        s.spread = 1;
    }
}
} // namespace gen
} // namespace tx
