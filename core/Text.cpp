/* SPDX-License-Identifier: MPL-2.0 */
/* A project as text: one line per thing, numbers and %-encoded words. Steps that are all default are left out, so an
 * empty project is a few hundred bytes. Unknown lines are skipped (newer versions stay readable). */
#include "Gen.h"
#include <algorithm>
#include <memory>
#include <sstream>

namespace tx
{
static std::string enc(const std::string &s)
{
    std::string o;
    for (unsigned char c : s) {
        if (c <= ' ' || c == '%' || c >= 127) {
            static const char *hx = "0123456789ABCDEF";
            o += '%';
            o += hx[c >> 4];
            o += hx[c & 15];
        } else
            o += (char)c;
    }
    return o.empty() ? "%00" : o;
}
static std::string dec(const std::string &s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0; };
            int v = hex(s[i + 1]) * 16 + hex(s[i + 2]);
            if (v != 0)
                o += (char)v;
            i += 2;
        } else
            o += s[i];
    }
    return o;
}

static bool isDefault(const Step &s)
{
    Step d;
    return s.on == d.on && s.n == d.n && s.note == d.note && s.vel == d.vel && s.gate == d.gate && s.prob == d.prob && s.cond == d.cond &&
           s.ratchet == d.ratchet && s.ramp == d.ramp && s.accel == d.accel && s.accum == d.accum && s.accumRange == d.accumRange &&
           s.micro == d.micro && s.chord == d.chord && s.inversion == d.inversion && s.spread == d.spread && s.strum == d.strum && s.mod == d.mod;
}

std::string toText(const Project &p)
{
    std::ostringstream o;
    o << "T0X1C 1\n";
    o << "P " << (int)p.root << ' ' << (int)p.scale << ' ' << p.bpm << ' ' << p.seed << ' ' << (int)p.sceneQuant << ' ' << enc(p.name) << '\n';
    for (int i = 0; i < kScenes; i++) {
        const Scene &s = p.scenes[(size_t)i];
        o << "S " << i << ' ' << (int)s.used;
        for (auto v : s.pattern)
            o << ' ' << (int)v;
        o << '\n';
    }
    for (int t = 0; t < kTracks; t++) {
        const Track &tr = p.tracks[(size_t)t];
        o << "T " << t << ' ' << (int)tr.mode << ' ' << (int)tr.channel << ' ' << (int)tr.rate << ' ' << (int)tr.dir << ' ' << (int)tr.swing << ' '
          << (int)tr.human << ' ' << (int)tr.transpose << ' ' << (int)tr.octave << ' ' << (int)tr.gateScale << ' ' << (int)tr.velScale << ' '
          << (int)tr.follow << ' ' << (int)tr.keys << ' ' << (int)tr.mute << ' ' << (int)tr.solo << ' ' << (int)tr.flow << ' ' << (int)tr.viewBase
          << ' ' << (int)tr.pattern << ' ' << (int)tr.voice << ' ' << enc(tr.name) << ' ' << enc(tr.device) << '\n';
        for (int k = 0; k < kModLanes; k++)
            o << "M " << t << ' ' << k << ' ' << (int)tr.mods[(size_t)k].cc << '\n';
        o << "L " << t << ' ' << (int)tr.lfo.shape << ' ' << (int)tr.lfo.rate << ' ' << (int)tr.lfo.depth << ' ' << (int)tr.lfo.center << ' '
          << (int)tr.lfo.cc << '\n';
        o << "X " << t << ' ' << (int)tr.stoch.density << ' ' << (int)tr.stoch.change << ' ' << (int)tr.stoch.octaves << ' ' << (int)tr.stoch.velVar
          << ' ' << (int)tr.stoch.gateVar;
        for (auto w : tr.stoch.weight)
            o << ' ' << (int)w;
        o << '\n';
        for (int pi = 0; pi < kPatterns; pi++) {
            const Pattern &pat = tr.patterns[(size_t)pi];
            o << "A " << t << ' ' << pi << ' ' << (int)pat.length << '\n';
            for (int l = 0; l < kLanes; l++) {
                const Lane &ln = pat.lanes[(size_t)l];
                o << "N " << t << ' ' << pi << ' ' << l << ' ' << (int)ln.note << ' ' << (int)ln.mute << '\n';
                for (int i = 0; i < kSteps; i++) {
                    const Step &s = ln.steps[(size_t)i];
                    if (isDefault(s))
                        continue;
                    o << "s " << t << ' ' << pi << ' ' << l << ' ' << i << ' ' << (int)s.on << ' ' << (int)s.n;
                    for (auto n : s.note)
                        o << ' ' << (int)n;
                    o << ' ' << (int)s.vel << ' ' << (int)s.gate << ' ' << (int)s.prob << ' ' << (int)s.cond << ' ' << (int)s.ratchet << ' '
                      << (int)s.ramp << ' ' << (int)s.accel << ' ' << (int)s.accum << ' ' << (int)s.accumRange << ' ' << (int)s.micro << ' '
                      << (int)s.chord << ' ' << (int)s.inversion << ' ' << (int)s.spread << ' ' << (int)s.strum;
                    for (auto m : s.mod)
                        o << ' ' << (int)m;
                    o << '\n';
                }
            }
        }
    }
    o << "E\n";
    return o.str();
}

