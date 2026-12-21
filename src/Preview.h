/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* The preview sound: so T0X1C is heard the moment it is loaded, before any MIDI is routed anywhere. A small
 * polysynth (pluck, pad, bass) and eight synthesized drums, chosen by the track's mode. PREVIEW in the header turns
 * it off once your own instruments play. */
#include <array>
#include <cmath>
#include <cstdint>

namespace tx
{
class Preview
{
public:
    void prepare(double sampleRate)
    {
        sr = sampleRate > 0 ? sampleRate : 44100.0;
        for (auto &v : voices)
            v.active = false;
    }
    /* kind: 1 pluck, 2 pad, 3 bass, 4 drums (then the note picks the drum) */
    void noteOn(int track, int note, int vel, int kind)
    {
        Voice *best = nullptr;
        for (auto &v : voices)
            if (!v.active) {
                best = &v;
                break;
            }
        if (best == nullptr) {
            best = &voices[0];
            for (auto &v : voices)
                if (v.age > best->age)
                    best = &v;
        }
        Voice &v = *best;
        v = Voice{};
        v.active = true;
        v.track = track;
        v.note = note;
        v.kind = kind;
        v.vel = vel / 127.0f;
        v.held = true;
        v.freq = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        v.drum = kind == 4 ? drumFor(note) : -1;
        v.seed = (uint32_t)(note * 7919 + track * 104729 + counter++);
        v.pan = v.drum >= 0 ? 0.5f : 0.5f + (float)((track % 4) - 1.5) * 0.12f;   /* (drums in the middle: the kick was left) */
    }
    void noteOff(int track, int note)
    {
        for (auto &v : voices)
            if (v.active && v.held && v.track == track && v.note == note)
                v.held = false;
    }
    void allOff()
    {
        for (auto &v : voices)
            v.held = false;
    }
    void render(float *l, float *r, int n)
    {
        for (int i = 0; i < n; i++) {
            float sl = 0, sr2 = 0;
            for (auto &v : voices) {
                if (!v.active)
                    continue;
                float s = v.drum >= 0 ? drumSample(v) : synthSample(v);
                sl += s * (1.0f - v.pan);
                sr2 += s * v.pan;
            }
            l[i] += std::tanh(sl * 0.6f) * 0.7f;
            r[i] += std::tanh(sr2 * 0.6f) * 0.7f;
        }
    }

private:
    struct Voice {
        bool active = false, held = false;
        int track = 0, note = 60, kind = 1, drum = -1;
        float vel = 1, pan = 0.5f;
        double freq = 440, ph1 = 0, ph2 = 0, t = 0;
        float env = 0, fenv = 1, lp = 0, lp2 = 0, hp = 0;
        uint32_t seed = 1;
        long age = 0;
    };
    std::array<Voice, 24> voices{};
    double sr = 44100;
    uint32_t counter = 1;

