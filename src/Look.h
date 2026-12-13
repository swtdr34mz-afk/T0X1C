/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "SwtdGlass.h"
/* T0X1C - how it looks: flat. Black ground, solid colour blocks with rounded "elbows" framing the sections, tall
 * condensed type sitting low and right in its block. No textures, no shading, no glow: the colour is the information.
 * Every track has its own colour; it runs through its block, its pads, the encoders' bars and the overview.
 * (The idea of the frames is borrowed from 90s sci-fi consoles; the palette, shapes and layout are T0X1C's own.) */
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace look
{
namespace col
{
inline const juce::Colour bg{0xff0b0c0e}, tile{0xff121419}, tileHi{0xff181b22}, off{0xff15181d}, offDeep{0xff0c0d11}, rule{0xff17414b};
inline const juce::Colour lime{0xff00d4ff}, lilac{0xffb3a6f2}, sand{0xffe9d8a6}, sky{0xff86b6f2}, coral{0xfff28a62}, rose{0xffcf8fa2},
    teal{0xff63ccb8}, steel{0xff8f98ab}, red{0xffff5a4e};
inline const juce::Colour text{0xffe9eef0}, textDim{0xff8a929c}, ink{0xffe9eef0};   /* (glass: text on the lit blocks is light) */
/* (the names the panel's code uses) */
inline const juce::Colour toxic = lime, toxicHot = juce::Colour(0xff9ff0ff), amber = sand, white = text, legend = text, legendDim = textDim;
inline const juce::Colour oled = lime, oledDim = steel, oledBg = bg;
inline const juce::Colour brand{0xff00d1e0};   /* (SWTD cyan: the brand mark only) */
} // namespace col

/* each track's colour */
inline juce::Colour track(int t)
{
    static const juce::Colour c[8] = {col::coral, col::lime, col::lilac, col::sky, col::sand, col::teal, col::rose, col::steel};
    return c[(t % 8 + 8) % 8];
}
/* a colour's quiet version (a block not chosen) */
inline juce::Colour dim(juce::Colour c) { return c.withMultipliedBrightness(0.6f); }
/* an action key's colour (no state: a little quieter than a chosen one) */
inline juce::Colour quiet(juce::Colour c) { return c.withMultipliedBrightness(0.8f); }

struct Fonts {
    juce::Typeface::Ptr semi, bold, xbold, mono;
    juce::Font f(juce::Typeface::Ptr t, float h) const { return juce::Font(juce::FontOptions(t).withHeight(h)); }
    juce::Font label(float h) const { return f(bold, h); }
    juce::Font text(float h) const { return f(semi, h); }
    juce::Font heavy(float h) const { return f(xbold, h); }
    juce::Font lcd(float h) const { return f(mono, h); }
};

/* a glass block: dark, its colour lit through and glowing at the edge (a chosen one brighter than a quiet one) */
inline void block(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour c, float radius = 8.0f)
{
    juce::Path p;
    p.addRoundedRectangle(r.reduced(1.0f), juce::jmin(radius, r.getHeight() * 0.5f, r.getWidth() * 0.5f));
    const float lit = c.getBrightness();
    if (lit < 0.3f) {   /* a dark one (an empty key, a tile): a faint cyan edge so it is there */
        g.setColour(juce::Colour(0xff121419).withAlpha(0.8f));
        g.fillPath(p);
        g.setColour(swtd::glass::CYAN.withAlpha(0.28f));
        g.strokePath(p, juce::PathStrokeType(1.0f));
        return;
    }
    g.setColour(c.withAlpha(0.06f + 0.22f * lit * lit));
    g.fillPath(p);
    swtd::glass::glowStroke(g, p, c.withAlpha(0.35f + 0.6f * lit), 1.0f + 0.6f * lit);
}

/* a label low and right in its block (the console way) */
inline void tag(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, const juce::Font &f, juce::Colour c,
                juce::Justification j = juce::Justification::bottomRight, float padX = 10.0f, float padY = 5.0f)
{
    g.setFont(f);
    g.setColour(c);
    g.drawFittedText(s, r.reduced(padX, padY).toNearestInt(), j, 2, 0.85f);
}

/* the elbow: a bar along the top that turns down into a column (left = true: the column is on the left) */
inline juce::Path elbow(float colX0, float colX1, float barX, float y, float barH, float colBottom, float outerR, float innerR, bool left)
{
    juce::Path p;
    if (left) {
        p.startNewSubPath(colX0, colBottom);
        p.lineTo(colX0, y + outerR);
        p.quadraticTo(colX0, y, colX0 + outerR, y);
        p.lineTo(barX, y);
        p.lineTo(barX, y + barH);
        p.lineTo(colX1 + innerR, y + barH);
        p.quadraticTo(colX1, y + barH, colX1, y + barH + innerR);
        p.lineTo(colX1, colBottom);
    } else {
        p.startNewSubPath(colX1, colBottom);
        p.lineTo(colX1, y + outerR);
        p.quadraticTo(colX1, y, colX1 - outerR, y);
        p.lineTo(barX, y);
        p.lineTo(barX, y + barH);
        p.lineTo(colX0 - innerR, y + barH);
        p.quadraticTo(colX0, y + barH, colX0, y + barH + innerR);
        p.lineTo(colX0, colBottom);
    }
    p.closeSubPath();
    return p;
}

/* a key: colour c; state: 1 chosen (full colour), 0 not (dark, coloured text), -1 an action (quiet colour) */
inline void key(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &s, const Fonts &f, juce::Colour c, float state, bool down,
                float fontH, float radius = 8.0f)
{
    juce::Colour fill, ink;
    if (down) {
        fill = c.brighter(0.35f);
        ink = col::ink;
    } else if (state < 0) {
        fill = quiet(c);
        ink = col::ink;
    } else if (state >= 0.5f) {
        fill = c;
        ink = col::ink;
    } else if (state > 0.01f) {   /* (half: something there, not chosen) */
        fill = dim(c);
        ink = col::ink;
    } else {
        fill = col::off;
        ink = c;
    }
    block(g, r, fill, radius);
    tag(g, s, r, f.label(fontH), ink);
}
} // namespace look
