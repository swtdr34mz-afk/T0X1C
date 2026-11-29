/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* T0X1C - how it looks: a slab of dark anodised aluminium lit by a lamp to the upper left, silicone pads with a toxic
 * green glow, knurled encoders, rubber keys with LEDs, an OLED behind glass. Every pad, knob and key gets a seed of
 * its own: a little brighter here, a highlight a few degrees off there - no two are quite alike. The dust is in the
 * panel's surface (drawn with it, under everything on it); the one smudge is on the display's glass. */
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace look
{
namespace col
{
inline const juce::Colour body{0xff17191b}, bodyHi{0xff22252a}, bodyLo{0xff0d0e10}, well{0xff08090a};
inline const juce::Colour toxic{0xffa8ff1c}, toxicHot{0xffe4ff8a}, toxicDim{0xff2c4a06};
inline const juce::Colour amber{0xffffb21c}, amberDim{0xff4a3206}, red{0xffff3b2f}, white{0xffeef2ea};
inline const juce::Colour legend{0xffc9cec4}, legendDim{0xff7c837a}, engrave{0xff8e958b};
inline const juce::Colour oled{0xffb9ff5c}, oledDim{0xff4f7a1d}, oledBg{0xff020302};
inline const juce::Colour brand{0xff00d1e0};   /* (SWTD cyan: the brand mark only) */
} // namespace col

struct Fonts {
    juce::Typeface::Ptr semi, bold, xbold, mono;
    juce::Font f(juce::Typeface::Ptr t, float h) const { return juce::Font(juce::FontOptions(t).withHeight(h)); }
    juce::Font label(float h) const { return f(bold, h); }
    juce::Font text(float h) const { return f(semi, h); }
    juce::Font heavy(float h) const { return f(xbold, h); }
    juce::Font lcd(float h) const { return f(mono, h); }
};

/* a small random generator for the look (the same seed: the same "accident") */
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) {}
    float next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (s >> 8) * (1.0f / 16777216.0f);
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

/* text pressed into the metal: a dark edge above, a light one below, the letters a shade lighter than the metal */
inline void engraved(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, const juce::Font &f,
                     juce::Justification j = juce::Justification::centredLeft, juce::Colour c = col::engrave)
{
    g.setFont(f);
    g.setColour(juce::Colours::black.withAlpha(0.75f));
    g.drawText(s, r.translated(0, -1.0f), j, false);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawText(s, r.translated(0, 1.2f), j, false);
    g.setColour(c);
    g.drawText(s, r, j, false);
}

