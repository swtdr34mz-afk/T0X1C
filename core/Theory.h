/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* T0X1C - scales and chords: the grid's rows as notes of the scale, the chords of CHORD mode, harmonizing a note
 * to the chord another track plays. */
#include "Model.h"
#include <algorithm>
#include <vector>

namespace tx
{
struct ScaleMap {
    int root = 0, size = 12;
    int iv[12]{};
    ScaleMap() = default;
    ScaleMap(int rootNote, int scale) : root(rootNote % 12) { size = scaleNotes(scale, iv); }
    /* scale index (0 = root at C-1 octave 0 ...) to a MIDI note */
    int note(int idx) const
    {
        int o = idx >= 0 ? idx / size : -((-idx + size - 1) / size);
        int d = idx - o * size;
        return root + o * 12 + iv[d];
    }
    /* the scale index of the nearest scale note at or below n */
    int index(int n) const
    {
        int o = (n - root) >= 0 ? (n - root) / 12 : -((root - n + 11) / 12);
        int pc = n - root - o * 12;
        int d = 0;
        for (int i = 0; i < size; i++)
            if (iv[i] <= pc)
                d = i;
        return o * size + d;
    }
    bool contains(int n) const
    {
        int pc = ((n - root) % 12 + 12) % 12;
        for (int i = 0; i < size; i++)
            if (iv[i] == pc)
                return true;
        return false;
    }
    int snap(int n) const
    {
        if (contains(n))
            return n;
        int lo = note(index(n)), hi = note(index(n) + 1);
        return (n - lo) <= (hi - n) ? lo : hi;
    }
};

/* the notes of a chord step (root = note[0], already transposed): into out, returns how many */
inline int chordNotes(const Step &s, int rootNote, const ScaleMap &sc, int *out)
{
    int n = 0;
    auto stack = [&](int count) {
        int i = sc.index(rootNote);
        int base = sc.note(i);
        int off = rootNote - base;   /* (a root off the scale stays where it is) */
        for (int k = 0; k < count; k++)
            out[n++] = sc.note(i + 2 * k) + off;
    };
    auto fixed = [&](std::initializer_list<int> iv) {
        for (int v : iv)
            out[n++] = rootNote + v;
    };
    switch (s.chord) {
    case ChordType::Auto3: if (sc.size >= 7) stack(3); else fixed({0, 7, 12}); break;
    case ChordType::Auto4: if (sc.size >= 7) stack(4); else fixed({0, 7, 12, 19}); break;
    case ChordType::Auto5: if (sc.size >= 7) stack(5); else fixed({0, 7, 12, 19, 24}); break;
    case ChordType::Maj: fixed({0, 4, 7}); break;
    case ChordType::Min: fixed({0, 3, 7}); break;
    case ChordType::Dim: fixed({0, 3, 6}); break;
    case ChordType::Aug: fixed({0, 4, 8}); break;
    case ChordType::Sus2: fixed({0, 2, 7}); break;
    case ChordType::Sus4: fixed({0, 5, 7}); break;
    case ChordType::Dom7: fixed({0, 4, 7, 10}); break;
    case ChordType::Maj7: fixed({0, 4, 7, 11}); break;
    case ChordType::Min7: fixed({0, 3, 7, 10}); break;
    case ChordType::Min9: fixed({0, 3, 7, 10, 14}); break;
    case ChordType::Add9: fixed({0, 4, 7, 14}); break;
    case ChordType::Power: fixed({0, 7, 12}); break;
    default: fixed({0}); break;
    }
    /* inversions: the lowest notes an octave up */
    for (int k = 0; k < s.inversion && k < n - 1; k++) {
        std::sort(out, out + n);
        out[0] += 12;
    }
    std::sort(out, out + n);
    /* spread: open (every second note an octave up), wide (the root an octave down too) */
    if (s.spread >= 1 && n >= 3)
        for (int k = 1; k < n; k += 2)
            out[k] += 12;
    if (s.spread >= 2 && n >= 2)
        out[0] -= 12;
    std::sort(out, out + n);
    for (int k = 0; k < n; k++)
        out[k] = std::clamp(out[k], 0, 127);
    return n;
}

/* the chord's name as people read it ("Am7"), from its notes */
inline std::string chordLabel(const int *notes, int n)
{
    if (n <= 0)
        return "";
    static const char *nm[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    std::vector<int> pcs;
    for (int i = 0; i < n; i++)
        pcs.push_back(notes[i] % 12);
    std::sort(pcs.begin(), pcs.end());
    pcs.erase(std::unique(pcs.begin(), pcs.end()), pcs.end());
    struct Q { std::vector<int> iv; const char *suf; };
    static const Q qs[] = {{{0, 4, 7, 11}, "maj7"}, {{0, 3, 7, 10}, "m7"}, {{0, 4, 7, 10}, "7"}, {{0, 3, 6, 10}, "m7b5"},
                           {{0, 4, 7}, ""}, {{0, 3, 7}, "m"}, {{0, 3, 6}, "dim"}, {{0, 4, 8}, "aug"}, {{0, 2, 7}, "sus2"},
                           {{0, 5, 7}, "sus4"}, {{0, 7}, "5"}, {{0, 2, 3, 7, 10}, "m9"}, {{0, 2, 4, 7, 11}, "maj9"},
                           {{0, 2, 4, 7}, "add9"}, {{0, 2, 3, 7}, "madd9"}};
    int bass = notes[0] % 12;
    for (int r : pcs)
        for (auto &q : qs) {
            std::vector<int> want;
            for (int v : q.iv)
                want.push_back((r + v) % 12);
            std::sort(want.begin(), want.end());
            if (want == pcs) {
                std::string s = std::string(nm[r]) + q.suf;
                if (bass != r)
                    s += std::string("/") + nm[bass];
                return s;
            }
        }
    return std::string(nm[bass]) + "?";
}

/* harmonize: n moved to the nearest tone of the chord (pitch classes in pcMask) */
inline int harmonize(int n, uint16_t pcMask)
{
    if (pcMask == 0)
        return n;
    for (int d = 0; d < 12; d++) {
        if (pcMask & (1 << ((n - d + 120) % 12)))
            return n - d >= 0 ? n - d : n;
        if (pcMask & (1 << ((n + d) % 12)))
            return n + d <= 127 ? n + d : n;
    }
    return n;
}
} // namespace tx