bool fromText(const std::string &text, Project &out)
{
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("T0X1C", 0) != 0)
        return false;
    auto pp = std::make_unique<Project>();   /* (a megabyte: on the heap, not the stack) */
    Project &p = *pp;
    initProject(p);
    for (auto &tr : p.tracks)
        for (auto &pat : tr.patterns)
            for (auto &ln : pat.lanes)
                for (auto &s : ln.steps)
                    s = Step{};
    bool ended = false;
    while (std::getline(in, line)) {
        std::istringstream l(line);
        std::string k;
        l >> k;
        auto I = [&](long lo, long hi) {
            long v = 0;
            l >> v;
            return std::clamp(v, lo, hi);
        };
        auto W = [&]() {
            std::string w;
            l >> w;
            return dec(w);
        };
        if (k == "P") {
            p.root = (uint8_t)I(0, 11);
            p.scale = (uint8_t)I(0, kScales - 1);
            double b = 120;
            l >> b;
            p.bpm = std::clamp(b, 20.0, 300.0);
            unsigned long long seed = 0;
            l >> seed;
            p.seed = (uint32_t)seed;
            p.sceneQuant = (uint8_t)I(0, 2);
            p.name = W();
        } else if (k == "S") {
            int i = (int)I(0, kScenes - 1);
            Scene &s = p.scenes[(size_t)i];
            s.used = I(0, 1) != 0;
            for (auto &v : s.pattern)
                v = (int8_t)I(-1, kPatterns - 1);
        } else if (k == "T") {
            Track &tr = p.tracks[(size_t)I(0, kTracks - 1)];
            tr.mode = (Mode)I(0, (int)Mode::Count - 1);
            tr.channel = (uint8_t)I(1, 16);
            tr.rate = (uint8_t)I(0, kRates - 1);
            tr.dir = (Dir)I(0, (int)Dir::Count - 1);
            tr.swing = (uint8_t)I(50, 75);
            tr.human = (uint8_t)I(0, 100);
            tr.transpose = (int8_t)I(-24, 24);
            tr.octave = (int8_t)I(-3, 3);
            tr.gateScale = (uint8_t)I(10, 200);
            tr.velScale = (uint8_t)I(10, 200);
            tr.follow = (int8_t)I(-1, kTracks - 1);
            tr.keys = I(0, 1) != 0;
            tr.mute = I(0, 1) != 0;
            tr.solo = I(0, 1) != 0;
            tr.flow = (Flow)I(0, (int)Flow::Count - 1);
            tr.viewBase = (uint8_t)I(0, 200);
            tr.pattern = (uint8_t)I(0, kPatterns - 1);
            tr.voice = (uint8_t)I(0, 4);
            tr.name = W();
            tr.device = W();
        } else if (k == "M") {
            Track &tr = p.tracks[(size_t)I(0, kTracks - 1)];
            int m = (int)I(0, kModLanes - 1);
            tr.mods[(size_t)m].cc = (uint8_t)I(0, 129);
        } else if (k == "L") {
            Track &tr = p.tracks[(size_t)I(0, kTracks - 1)];
            tr.lfo.shape = (uint8_t)I(0, 5);
            tr.lfo.rate = (uint8_t)I(0, 9);
            tr.lfo.depth = (uint8_t)I(0, 127);
            tr.lfo.center = (uint8_t)I(0, 127);
            tr.lfo.cc = (uint8_t)I(0, 129);
        } else if (k == "X") {
            Track &tr = p.tracks[(size_t)I(0, kTracks - 1)];
            tr.stoch.density = (uint8_t)I(0, 100);
            tr.stoch.change = (uint8_t)I(0, 100);
            tr.stoch.octaves = (uint8_t)I(1, 3);
            tr.stoch.velVar = (uint8_t)I(0, 100);
            tr.stoch.gateVar = (uint8_t)I(0, 100);
            for (auto &w : tr.stoch.weight)
                w = (uint8_t)I(0, 8);
        } else if (k == "A") {
            int t = (int)I(0, kTracks - 1), pi = (int)I(0, kPatterns - 1);
            p.tracks[(size_t)t].patterns[(size_t)pi].length = (uint8_t)I(1, kSteps);
        } else if (k == "N") {
            int t = (int)I(0, kTracks - 1), pi = (int)I(0, kPatterns - 1), ln = (int)I(0, kLanes - 1);
            Lane &lane = p.tracks[(size_t)t].patterns[(size_t)pi].lanes[(size_t)ln];
            lane.note = (uint8_t)I(0, 127);
            lane.mute = I(0, 1) != 0;
        } else if (k == "s") {
            int t = (int)I(0, kTracks - 1), pi = (int)I(0, kPatterns - 1), ln = (int)I(0, kLanes - 1), i = (int)I(0, kSteps - 1);
            Step &s = p.tracks[(size_t)t].patterns[(size_t)pi].lanes[(size_t)ln].steps[(size_t)i];
            s.on = I(0, 1) != 0;
            s.n = (uint8_t)I(0, kPolyNotes);
            for (auto &n : s.note)
                n = (uint8_t)I(0, 127);
            s.vel = (uint8_t)I(1, 127);
            s.gate = (uint16_t)I(5, 1600);
            s.prob = (uint8_t)I(0, 100);
            s.cond = (Cond)I(0, (int)Cond::Count - 1);
            s.ratchet = (uint8_t)I(1, 8);
            s.ramp = (int8_t)I(-100, 100);
            s.accel = (int8_t)I(-100, 100);
            s.accum = (int8_t)I(-12, 12);
            s.accumRange = (uint8_t)I(1, 36);
            s.micro = (int8_t)I(-50, 50);
            s.chord = (ChordType)I(0, (int)ChordType::Count - 1);
            s.inversion = (uint8_t)I(0, 3);
            s.spread = (uint8_t)I(0, 2);
            s.strum = (uint8_t)I(0, 100);
            for (auto &m : s.mod)
                m = (int8_t)I(-1, 127);
        } else if (k == "E") {
            ended = true;
            break;
        }
    }
    if (!ended)
        return false;
    out = p;
    return true;
}
} // namespace tx