/* the panel: aluminium, brushed, lit; screws; the wells the parts sit in; dust */
inline void drawBody(juce::Graphics &g, juce::Rectangle<float> r, float lampX, float lampY)
{
    juce::Path body;
    body.addRoundedRectangle(r, 22.0f);
    /* (the shadow of the slab on the desk) */
    for (int i = 0; i < 8; i++) {
        g.setColour(juce::Colours::black.withAlpha(0.06f));
        g.fillRoundedRectangle(r.translated(0, 4.0f + i * 1.5f).expanded(2.0f + i * 1.2f), 26.0f);
    }
    juce::ColourGradient base(col::bodyHi, lampX, lampY, col::bodyLo, r.getRight(), r.getBottom(), true);
    base.addColour(0.45, col::body);
    g.setGradientFill(base);
    g.fillPath(body);
    /* the brushing: fine horizontal lines, each its own brightness */
    {
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(body);
        Rng rr(77);
        for (float y = r.getY(); y < r.getBottom(); y += 1.0f) {
            float a = rr.range(0.0f, 0.035f);
            g.setColour((rr.next() < 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha(a));
            float x0 = r.getX() + rr.range(-200.0f, 200.0f);
            g.drawHorizontalLine((int)y, x0, x0 + r.getWidth() * rr.range(0.4f, 1.2f));
        }
        /* the lamp: a soft broad light, strongest up left, falling off */
        juce::ColourGradient lamp(juce::Colours::white.withAlpha(0.075f), lampX, lampY, juce::Colours::transparentWhite, lampX + r.getWidth() * 0.55f,
                                  lampY + r.getHeight() * 0.7f, true);
        g.setGradientFill(lamp);
        g.fillRect(r);
        /* dust: tiny specks in the surface, a few fibres */
        Rng d(4242);
        for (int i = 0; i < 520; i++) {
            float x = d.range(r.getX(), r.getRight()), y = d.range(r.getY(), r.getBottom()), s = d.range(0.4f, 1.5f);
            g.setColour(juce::Colour(0xffd8dccf).withAlpha(d.range(0.05f, 0.22f)));
            g.fillEllipse(x, y, s, s);
        }
        for (int i = 0; i < 9; i++) {
            float x = d.range(r.getX(), r.getRight()), y = d.range(r.getY(), r.getBottom());
            juce::Path fib;
            fib.startNewSubPath(x, y);
            fib.cubicTo(x + d.range(-6, 6), y + d.range(-6, 6), x + d.range(-10, 10), y + d.range(-8, 8), x + d.range(-14, 14), y + d.range(-10, 10));
            g.setColour(juce::Colour(0xffcfd3c6).withAlpha(0.10f));
            g.strokePath(fib, juce::PathStrokeType(0.5f));
        }
        /* worn edges: the anodising a touch lighter where hands go */
        g.setColour(juce::Colours::white.withAlpha(0.018f));
        g.fillRoundedRectangle(r.withHeight(120.0f).withY(r.getBottom() - 120.0f).reduced(60.0f, 0), 30.0f);
    }
    /* the bevel */
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawRoundedRectangle(r.reduced(1.0f), 21.0f, 1.2f);
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.drawRoundedRectangle(r, 22.0f, 1.5f);
}

inline void drawScrew(juce::Graphics &g, juce::Point<float> c, float rad, uint32_t seed)
{
    Rng rr(seed);
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillEllipse(c.x - rad - 1.5f, c.y - rad - 0.5f, rad * 2 + 3, rad * 2 + 3);
    juce::ColourGradient m(juce::Colour(0xff9aa09a), c.x - rad * 0.6f, c.y - rad * 0.7f, juce::Colour(0xff2a2d2c), c.x + rad, c.y + rad, true);
    g.setGradientFill(m);
    g.fillEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2);
    /* the hex socket, each screw turned its own way */
    float a = rr.range(0.0f, 1.0472f);
    juce::Path hex;
    for (int k = 0; k < 6; k++) {
        float ang = a + k * 1.0472f;
        juce::Point<float> p(c.x + std::cos(ang) * rad * 0.48f, c.y + std::sin(ang) * rad * 0.48f);
        if (k == 0)
            hex.startNewSubPath(p);
        else
            hex.lineTo(p);
    }
    hex.closeSubPath();
    g.setColour(juce::Colour(0xff0b0c0c));
    g.fillPath(hex);
    g.setColour(juce::Colours::white.withAlpha(0.15f));
    g.drawEllipse(c.x - rad + 0.5f, c.y - rad + 0.5f, rad * 2 - 1, rad * 2 - 1, 0.6f);
}

/* a recess the parts sit in (the grid, the track keys) */
inline void drawWell(juce::Graphics &g, juce::Rectangle<float> r, float corner = 10.0f)
{
    g.setColour(col::well.withAlpha(0.85f));
    g.fillRoundedRectangle(r, corner);
    juce::ColourGradient in(juce::Colours::black.withAlpha(0.7f), r.getX(), r.getY(), juce::Colours::transparentBlack, r.getX(), r.getY() + 14.0f, false);
    g.setGradientFill(in);
    g.fillRoundedRectangle(r, corner);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawRoundedRectangle(r.translated(0, 1.0f), corner, 1.0f);
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(r, corner, 1.0f);
}

