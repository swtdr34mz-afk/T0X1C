/* SPDX-License-Identifier: MPL-2.0 */
/* The engine's tests (no JUCE): timing, polymeter, swing, conditions, probability, ratchets, accumulators, chords,
 * harmonize, STOCH, scenes, the text format, and that rendering in small or large blocks gives the same events. */
#include "../core/Engine.h"
#include "../core/Gen.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>

using namespace tx;
static int fails = 0, checks = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(c)) {                                                                                                    \
            fails++;                                                                                                   \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);                                                    \
        }                                                                                                              \
    } while (0)

static Project blank()
{
    Project p;
    initProject(p);
    for (auto &t : p.tracks)
        t.mute = true;
    return p;
}
static std::vector<Event> run(Engine &e, double from, double to, double block)
{
    std::vector<Event> out;
    for (double x = from; x < to - 1e-12; x += block)
        e.render(x, std::min(to, x + block), out);
    e.allOff(to, out);
    return out;
}
static std::vector<Event> ons(const std::vector<Event> &v, int track = -1)
{
    std::vector<Event> o;
    for (auto &e : v)
        if (e.type == Event::NoteOn && (track < 0 || e.track == track))
            o.push_back(e);
    return o;
}

int main()
{
    /* scales and chords */
    {
        ScaleMap am(9, 2);
        CHECK(am.note(am.index(57)) == 57);
        CHECK(am.contains(60) && !am.contains(61));
        Step s;
        s.chord = ChordType::Auto3;
        int n[8];
        int k = chordNotes(s, 57, am, n);
        CHECK(k == 3 && n[0] == 57 && n[1] == 60 && n[2] == 64);
        CHECK(chordLabel(n, k) == "Am");
        s.chord = ChordType::Auto4;
        k = chordNotes(s, 55, am, n);   /* G B D F */
        CHECK(chordLabel(n, k) == "G7");
        CHECK(harmonize(62, (1 << 9) | (1 << 0) | (1 << 4)) == 60 || harmonize(62, (1 << 9) | (1 << 0) | (1 << 4)) == 64);
        auto e = gen::euclid(3, 8, 0);
        CHECK(e[0] && e[3] && e[6] && (int)std::count(e.begin(), e.end(), true) == 3);
    }

    /* timing: 16 sixteenths in a bar, swing pushes the odd ones */
    {
        Engine e;
        e.p = blank();
        Track &t = e.p.tracks[1];
        t.mute = false;
        for (int i = 0; i < 16; i++) {
            t.pat().lanes[0].steps[(size_t)i].on = true;
            t.pat().lanes[0].steps[(size_t)i].n = 1;
        }
        auto v = ons(run(e, 0, 4, 0.37));
        CHECK(v.size() == 16);
        for (size_t i = 0; i < v.size(); i++)
            CHECK(std::abs(v[i].ppq - i * 0.25) < 1e-9);
        Engine e2;
        e2.p = e.p;
        e2.p.tracks[1].swing = 75;
        auto w = ons(run(e2, 0, 4, 0.1));
        CHECK(w.size() == 16 && std::abs(w[1].ppq - (0.25 + 0.125)) < 1e-9 && std::abs(w[2].ppq - 0.5) < 1e-9);
    }

    /* polymeter: a 3-step pattern against 4 */
    {
        Engine e;
        e.p = blank();
        Track &t = e.p.tracks[1];
        t.mute = false;
        t.pat().length = 3;
        t.pat().lanes[0].steps[0].on = true;
        t.pat().lanes[0].steps[0].n = 1;
        auto v = ons(run(e, 0, 3, 0.5));   /* 12 sixteenths: steps 0,3,6,9 */
        CHECK(v.size() == 4 && std::abs(v[1].ppq - 0.75) < 1e-9);
        CHECK(e.stepAt(1, 1.0) == 1);   /* 4 sixteenths in: step 4 % 3 */
    }

    /* conditions, probability, ratchets */
    {
        Engine e;
        e.p = blank();
        Track &t = e.p.tracks[1];
        t.mute = false;
        Step &s = t.pat().lanes[0].steps[0];
        s.on = true;
        s.n = 1;
        s.cond = Cond::R1_2;
        auto v = ons(run(e, 0, 32, 1.0));   /* 8 cycles of 4 beats: plays 4 */
        CHECK(v.size() == 4);
        s.cond = Cond::Fill;
        Engine f;
        f.p = e.p;
        CHECK(ons(run(f, 0, 8, 1.0)).empty());
        f.fill = true;
        CHECK(ons(run(f, 8, 16, 1.0)).size() == 2);
        s.cond = Cond::Always;
        s.prob = 50;
        Engine g;
        g.p = e.p;
        auto pv = ons(run(g, 0, 400, 3.0));   /* 100 cycles */
        CHECK(pv.size() > 30 && pv.size() < 70);
        s.prob = 100;
        s.ratchet = 4;
        s.ramp = 50;
        Engine r;
        r.p = e.p;
        auto rv = ons(run(r, 0, 1, 0.2));
        CHECK(rv.size() == 4 && rv[0].b < rv[3].b && std::abs(rv[1].ppq - 0.0625) < 1e-9);
    }

    /* accumulator: +2 every cycle within 4, then back */
    {
        Engine e;
        e.p = blank();
        gen::setKey(e.p, 0, 0);   /* chromatic */
        Track &t = e.p.tracks[1];
        t.mute = false;
        t.pat().length = 1;
        Step &s = t.pat().lanes[0].steps[0];
        s.on = true;
        s.n = 1;
        s.note[0] = 60;
        s.accum = 2;
        s.accumRange = 4;
        auto v = ons(run(e, 0, 1.5, 0.25));   /* 6 cycles: 60 62 64 60 62 64 */
        CHECK(v.size() == 6 && v[0].a == 60 && v[1].a == 62 && v[2].a == 64 && v[3].a == 60);
    }

    /* harmonize: a mono track follows the chord track */
    {
        Engine e;
        e.p = blank();
        gen::setKey(e.p, 0, 1);   /* C major */
        Track &c = e.p.tracks[2];
        c.mute = false;
        c.mute = true;   /* (it only gives the chord; heard or not) */
        Step &cs = c.pat().lanes[0].steps[0];
        cs.on = true;
        cs.n = 1;
        cs.note[0] = 53;   /* F A C */
        Track &m = e.p.tracks[1];
        m.mute = false;
        m.follow = 2;
        Step &ms = m.pat().lanes[0].steps[1];
        ms.on = true;
        ms.n = 1;
        ms.note[0] = 62;   /* D -> C or E? the chord has F A C: D goes to C */
        auto v = ons(run(e, 0, 1, 0.25));
        CHECK(v.size() == 1 && (v[0].a == 60));
    }

    /* STOCH: locked (change 0) repeats, change 100 does not */
    {
        Engine e;
        e.p = blank();
        Track &t = e.p.tracks[5];
        t.mute = false;
        t.stoch.change = 0;
        t.stoch.density = 70;
        auto v = ons(run(e, 0, 8, 0.3));
        std::vector<int> a, b;
        for (auto &x : v)
            (x.ppq < 4 ? a : b).push_back(x.a * 1000 + (int)std::lround(std::fmod(x.ppq, 4.0) * 4));
        CHECK(!a.empty() && a == b);
        Engine f;
        f.p = e.p;
        f.p.tracks[5].stoch.change = 100;
        auto w = ons(run(f, 0, 8, 0.3));
        std::vector<int> c, d;
        for (auto &x : w)
            (x.ppq < 4 ? c : d).push_back(x.a * 1000 + (int)std::lround(std::fmod(x.ppq, 4.0) * 4));
        CHECK(c != d);
    }

    /* INIT plays nothing at all (the STOCH track waits for DENSITY) */
    {
        Engine e;
        factoryProject(0, e.p);
        CHECK(ons(run(e, 0, 8, 0.3)).empty());
        Engine f;
        factoryProject(5, f.p);
        CHECK(!ons(run(f, 0, 8, 0.3)).empty());
    }

    /* scenes switch on the bar */
    {
        Engine e;
        e.p = blank();
        Track &t = e.p.tracks[1];
        t.mute = false;
        t.patterns[1].lanes[0].steps[0].on = true;
        t.patterns[1].lanes[0].steps[0].n = 1;
        t.patterns[1].lanes[0].steps[0].note[0] = 70;
        e.p.scenes[3].used = true;
        e.p.scenes[3].pattern[1] = 1;
        std::vector<Event> out;
        e.render(0, 1.3, out);
        e.requestScene(3);
        e.render(1.3, 8, out);
        auto v = ons(out);
        CHECK(!v.empty() && std::abs(v[0].ppq - 4.0) < 1e-9 && v[0].a == 70 && e.p.tracks[1].pattern == 1);
    }

    /* every factory project: the same events in big and small blocks, every note ends, text round trip */
    for (int f = 0; f < factoryCount(); f++) {
        Project p;
        factoryProject(f, p);
        Engine a, b;
        a.p = p;
        b.p = p;
        auto va = run(a, 0, 64, 64.0), vb = run(b, 0, 64, 0.0213);
        auto oa = ons(va), ob = ons(vb);
        bool same = oa.size() == ob.size();
        for (size_t i = 0; same && i < oa.size(); i++)
            same = std::abs(oa[i].ppq - ob[i].ppq) < 1e-9 && oa[i].a == ob[i].a && oa[i].b == ob[i].b && oa[i].ch == ob[i].ch;
        CHECK(same);
        std::map<int, int> hang;
        bool order = true;
        for (auto &e : vb) {
            int k = e.ch * 128 + e.a;
            if (e.type == Event::NoteOn)
                hang[k]++;
            else if (e.type == Event::NoteOff && hang[k] > 0)
                hang[k]--;
        }
        for (auto &kv : hang)
            order = order && kv.second == 0;
        CHECK(order);
        CHECK(f == 0 || !oa.empty());
        std::string t1 = toText(p);
        Project q;
        CHECK(fromText(t1, q));
        CHECK(toText(q) == t1);
    }
    CHECK(!fromText("nonsense", *new Project));

    std::printf("%d checks, %d failed\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
