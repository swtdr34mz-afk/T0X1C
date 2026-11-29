/* SPDX-License-Identifier: MPL-2.0 */
#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace tx
{
static constexpr double kEps = 1e-9;

double Engine::stepBeats(int t) const
{
    const Track &tr = p.tracks[(size_t)t];
    double b = rateBeats(tr.rate);
    if (flow && tr.flow == Flow::Half)
        b *= 2.0;
    if (flow && tr.flow == Flow::Double)
        b *= 0.5;
    return b;
}

bool Engine::audible(int t) const
{
    const Track &tr = p.tracks[(size_t)t];
    if (tr.mute || (flow && tr.flow == Flow::Mute))
        return false;
    bool anySolo = false;
    for (auto &x : p.tracks)
        anySolo = anySolo || x.solo;
    return !anySolo || tr.solo;
}

int Engine::position(int t, long c, long &cycle) const
{
    const Track &tr = p.tracks[(size_t)t];
    const int L = std::max(1, (int)tr.pat().length);
    long i = 0;
    cycle = c / L;
    switch (tr.dir) {
    case Dir::Forward: i = c % L; break;
    case Dir::Backward: i = L - 1 - c % L; break;
    case Dir::PingPong:
        if (L == 1)
            i = 0;
        else {
            long per = 2L * L - 2, k = c % per;
            i = k < L ? k : per - k;
            cycle = c / per;
        }
        break;
    case Dir::Random: i = (long)(hash32(p.seed, (uint32_t)t, (uint32_t)c, 99) % (uint32_t)L); break;
    default: break;
    }
    if (flow) {
        if (tr.flow == Flow::Reverse)
            i = L - 1 - i;
        else if (tr.flow == Flow::Stutter)
            i = std::min<long>(L - 1, i - i % 4 + c % 2);
        else if (tr.flow == Flow::Random)
            i = (long)(hash32(p.seed, (uint32_t)t, (uint32_t)c, 77) % (uint32_t)L);
    }
    return (int)i;
}

int Engine::stepAt(int t, double ppq) const
{
    double sb = stepBeats(t), a = anchor[(size_t)t];
    if (ppq < a - kEps)
        return -1;
    long c = (long)std::floor((ppq - a) / sb + kEps);
    long cyc;
    return position(t, c, cyc);
}

int Engine::stepNotes(int t, int lane, int idx, long cycle, int *out) const
{
    const Track &tr = p.tracks[(size_t)t];
    const Pattern &pat = tr.pat();
    const Step &s = pat.lanes[(size_t)lane].steps[(size_t)idx];
    if (tr.mode == Mode::Drum) {
        out[0] = pat.lanes[(size_t)lane].note;
        return 1;
    }
    ScaleMap sc(p.root, p.scale);
    int shift = tr.transpose + tr.octave * 12 + (tr.keys ? keyShift : 0);
    if (flow && tr.flow == Flow::OctUp)
        shift += 12;
    if (flow && tr.flow == Flow::OctDown)
        shift -= 12;
    int acc = 0;
    if (s.accum != 0) {
        int per = std::max(1, (int)s.accumRange / std::abs((int)s.accum));
        acc = s.accum * (int)(cycle % (per + 1));
    }
    auto move = [&](int n) {
        if (acc == 0)
            return n;
        if (p.scale != 0 && sc.contains(n))
            return sc.note(sc.index(n) + acc);
        return n + acc;
    };
    int n = 0;
    if (tr.mode == Mode::Chord) {
        if (s.n == 0)
            return 0;
        n = chordNotes(s, move(s.note[0]), sc, out);
    } else {
        int cnt = tr.mode == Mode::Mono ? std::min<int>(1, s.n) : s.n;
        for (int k = 0; k < cnt; k++)
            out[n++] = move(s.note[(size_t)k]);
    }
    for (int k = 0; k < n; k++)
        out[k] = std::clamp(out[k] + shift, 0, 127);
    return n;
}

uint16_t Engine::chordMaskAt(int track, double ppq) const
{
    if (track < 0 || track >= kTracks)
        return 0;
    const Track &tr = p.tracks[(size_t)track];
    if (tr.mode != Mode::Chord && tr.mode != Mode::Poly)
        return 0;
    double sb = stepBeats(track), a = anchor[(size_t)track];
    if (ppq < a - kEps)
        return 0;
    long c = (long)std::floor((ppq - a) / sb + kEps);
    for (long back = 0; back < kSteps * 2 && c - back >= 0; back++) {
        long cyc;
        int i = position(track, c - back, cyc);
        const Step &s = tr.pat().lanes[0].steps[(size_t)i];
        if (!s.on)
            continue;
        int notes[16];
        int n = stepNotes(track, 0, i, cyc, notes);
        uint16_t m = 0;
        for (int k = 0; k < n; k++)
            m |= (uint16_t)(1u << (notes[k] % 12));
        if (m)
            return m;
    }
    return 0;
}

bool Engine::condOk(int t, const Step &s, long cycle, long c, int lane)
{
    (void)c;
    (void)lane;
    bool r = true;
    switch (s.cond) {
    case Cond::Always: return true;
    case Cond::Fill: r = fill; break;
    case Cond::NotFill: r = !fill; break;
    case Cond::First: r = cycle == 0; break;
    case Cond::NotFirst: r = cycle != 0; break;
    case Cond::Pre: return lastCond[(size_t)t];
    case Cond::NotPre: return !lastCond[(size_t)t];
    default: {
        static const int ab[][2] = {{1, 2}, {2, 2}, {1, 3}, {2, 3}, {3, 3}, {1, 4}, {2, 4}, {3, 4}, {4, 4}, {1, 8}, {2, 8},
                                    {3, 8}, {4, 8}, {5, 8}, {6, 8}, {7, 8}, {8, 8}};
        int k = (int)s.cond - (int)Cond::R1_2;
        if (k >= 0 && k < 17)
            r = (cycle % ab[k][1]) == ab[k][0] - 1;
        break;
    }
    }
    lastCond[(size_t)t] = r;
    return r;
}

int Engine::stochNote(int t, int idx, long cycle, int &vel, int &gate, bool &plays) const
{
    const Track &tr = p.tracks[(size_t)t];
    const Stoch &st = tr.stoch;
    long g = 0;
    if (st.change >= 100)
        g = cycle;
    else if (st.change > 0)
        for (long k = cycle; k >= 0 && k > cycle - 256; k--)
            if (hashUnit(p.seed, (uint32_t)t, (uint32_t)idx, (uint32_t)k + 7777u) * 100.0 < st.change) {
                g = k;
                break;
            }
    const Pattern &pat = tr.pat();
    bool mask = false;
    for (int i = 0; i < pat.length; i++)
        mask = mask || pat.lanes[0].steps[(size_t)i].on;
    if (mask)
        plays = pat.lanes[0].steps[(size_t)idx].on;
    else
        plays = hashUnit(p.seed, (uint32_t)t, (uint32_t)idx * 31u + (uint32_t)g, 2) * 100.0 < st.density;
    int total = 0;
    for (auto w : st.weight)
        total += w;
    if (total <= 0) {
        plays = false;
        return 60;
    }
    double r = hashUnit(p.seed, (uint32_t)t, (uint32_t)idx, (uint32_t)g * 3u + 3u) * total;
    int row = 0;
    for (; row < 11; row++) {
        r -= st.weight[(size_t)row];
        if (r < 0)
            break;
    }
    int oct = (int)(hashUnit(p.seed, (uint32_t)t, (uint32_t)idx, (uint32_t)g * 5u + 4u) * std::max<int>(1, st.octaves));
    ScaleMap sc(p.root, p.scale);
    int n = sc.note(tr.viewBase + row) + oct * 12 + tr.transpose + tr.octave * 12 + (tr.keys ? keyShift : 0);
    if (flow && tr.flow == Flow::OctUp)
        n += 12;
    if (flow && tr.flow == Flow::OctDown)
        n -= 12;
    double vv = (hashUnit(p.seed, (uint32_t)t, (uint32_t)idx, (uint32_t)g * 7u + 5u) * 2.0 - 1.0) * st.velVar / 100.0;
    double gv = (hashUnit(p.seed, (uint32_t)t, (uint32_t)idx, (uint32_t)g * 11u + 6u) * 2.0 - 1.0) * st.gateVar / 100.0;
    const Step &s = pat.lanes[0].steps[(size_t)idx];
    vel = (int)std::lround((mask ? s.vel : 100) * (1.0 + vv));
    gate = (int)std::lround((mask ? s.gate : 50) * (1.0 + gv));
    return std::clamp(n, 0, 127);
}

void Engine::noteOn(double at, double len, int ch, int note, int vel, int t, int lane, std::vector<Event> &out)
{
    const Mode m = p.tracks[(size_t)t].mode;
    const bool mono = m == Mode::Mono || m == Mode::Stoch;
    for (size_t k = 0; k < hanging.size();) {
        auto &h = hanging[k];
        bool same = h.ch == ch && h.note == note;
        bool cut = mono && h.track == t && h.lane == lane;
        if ((same || cut) && h.off > at) {
            Event e;
            e.ppq = at;
            e.type = Event::NoteOff;
            e.ch = h.ch;
            e.a = h.note;
            e.track = h.track;
            e.lane = h.lane;
            out.push_back(e);
            hanging.erase(hanging.begin() + (long)k);
        } else
            k++;
    }
    Event e;
    e.ppq = at;
    e.type = Event::NoteOn;
    e.ch = (uint8_t)ch;
    e.a = (uint8_t)note;
    e.b = (uint8_t)std::clamp(vel, 1, 127);
    e.track = (uint8_t)t;
    e.lane = (uint8_t)lane;
    out.push_back(e);
    hanging.push_back({at + std::max(len, 0.005), (uint8_t)ch, (uint8_t)note, (uint8_t)t, (uint8_t)lane});
}

void Engine::renderTrack(int t, double from, double to, std::vector<Event> &out)
{
    Track &tr = p.tracks[(size_t)t];
    const Pattern &pat = tr.pat();
    const double sb = stepBeats(t), a = anchor[(size_t)t];
    long c1 = (long)std::floor((to - a) / sb + kEps) + 1;
    if (c1 < 0)
        return;
    long c0 = std::max<long>(0, (long)std::floor((from - a) / sb + kEps) - 3);
    const bool play = audible(t);
    const bool drum = tr.mode == Mode::Drum;
    for (long c = c0; c <= c1; c++) {
        long cycle;
        const int i = position(t, c, cycle);
        double nominal = a + (double)c * sb;
        if (c & 1)
            nominal += (tr.swing * 2.0 / 100.0 - 1.0) * sb;

        /* the mod lanes: their value at the step, whether or not it plays */
        const Step &m0 = pat.lanes[0].steps[(size_t)i];
        if (nominal >= from && nominal < to)
            for (int k = 0; k < kModLanes; k++) {
                int cc = tr.mods[(size_t)k].cc, v = m0.mod[(size_t)k];
                if (cc == 0 || v < 0)
                    continue;
                Event e;
                e.ppq = nominal;
                e.ch = tr.channel;
                e.track = (uint8_t)t;
                if (cc == 128) {
                    e.type = Event::PitchBend;
                    e.bend = (int16_t)std::clamp(v * 128 - 8192 + (v == 127 ? 127 : 0), -8192, 8191);
                } else if (cc == 129) {
                    e.type = Event::Pressure;
                    e.a = (uint8_t)v;
                } else {
                    e.type = Event::CC;
                    e.a = (uint8_t)cc;
                    e.b = (uint8_t)v;
                }
                out.push_back(e);
            }
        if (!play)
            continue;

        const int lanes = drum ? kLanes : 1;
        for (int l = 0; l < lanes; l++) {
            const Lane &ln = pat.lanes[(size_t)l];
            const Step &s = ln.steps[(size_t)i];
            int notes[16];
            int n = 0, vel = s.vel, gate = s.gate;
            if (tr.mode == Mode::Stoch) {
                bool plays = false;
                notes[0] = stochNote(t, i, cycle, vel, gate, plays);
                if (!plays)
                    continue;
                n = 1;
            } else {
                if (!s.on || (drum && ln.mute))
                    continue;
                n = stepNotes(t, l, i, cycle, notes);
                if (n == 0)
                    continue;
            }
            double base = nominal + s.micro / 100.0 * sb;
            if (tr.human > 0)
                base += (hashUnit(p.seed, (uint32_t)t * 8u + (uint32_t)l, (uint32_t)c, 11) * 2.0 - 1.0) * tr.human / 100.0 * 0.08 * sb;
            /* the step decides once (its first hit in this span or a later one) */
            const bool first = base >= from && base < to;
            if (s.cond != Cond::Always) {
                if (first) {
                    bool ok = condOk(t, s, cycle, c, l);
                    decided[(size_t)t][(size_t)l] = {c, ok};
                }
                auto d = decided[(size_t)t][(size_t)l];
                if (d.c != c) {   /* (decided before this span started) */
                    bool ok = s.cond == Cond::Pre ? lastCond[(size_t)t] : s.cond == Cond::NotPre ? !lastCond[(size_t)t] : condOk(t, s, cycle, c, l);
                    decided[(size_t)t][(size_t)l] = {c, ok};
                    d = decided[(size_t)t][(size_t)l];
                }
                if (!d.ok)
                    continue;
            }
            if (s.prob < 100 && hashUnit(p.seed, (uint32_t)t * 8u + (uint32_t)l, (uint32_t)c, 1) * 100.0 >= s.prob)
                continue;
            if (tr.follow >= 0 && tr.follow != t && !drum) {
                uint16_t mask = chordMaskAt(tr.follow, nominal);
                for (int k = 0; k < n; k++)
                    notes[k] = harmonize(notes[k], mask);
            }
            if (drum && s.accum != 0) {
                int per = std::max(1, (int)s.accumRange / std::abs((int)s.accum));
                vel += s.accum * 6 * (int)(cycle % (per + 1));
            }
            vel = vel * tr.velScale / 100;
            if (tr.human > 0)
                vel += (int)std::lround((hashUnit(p.seed, (uint32_t)t * 8u + (uint32_t)l, (uint32_t)c, 12) * 2.0 - 1.0) * tr.human * 0.2);
            double len = gate / 100.0 * sb * tr.gateScale / 100.0;
            int N = std::max<int>(1, s.ratchet);
            if (flow && tr.flow >= Flow::Ratchet2 && tr.flow <= Flow::Ratchet4)
                N = std::max(N, 2 + (int)tr.flow - (int)Flow::Ratchet2);
            const double expo = std::pow(2.0, s.accel / 50.0);
            const double strum = (tr.mode == Mode::Chord || tr.mode == Mode::Poly) ? s.strum / 100.0 * sb / std::max(1, n) : 0.0;
            for (int k = 0; k < N; k++) {
                double frac = N > 1 ? std::pow((double)k / N, expo) : 0.0;
                double nextFrac = N > 1 ? std::pow((double)(k + 1) / N, expo) : 1.0;
                double ht = base + frac * sb;
                double hl = N > 1 ? std::min(len, (nextFrac - frac) * sb * 0.85) : len;
                int hv = vel;
                if (N > 1 && s.ramp != 0) {
                    double x = (double)k / (N - 1);
                    hv = s.ramp > 0 ? (int)std::lround(vel * (1.0 - s.ramp / 100.0 * (1.0 - x)))
                                    : (int)std::lround(vel * (1.0 + s.ramp / 100.0 * x));
                }
                for (int j = 0; j < n; j++) {
                    double at = ht + strum * j;
                    if (at >= from && at < to)
                        noteOn(at, hl, tr.channel, notes[j], hv, t, l, out);
                }
            }
        }
    }
}

void Engine::renderLfo(int t, double from, double to, std::vector<Event> &out)
{
    Track &tr = p.tracks[(size_t)t];
    const Lfo &l = tr.lfo;
    if (l.cc == 0 || l.depth == 0 || !audible(t))
        return;
    const double tick = 1.0 / 24.0, per = lfoBeats(l.rate);
    for (long k = (long)std::ceil(from / tick - kEps); k * tick < to; k++) {
        double x = k * tick;
        if (x < from)
            continue;
        double ph = std::fmod(x / per, 1.0), w = 0.0;
        switch (l.shape) {
        case 0: w = std::sin(ph * 6.283185307179586); break;
        case 1: w = ph < 0.5 ? ph * 4.0 - 1.0 : 3.0 - ph * 4.0; break;
        case 2: w = ph * 2.0 - 1.0; break;
        case 3: w = 1.0 - ph * 2.0; break;
        case 4: w = ph < 0.5 ? 1.0 : -1.0; break;
        default: w = hashUnit(p.seed, (uint32_t)t, (uint32_t)std::floor(x / per), 55) * 2.0 - 1.0; break;
        }
        int v = std::clamp((int)std::lround(l.center + w * l.depth * 0.5), 0, 127);
        if (v == lfoLast[(size_t)t])
            continue;
        lfoLast[(size_t)t] = v;
        Event e;
        e.ppq = x;
        e.ch = tr.channel;
        e.track = (uint8_t)t;
        if (l.cc == 128) {
            e.type = Event::PitchBend;
            e.bend = (int16_t)std::clamp(v * 128 - 8192, -8192, 8191);
        } else if (l.cc == 129) {
            e.type = Event::Pressure;
            e.a = (uint8_t)v;
        } else {
            e.type = Event::CC;
            e.a = l.cc;
            e.b = (uint8_t)v;
        }
        out.push_back(e);
    }
}

void Engine::renderSpan(double from, double to, std::vector<Event> &out)
{
    if (to <= from)
        return;
    for (int t = 0; t < kTracks; t++) {
        renderTrack(t, from, to, out);
        renderLfo(t, from, to, out);
    }
    for (size_t k = 0; k < hanging.size();) {
        if (hanging[k].off < to) {
            Event e;
            e.ppq = std::max(from, hanging[k].off);
            e.type = Event::NoteOff;
            e.ch = hanging[k].ch;
            e.a = hanging[k].note;
            e.track = hanging[k].track;
            e.lane = hanging[k].lane;
            out.push_back(e);
            hanging.erase(hanging.begin() + (long)k);
        } else
            k++;
    }
}

double Engine::boundary(double from) const
{
    double best = 1e300;
    for (int t = 0; t < kTracks; t++) {
        if (pending[(size_t)t] < 0)
            continue;
        double b = from;
        if (p.sceneQuant == 1)
            b = std::ceil(from / beatsPerBar - kEps) * beatsPerBar;
        else if (p.sceneQuant == 2) {
            double len = stepBeats(t) * std::max<int>(1, p.tracks[(size_t)t].pat().length);
            if (p.tracks[(size_t)t].dir == Dir::PingPong && p.tracks[(size_t)t].pat().length > 1)
                len = stepBeats(t) * (2 * p.tracks[(size_t)t].pat().length - 2);
            double a = anchor[(size_t)t];
            b = from <= a ? a : a + std::ceil((from - a) / len - kEps) * len;
        }
        best = std::min(best, b);
    }
    return best;
}

void Engine::requestPattern(int track, int pattern)
{
    if (track < 0 || track >= kTracks || pattern < 0 || pattern >= kPatterns)
        return;
    pending[(size_t)track] = pattern == p.tracks[(size_t)track].pattern ? -1 : pattern;
}

void Engine::requestScene(int s)
{
    if (s < 0 || s >= kScenes || !p.scenes[(size_t)s].used)
        return;
    for (int t = 0; t < kTracks; t++) {
        int pt = p.scenes[(size_t)s].pattern[(size_t)t];
        if (pt >= 0)
            pending[(size_t)t] = pt;
    }
    scene = s;
    sceneQ = s;
}

void Engine::render(double from, double to, std::vector<Event> &out)
{
    size_t start = out.size();
    for (int guard = 0; guard < 16; guard++) {
        double b = boundary(from);
        if (b >= to)
            break;
        renderSpan(from, b, out);
        for (int t = 0; t < kTracks; t++) {
            if (pending[(size_t)t] < 0)
                continue;
            double bt = b;
            /* (only the tracks whose own boundary this is) */
            if (p.sceneQuant == 2) {
                double len = stepBeats(t) * std::max<int>(1, p.tracks[(size_t)t].pat().length);
                if (p.tracks[(size_t)t].dir == Dir::PingPong && p.tracks[(size_t)t].pat().length > 1)
                    len = stepBeats(t) * (2 * p.tracks[(size_t)t].pat().length - 2);
                double a = anchor[(size_t)t];
                bt = from <= a ? a : a + std::ceil((from - a) / len - kEps) * len;
            }
            if (std::abs(bt - b) > 1e-7)
                continue;
            p.tracks[(size_t)t].pattern = (uint8_t)pending[(size_t)t];
            pending[(size_t)t] = -1;
            if (p.sceneQuant != 0)
                anchor[(size_t)t] = b;
        }
        bool any = false;
        for (int v : pending)
            any = any || v >= 0;
        if (!any)
            sceneQ = -1;
        from = b;
    }
    renderSpan(from, to, out);
    /* in time order, a note's off before an on at the same time (an insertion sort: nearly sorted already, and
     * nothing allocated on the audio thread) */
    auto before = [](const Event &x, const Event &y) {
        if (x.ppq != y.ppq)
            return x.ppq < y.ppq;
        return x.type == Event::NoteOff && y.type != Event::NoteOff;
    };
    for (size_t i = start + 1; i < out.size(); i++) {
        Event e = out[i];
        size_t j = i;
        while (j > start && before(e, out[j - 1])) {
            out[j] = out[j - 1];
            j--;
        }
        out[j] = e;
    }
}

void Engine::allOff(double at, std::vector<Event> &out)
{
    for (auto &h : hanging) {
        Event e;
        e.ppq = at;
        e.type = Event::NoteOff;
        e.ch = h.ch;
        e.a = h.note;
        e.track = h.track;
        e.lane = h.lane;
        out.push_back(e);
    }
    hanging.clear();
    lfoLast.fill(-1);
}
} // namespace tx