/* the glow a lit part throws onto the panel around it */
inline void glow(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour c, float amount)
{
    if (amount <= 0.01f)
        return;
    auto cen = r.getCentre();
    float rad = juce::jmax(r.getWidth(), r.getHeight()) * 0.95f;
    juce::ColourGradient gg(c.withAlpha(0.32f * amount), cen.x, cen.y, c.withAlpha(0.0f), cen.x + rad, cen.y, true);
    g.setGradientFill(gg);
    g.fillEllipse(cen.x - rad, cen.y - rad, rad * 2, rad * 2);
}

/* a silicone pad: light (0..1) from below in colour c, the playhead (amber) on top of it */
inline void drawPad(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour c, float light, float head, uint32_t seed, bool down = false)
{
    Rng rr(seed);
    const float corner = rr.range(5.5f, 7.0f);
    const float tint = rr.range(-0.05f, 0.05f);
    if (down)
        r = r.reduced(1.0f).translated(0, 1.0f);
    /* the pad's own shadow in its socket */
    g.setColour(juce::Colours::black.withAlpha(0.75f));
    g.fillRoundedRectangle(r.translated(0, 2.0f).expanded(1.0f), corner + 1);
    juce::Colour off = juce::Colour(0xff2a2e2b).brighter(tint);
    juce::Colour lit = light > 0 ? off.interpolatedWith(c, juce::jlimit(0.0f, 1.0f, 0.35f + light * 0.65f)) : off;
    if (head > 0)
        lit = lit.interpolatedWith(col::amber, head * (light > 0 ? 0.45f : 0.6f));
    float L = juce::jmax(light, head * 0.7f);
    juce::ColourGradient body(lit.brighter(0.25f + L * 0.4f), r.getCentreX(), r.getCentreY() - r.getHeight() * 0.1f, lit.darker(0.35f),
                              r.getRight(), r.getBottom(), true);
    g.setGradientFill(body);
    g.fillRoundedRectangle(r, corner);
    if (L > 0.05f) {   /* (the hot core: light through thinner silicone in the middle) */
        auto core = r.reduced(r.getWidth() * 0.22f, r.getHeight() * 0.22f);
        juce::ColourGradient cg(lit.brighter(0.9f).withAlpha(0.55f * L), core.getCentreX(), core.getCentreY(), lit.withAlpha(0.0f), core.getRight() + 4,
                                core.getCentreY(), true);
        g.setGradientFill(cg);
        g.fillRoundedRectangle(core.expanded(4.0f), corner);
    }
    /* the top's sheen from the lamp (up left), a little different on every pad */
    juce::ColourGradient sheen(juce::Colours::white.withAlpha(rr.range(0.08f, 0.14f)), r.getX() + r.getWidth() * rr.range(0.15f, 0.3f), r.getY(),
                               juce::Colours::transparentWhite, r.getX() + r.getWidth() * 0.6f, r.getY() + r.getHeight() * 0.55f, false);
    g.setGradientFill(sheen);
    g.fillRoundedRectangle(r.reduced(1.5f), corner - 1);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawRoundedRectangle(r, corner, 1.0f);
}