    static int drumFor(int note)
    {
        if (note == 35 || note == 36) return 0;
        if (note == 38 || note == 40) return 1;
        if (note == 39) return 2;
        if (note == 42 || note == 44) return 3;
        if (note == 46) return 4;
        if (note == 41 || note == 43 || note == 45 || note == 47 || note == 48 || note == 50) return 5;
        if (note == 37) return 6;
        return 7;
    }
    float noise(Voice &v)
    {
        v.seed = v.seed * 1664525u + 1013904223u;
        return (float)((v.seed >> 9) * (1.0 / 4194304.0)) - 1.0f;
    }
    float synthSample(Voice &v)
    {
        const double dt = 1.0 / sr;
        v.age++;
        v.t += dt;
        /* amp: pluck and bass decay while held, the pad swells */
        float atk = v.kind == 2 ? 0.25f : 0.003f, dec = v.kind == 2 ? 2.5f : (v.kind == 3 ? 0.35f : 0.45f), sus = v.kind == 2 ? 0.8f : 0.15f,
              rel = v.kind == 2 ? 0.6f : 0.08f;
        if (v.held) {
            if (v.t < atk)
                v.env = (float)(v.t / atk);
            else
                v.env = sus + (v.env - sus) * (float)std::exp(-dt / dec * 4.0);
        } else {
            v.env *= (float)std::exp(-dt / rel * 5.0);
            if (v.env < 1e-4f)
                v.active = false;
        }
        v.fenv *= (float)std::exp(-dt * (v.kind == 3 ? 9.0 : 5.0));
        v.ph1 += v.freq * dt;
        v.ph2 += v.freq * (v.kind == 2 ? 1.006 : 0.996) * dt;
        v.ph1 -= std::floor(v.ph1);
        v.ph2 -= std::floor(v.ph2);
        float s = (float)(v.ph1 * 2.0 - 1.0) + (float)(v.ph2 * 2.0 - 1.0) * 0.7f;
        if (v.kind == 3)
            s = s * 0.6f + (v.ph1 < 0.5 ? 0.6f : -0.6f);
        double cutoff = v.kind == 2 ? 900.0 + 1400.0 * v.env : 300.0 + 6500.0 * v.fenv * v.vel;
        cutoff = std::fmin(cutoff, sr * 0.45);
        float a = (float)(1.0 - std::exp(-6.283185307 * cutoff / sr));
        v.lp += a * (s - v.lp);
        v.lp2 += a * (v.lp - v.lp2);
        return v.lp2 * v.env * v.vel * 0.28f;
    }
    float drumSample(Voice &v)
    {
        const double dt = 1.0 / sr;
        v.age++;
        v.t += dt;
        const double t = v.t;
        float s = 0, e = 0;
        switch (v.drum) {
        case 0: { /* kick */
            double f = 48.0 + 160.0 * std::exp(-t * 28.0);
            v.ph1 += f * dt;
            e = (float)std::exp(-t * 6.0);
            s = (float)std::sin(v.ph1 * 6.283185307) * e * 1.3f + (t < 0.004 ? noise(v) * 0.3f : 0.0f);
            if (t > 0.9) v.active = false;
            break;
        }
        case 1: { /* snare */
            v.ph1 += (185.0 + 60.0 * std::exp(-t * 40.0)) * dt;
            float n = noise(v);
            v.hp += 0.35f * (n - v.hp);
            s = (float)std::sin(v.ph1 * 6.283185307) * (float)std::exp(-t * 22.0) * 0.6f + (n - v.hp) * (float)std::exp(-t * 14.0) * 0.8f;
            if (t > 0.5) v.active = false;
            break;
        }
        case 2: { /* clap: three bursts and a tail */
            float n = noise(v);
            v.lp += 0.4f * (n - v.lp);
            float bp = n - v.lp;
            double k = std::fmod(t, 0.011);
            float burst = t < 0.033 ? (float)std::exp(-k * 300.0) : 0.0f;
            s = bp * (burst + (float)std::exp(-(t - 0.03 > 0 ? t - 0.03 : 0) * 18.0) * (t > 0.03 ? 0.7f : 0.0f)) * 0.9f;
            if (t > 0.5) v.active = false;
            break;
        }
        case 3:
        case 4: { /* hats */
            float n = noise(v);
            v.lp += 0.85f * (n - v.lp);
            float hpN = n - v.lp;
            s = hpN * (float)std::exp(-t * (v.drum == 3 ? 55.0 : 9.0)) * 0.55f;
            if (t > (v.drum == 3 ? 0.2 : 0.9)) v.active = false;
            break;
        }
        case 5: { /* tom */
            double f = v.freq * 0.5 + 60.0 * std::exp(-t * 18.0);
            v.ph1 += f * dt;
            s = (float)std::sin(v.ph1 * 6.283185307) * (float)std::exp(-t * 8.0) * 0.9f;
            if (t > 0.7) v.active = false;
            break;
        }
        case 6: { /* rim */
            v.ph1 += 1650.0 * dt;
            s = (float)std::sin(v.ph1 * 6.283185307) * (float)std::exp(-t * 90.0) * 0.6f + noise(v) * (float)std::exp(-t * 300.0) * 0.3f;
            if (t > 0.15) v.active = false;
            break;
        }
        default: { /* perc: a cowbell-ish pair of squares */
            v.ph1 += 545.0 * dt;
            v.ph2 += 815.0 * dt;
            float sq = ((v.ph1 - std::floor(v.ph1)) < 0.5 ? 1.0f : -1.0f) + ((v.ph2 - std::floor(v.ph2)) < 0.5 ? 1.0f : -1.0f);
            v.lp += 0.3f * (sq - v.lp);
            s = (sq - v.lp) * (float)std::exp(-t * 12.0) * 0.25f;
            if (t > 0.5) v.active = false;
            break;
        }
        }
        return s * v.vel * 0.5f;
    }
};
} // namespace tx