/* a knurled aluminium encoder, value 0..1 on its LED ring (-1: none) */
inline void drawEncoder(juce::Graphics &g, juce::Rectangle<float> box, float value, float angle, uint32_t seed, bool hover)
{
    Rng rr(seed);
    auto c = box.getCentre();
    const float R = juce::jmin(box.getWidth(), box.getHeight()) * 0.5f;
    const float ring = R, cap = R * 0.72f;
    /* the LED ring: 21 dots */
    for (int k = 0; k < 21; k++) {
        float t = k / 20.0f;
        float a = juce::MathConstants<float>::pi * (1.25f - 1.5f * t);
        juce::Point<float> p(c.x + std::cos(a) * ring * 0.93f, c.y - std::sin(a) * ring * 0.93f);
        bool on = value >= 0 && t <= value + 1e-4f;
        g.setColour(on ? col::toxic : juce::Colour(0xff151a10));
        g.fillEllipse(p.x - 2.1f, p.y - 2.1f, 4.2f, 4.2f);
        if (on) {
            g.setColour(col::toxic.withAlpha(0.22f));
            g.fillEllipse(p.x - 4.5f, p.y - 4.5f, 9.0f, 9.0f);
        }
    }
    /* shadow, skirt, knurled side, the turned top */
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillEllipse(c.x - cap - 1, c.y - cap + 2.5f, cap * 2 + 2, cap * 2 + 2);
    juce::ColourGradient side(juce::Colour(0xff8d938e), c.x - cap, c.y - cap, juce::Colour(0xff1d201f), c.x + cap, c.y + cap, false);
    g.setGradientFill(side);
    g.fillEllipse(c.x - cap, c.y - cap, cap * 2, cap * 2);
    const int teeth = 36;
    for (int k = 0; k < teeth; k++) {
        float a = angle + k * juce::MathConstants<float>::twoPi / teeth;
        float lit = 0.5f + 0.5f * std::cos(a + 2.35f);
        g.setColour(juce::Colour(0xff000000).withAlpha(0.35f + 0.25f * (1 - lit)));
        g.drawLine(c.x + std::cos(a) * cap * 0.86f, c.y + std::sin(a) * cap * 0.86f, c.x + std::cos(a) * cap, c.y + std::sin(a) * cap, 1.1f);
    }
    const float top = cap * 0.8f;
    juce::ColourGradient tg(juce::Colour(0xffc3c8c1).brighter(rr.range(-0.06f, 0.06f)), c.x - top * 0.7f, c.y - top * 0.8f, juce::Colour(0xff3d4240),
                            c.x + top, c.y + top, true);
    g.setGradientFill(tg);
    g.fillEllipse(c.x - top, c.y - top, top * 2, top * 2);
    /* turned rings on the top */
    for (float rad = top * 0.15f; rad < top; rad += 1.3f) {
        g.setColour((((int)(rad * 10) % 3) == 0 ? juce::Colours::white : juce::Colours::black).withAlpha(0.045f));
        g.drawEllipse(c.x - rad, c.y - rad, rad * 2, rad * 2, 0.7f);
    }
    /* the lamp's highlight on the top, a few degrees different on each */
    float ha = rr.range(-0.25f, 0.25f) - 2.3f;
    juce::Path hl;
    hl.addCentredArc(c.x, c.y, top * 0.78f, top * 0.78f, 0.0f, ha - 0.5f, ha + 0.5f, true);
    g.setColour(juce::Colours::white.withAlpha(0.28f));
    g.strokePath(hl, juce::PathStrokeType(top * 0.16f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    /* the pointer */
    juce::Point<float> a0(c.x + std::cos(angle) * top * 0.25f, c.y + std::sin(angle) * top * 0.25f);
    juce::Point<float> a1(c.x + std::cos(angle) * top * 0.9f, c.y + std::sin(angle) * top * 0.9f);
    g.setColour(juce::Colour(0xff111312));
    g.drawLine({a0, a1}, 2.6f);
    g.setColour(juce::Colours::white.withAlpha(0.3f));
    g.drawLine({a0.translated(0.6f, 0.6f), a1.translated(0.6f, 0.6f)}, 0.8f);
    if (hover) {
        g.setColour(col::toxic.withAlpha(0.18f));
        g.drawEllipse(c.x - cap - 2, c.y - cap - 2, cap * 2 + 4, cap * 2 + 4, 1.5f);
    }
}

/* a rubber key with its LED strip; led: the LED's colour, on: lit */
inline void drawKey(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &text, const Fonts &f, juce::Colour led, float on, uint32_t seed,
                    bool down, float fontH = 15.0f, bool blink = false)
{
    Rng rr(seed);
    if (down)
        r = r.translated(0, 1.2f);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.fillRoundedRectangle(r.translated(0, down ? 1.0f : 2.5f).expanded(1.0f), 7.0f);
    juce::Colour k = juce::Colour(0xff26292b).brighter(rr.range(-0.05f, 0.05f));
    juce::ColourGradient kg(k.brighter(0.25f), r.getX(), r.getY(), k.darker(0.4f), r.getX(), r.getBottom(), false);
    g.setGradientFill(kg);
    g.fillRoundedRectangle(r, 6.0f);
    juce::ColourGradient sh(juce::Colours::white.withAlpha(rr.range(0.05f, 0.09f)), r.getX(), r.getY(), juce::Colours::transparentWhite, r.getX(),
                            r.getY() + r.getHeight() * 0.5f, false);
    g.setGradientFill(sh);
    g.fillRoundedRectangle(r.reduced(1.0f), 5.0f);
    g.setColour(juce::Colours::black.withAlpha(0.65f));
    g.drawRoundedRectangle(r, 6.0f, 1.0f);
    /* the LED strip along the top */
    auto ledR = r.removeFromTop(7.0f).reduced(r.getWidth() * 0.18f, 2.0f).translated(0, 3.0f);
    float L = blink ? on * 0.6f : on;
    g.setColour(L > 0 ? led.withAlpha(0.35f + 0.65f * L) : juce::Colour(0xff101210));
    g.fillRoundedRectangle(ledR, 1.5f);
    if (L > 0) {
        glow(g, ledR.expanded(6.0f, 3.0f), led, L * 0.9f);
        g.setColour(led.brighter(0.6f).withAlpha(L));
        g.fillRoundedRectangle(ledR.reduced(ledR.getWidth() * 0.2f, 0.8f), 1.0f);
    }
    g.setFont(f.label(fontH));
    g.setColour(L > 0.5f ? col::white : col::legend);
    g.drawFittedText(text, r.reduced(4.0f, 0).toNearestInt(), juce::Justification::centred, 2, 0.8f);
}

/* the display's glass on top of what it shows: a reflection of the lamp (only partly visible), one smudge */
inline void drawGlass(juce::Graphics &g, juce::Rectangle<float> r)
{
    juce::Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(r.toNearestInt());
    juce::Path band;
    band.startNewSubPath(r.getX() + r.getWidth() * 0.08f, r.getY());
    band.lineTo(r.getX() + r.getWidth() * 0.30f, r.getY());
    band.lineTo(r.getX() + r.getWidth() * 0.12f, r.getBottom());
    band.lineTo(r.getX() - r.getWidth() * 0.06f, r.getBottom());
    band.closeSubPath();
    juce::ColourGradient bg(juce::Colours::white.withAlpha(0.075f), r.getX(), r.getY(), juce::Colours::white.withAlpha(0.0f), r.getX() + r.getWidth() * 0.2f,
                            r.getY() + r.getHeight() * 0.9f, false);
    g.setGradientFill(bg);
    g.fillPath(band);
    /* the lamp itself, a small soft blob in the corner of the glass */
    juce::ColourGradient lamp(juce::Colours::white.withAlpha(0.10f), r.getX() + r.getWidth() * 0.16f, r.getY() + 8, juce::Colours::transparentWhite,
                              r.getX() + r.getWidth() * 0.16f + 60, r.getY() + 8, true);
    g.setGradientFill(lamp);
    g.fillEllipse(r.getX() + r.getWidth() * 0.16f - 60, r.getY() - 52, 120, 120);
    /* a thumb's smudge, lower right: only seen where the light catches it */
    Rng rr(9);
    auto c = juce::Point<float>(r.getRight() - r.getWidth() * 0.18f, r.getBottom() - r.getHeight() * 0.28f);
    for (int k = 0; k < 14; k++) {
        float rad = 20.0f + k * 1.7f;
        juce::Path arc;
        arc.addCentredArc(c.x, c.y, rad * 1.25f, rad, 0.35f, -2.4f + rr.range(-0.1f, 0.1f), -0.9f + rr.range(-0.1f, 0.1f), true);
        g.setColour(juce::Colours::white.withAlpha(0.018f));
        g.strokePath(arc, juce::PathStrokeType(0.9f));
    }
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
}
} // namespace look
