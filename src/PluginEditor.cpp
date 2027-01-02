/* SPDX-License-Identifier: MPL-2.0 */
#include "PluginEditor.h"
#include "SwtdGesture.h"
#include "BinaryData.h"
#include "Br41nrodLink.h"
#include "Look.h"
#include "WindowSize.h"
#include "../core/Theory.h"
#include <bitset>

using namespace tx;
namespace col = look::col;
using R = juce::Rectangle<float>;

/* ============================================================================ the panel's places === */
namespace place
{
const R body{16, 96, 1648, 928};
const R tracks{40, 128, 262, 640};
const R display{320, 128, 870, 190};
const R soft{320, 326, 870, 38};
const R labels{320, 374, 34, 394};
const R grid{358, 374, 832, 394};
const R tabs{1210, 128, 430, 36};
const R encoders{1210, 172, 430, 416};
const R views{1210, 600, 430, 168};
const R perform{40, 794, 262, 200};
const R row1{320, 794, 870, 90};
const R row2{320, 904, 870, 90};
const R transport{1210, 794, 430, 200};
} // namespace place

enum class Page { Track, Step, Gen, Mod, Setup };
enum class View { Notes, Vel, Gate, Prob, Ratch, Accum, Micro, Mod, Perf };

struct Slot {
    juce::String label;
    std::function<juce::String()> value;
    std::function<void(int)> delta;
    std::function<void()> reset;
    std::function<float()> norm;   /* 0..1 for the LED ring, or -1 */
    std::function<void()> click;   /* a list: the menu */
    juce::String param;            /* automatable: the host's menu on right-click */
    bool undo = true;
};

class Key;
class Encoder;
class Grid;
class Display;
class TrackKey;
class PresetBox;
class DragMidi;

static juce::String drumName(int note)
{
    switch (note) {
    case 35: case 36: return "KICK";
    case 37: return "RIM";
    case 38: case 40: return "SNARE";
    case 39: return "CLAP";
    case 42: return "C HAT";
    case 44: return "P HAT";
    case 46: return "O HAT";
    case 41: case 43: return "LO TOM";
    case 45: case 47: return "MID TOM";
    case 48: case 50: return "HI TOM";
    case 49: case 57: return "CRASH";
    case 51: case 59: return "RIDE";
    case 54: return "TAMB";
    case 56: return "COWBELL";
    case 70: return "MARACA";
    case 75: return "CLAVES";
    default: return juce::String(noteName(note));
    }
}

/* ============================================================================ the panel === */
class T0x1cPanel : public juce::Component, private juce::Timer
{
public:
    explicit T0x1cPanel(T0x1cProcessor &p);
    ~T0x1cPanel() override;
    void paint(juce::Graphics &) override;
    void resized() override {}

    T0x1cProcessor &proc;
    look::Fonts fonts;
    std::unique_ptr<juce::Component> phone;

    /* what the panel shows */
    Page page = Page::Step;
    View view = View::Notes;
    int stepPage = 0, selLane = 0, modLane = 0;
    std::bitset<kSteps> sel;
    bool storeArmed = false, exportAll = false;
    int exportBars = 4;
    Pattern clip;
    bool hasClip = false;
    int genHits = 5, genSteps = 16, genRot = 0, genDensity = 65, genRange = 8, mutateAmt = 30, drumStyle = 0, prog = 0;
    juce::String msg;
    double msgUntil = 0;
    std::array<float, kTracks> flashLevel{};
    std::array<int, kTracks> flashSeen{};
    std::array<float, kLanes> laneLevel{};
    std::array<int, kLanes> laneSeen{};
    float inputLevel = 0;
    int inputSeen = 0;
    int seenChange = -1;
    juce::Array<br41nrod::Device> devices;

    Track &trk() { return proc.project().tracks[(size_t)proc.selected.load()]; }
    int ti() const { return proc.selected.load(); }
    Pattern &pat() { return trk().pat(); }
    ScaleMap scale() { return ScaleMap(proc.project().root, proc.project().scale); }
    int laneNow() { return trk().mode == Mode::Drum ? selLane : 0; }
    void say(const juce::String &s, double seconds = 4.0)
    {
        msg = s;
        msgUntil = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
        repaintDynamic();
    }
    template <typename F> void edit(F &&f) { proc.edit(std::forward<F>(f), false); }
    template <typename F> void forSel(F &&f)
    {
        const int lane = laneNow();
        edit([&](Project &p) {
            Track &t = p.tracks[(size_t)ti()];
            for (int i = 0; i < kSteps; i++)
                if (sel[(size_t)i])
                    f(t.pat().lanes[(size_t)lane].steps[(size_t)i], i);
        });
    }
    Step *firstSel()
    {
        for (int i = 0; i < kSteps; i++)
            if (sel[(size_t)i])
                return &pat().lanes[(size_t)laneNow()].steps[(size_t)i];
        return nullptr;
    }
    int firstSelIndex() const
    {
        for (int i = 0; i < kSteps; i++)
            if (sel[(size_t)i])
                return i;
        return -1;
    }
    void selectTrack(int t);
    void fitView();          /* the grid's rows where the selected track's notes are */
    void setPage(Page p);
    void setView(View v);
    void rebuild();          /* the encoders and soft keys for the page */
    using SoftList = std::vector<std::pair<juce::String, std::function<void()>>>;
    void pageTrack(std::vector<Slot> &s, SoftList &soft);
    void pageStep(std::vector<Slot> &s, SoftList &soft);
    void pageGen(std::vector<Slot> &s, SoftList &soft);
    void pageMod(std::vector<Slot> &s, SoftList &soft);
    void pageSetup(std::vector<Slot> &s, SoftList &soft);
    void repaintDynamic();
    void saveUi();
    void loadUi();
    void showPresetMenu(juce::Component *c);
    void stepPreset(int d);
    void askSave();
    void askRename(int t);
    void showDeviceMenu(juce::Component *c, int t);
    juce::String paramText(const juce::String &id);
    float paramNorm(const juce::String &id);
    void paramDelta(const juce::String &id, int d);
    void paramReset(const juce::String &id);

    std::vector<std::unique_ptr<Key>> keys;          /* every key on the panel */
    std::vector<Key *> softKeys, tabKeys, viewKeys, pageKeys, patKeys, sceneKeys;
    std::vector<std::unique_ptr<Encoder>> encs;
    std::vector<std::unique_ptr<TrackKey>> trackKeys;
    std::unique_ptr<Grid> grid;
    std::unique_ptr<Display> display;
    std::unique_ptr<PresetBox> presetBox;
    std::unique_ptr<DragMidi> dragMidi;
    std::unique_ptr<juce::FileChooser> chooser;
    Key *addKey(R r, const juce::String &text, juce::Colour led, std::function<float()> on, std::function<void(const juce::ModifierKeys &)> click,
                const juce::String &tip = {}, float fontH = 15.0f);

private:
    juce::Image bg;
    float bgScale = 0;
    double flowPressed = 0;
    bool flowWas = false, lastPlaying = false;
    void timerCallback() override;
    void drawBackground(juce::Graphics &g);
};

/* ============================================================================ a key === */
class Key : public juce::Component, public juce::SettableTooltipClient
{
public:
    Key(T0x1cPanel &p, uint32_t s) : panel(p), seed(s) {}
    juce::String text;
    juce::Colour led = col::toxic;
    std::function<float()> on;
    std::function<bool()> blink;
    std::function<void(const juce::ModifierKeys &)> click;
    std::function<void()> press, release;   /* (momentary keys: FILL) */
    float fontH = 15.0f;
    float radius = 8.0f;
    float lastOn = -1;
    bool lastBlink = false;
    void poll()
    {
        float o = on ? on() : 0.0f;
        bool b = blink && blink() && (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        if (o != lastOn || b != lastBlink) {
            lastOn = o;
            lastBlink = b;
            repaint();
        }
    }
    void paint(juce::Graphics &g) override
    {
        float state = on ? on() : -1.0f;
        if (blink && blink())
            state = (juce::Time::getMillisecondCounter() / 250) % 2 == 0 ? 1.0f : 0.0f;
        look::key(g, getLocalBounds().toFloat().reduced(3.0f), text, panel.fonts, led, state, down, fontH * 1.3f, radius);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        down = true;
        repaint();
        if (press)
            press();
        if (e.mods.isPopupMenu() && click && !press)
            click(e.mods);
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        down = false;
        repaint();
        if (release)
            release();
        if (!e.mods.isPopupMenu() && click && contains(e.getPosition()) && !press)
            click(e.mods);
    }

private:
    T0x1cPanel &panel;
    uint32_t seed;
    bool down = false;
};

/* ============================================================================ an encoder === */
class Encoder : public juce::Component, public juce::SettableTooltipClient
{
public:
    Encoder(T0x1cPanel &p, uint32_t s) : panel(p), seed(s) {}
    Slot slot;
    void set(Slot s)
    {
        slot = std::move(s);
        repaint();
    }
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(5.0f);
        const bool live = (bool)slot.delta;
        look::block(g, r, live ? col::tile : col::offDeep, 10.0f);
        if (!live)
            return;
        const juce::Colour c = look::track(panel.ti());
        if (hover) {
            g.setColour(c.withAlpha(0.7f));
            g.drawRoundedRectangle(r.reduced(0.75f), 10.0f, 1.5f);
        }
        auto in = r.reduced(12.0f, 9.0f);
        auto top = in.removeFromTop(22.0f);
        g.setFont(panel.fonts.label(19.0f));
        g.setColour(col::textDim);
        g.drawFittedText(slot.label, top.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        float mx = top.getRight();
        if (slot.click) {   /* (a list: a small triangle, top right) */
            juce::Path tri;
            tri.addTriangle(mx - 12, top.getCentreY() - 3, mx, top.getCentreY() - 3, mx - 6, top.getCentreY() + 4);
            g.setColour(col::textDim);
            g.fillPath(tri);
            mx -= 20;
        }
        if (slot.param.isNotEmpty()) {   /* (automatable: a small square in the track's colour) */
            g.setColour(c);
            g.fillRect(R(mx - 8, top.getCentreY() - 4, 8, 8));
        }
        auto bar = in.removeFromBottom(5.0f);
        if (slot.value) {
            g.setFont(panel.fonts.heavy(40.0f));
            g.setColour(col::text);
            g.drawFittedText(slot.value(), in.toNearestInt(), juce::Justification::bottomRight, 1, 0.6f);
        }
        look::block(g, bar, col::rule, 2.5f);
        float v = slot.norm ? slot.norm() : -1.0f;
        if (v >= 0)
            look::block(g, bar.withWidth(juce::jmax(5.0f, bar.getWidth() * v)), c, 2.5f);
    }
    void mouseEnter(const juce::MouseEvent &) override
    {
        hover = true;
        repaint();
    }
    void mouseExit(const juce::MouseEvent &) override
    {
        hover = false;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (!slot.delta)
            return;
        if (e.mods.isPopupMenu()) {
            if (slot.param.isNotEmpty())
                if (auto *ed = findParentComponentOfClass<juce::AudioProcessorEditor>())
                    if (auto *host = ed->getHostContext())
                        if (auto menu = host->getContextMenuForParameter(panel.proc.param(slot.param))) {
                            menu->showNativeMenu(ed->getMouseXYRelative());
                            return;
                        }
            if (slot.reset) {
                juce::PopupMenu m;
                m.addItem(1, "Reset");
                m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [this, here = juce::Component::SafePointer<juce::Component>(this)](int r) {
                    if (r == 0 || here == nullptr) return;   /* (nothing chosen, or the window was closed under the open menu: this is gone) */
                    if (r == 1 && slot.reset)
                        slot.reset();
                    panel.repaintDynamic();
                });
            }
            return;
        }
        acc = 0;
        moved = false;
        if (slot.undo && slot.param.isEmpty())
            panel.proc.pushUndo();
        if (slot.param.isNotEmpty())
            if (auto *p = panel.proc.param(slot.param))
                swtd::gestureBegin(p);
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!slot.delta || e.mods.isPopupMenu())
            return;
        float dy = (float)(-e.getDistanceFromDragStartY()) - acc * pix(e);
        int d = (int)(dy / pix(e));
        if (d != 0) {
            moved = true;
            acc += (float)d;
            apply(d);
        }
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!slot.delta || e.mods.isPopupMenu())
            return;
        if (slot.param.isNotEmpty())
            if (auto *p = panel.proc.param(slot.param))
                swtd::gestureEnd(p);
        if (!moved && slot.click && e.getNumberOfClicks() == 1)
            slot.click();
    }
    void mouseDoubleClick(const juce::MouseEvent &) override
    {
        if (slot.reset) {
            slot.reset();
            panel.repaintDynamic();
        }
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (!slot.delta)
            return;
        wheel += w.deltaY * (w.isReversed ? -1.0f : 1.0f) * 8.0f;
        int d = (int)wheel;
        if (d != 0) {
            wheel -= (float)d;
            apply(d);
        }
    }

private:
    T0x1cPanel &panel;
    uint32_t seed;
    bool hover = false, moved = false;
    float acc = 0, wheel = 0, spin = -0.6f;
    static float pix(const juce::MouseEvent &e) { return e.mods.isShiftDown() ? 14.0f : 6.0f; }
    void apply(int d)
    {
        slot.delta(d);
        spin += d * 0.12f;
        panel.repaintDynamic();
    }
};

/* ============================================================================ a track key === */
class TrackKey : public juce::Component, public juce::SettableTooltipClient
{
public:
    TrackKey(T0x1cPanel &p, int t) : panel(p), track(t) { setTooltip("Click: select. Double-click: rename. M / S: mute, solo."); }
    void paint(juce::Graphics &g) override
    {
        Track &tr = panel.proc.project().tracks[(size_t)track];
        auto r = getLocalBounds().toFloat().reduced(0.0f, 3.0f);
        const bool selected = panel.ti() == track;
        const juce::Colour c = tr.mute ? col::steel.withMultipliedBrightness(0.6f) : look::track(track);
        look::block(g, r, selected ? c : look::dim(c), 6.0f);
        /* a note played: the small square top left lights */
        float fl = panel.flashLevel[(size_t)track];
        g.setColour(col::ink.withAlpha(0.35f + 0.65f * fl));
        g.fillRect(R(r.getX() + 10, r.getY() + 9, 9, 9));
        g.setFont(panel.fonts.heavy(44.0f));
        g.setColour(col::ink);
        g.drawText(juce::String(track + 1).paddedLeft('0', 2), R(r.getX() + 24, r.getY(), 60, r.getHeight()).reduced(0, 4), juce::Justification::centredLeft);
        look::tag(g, juce::String(tr.name), r.withTrimmedLeft(155), panel.fonts.label(25.0f), col::ink);
        juce::String sub = juce::String(modeName(tr.mode)) + "  CH " + juce::String(tr.channel);
        if (!tr.device.empty())
            sub = juce::String(modeName(tr.mode)) + "  " + juce::String(tr.device);
        if (tr.follow >= 0)
            sub += "  > T" + juce::String(tr.follow + 1);
        look::tag(g, sub, r.withTrimmedLeft(155), panel.fonts.text(17.0f), col::ink.withAlpha(0.65f), juce::Justification::topRight);
        auto mini = [&](R b, const char *s, bool on, juce::Colour onC) {
            g.setColour(on ? col::ink : col::ink.withAlpha(0.18f));
            g.fillRoundedRectangle(b, 4.0f);
            g.setFont(panel.fonts.label(17.0f));
            g.setColour(on ? onC : col::ink);
            g.drawText(s, b, juce::Justification::centred);
        };
        mini(mBox(), "M", tr.mute, col::red);
        mini(sBox(), "S", tr.solo, col::sand);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        auto p = e.position;
        Track &tr = panel.proc.project().tracks[(size_t)track];
        if (mBox().contains(p)) {
            panel.proc.setParam(T0x1cProcessor::tid(track, "mute"), tr.mute ? 0.0f : 1.0f);
            return;
        }
        if (sBox().contains(p)) {
            panel.proc.setParam(T0x1cProcessor::tid(track, "solo"), tr.solo ? 0.0f : 1.0f);
            return;
        }
        if (e.mods.isPopupMenu()) {
            juce::PopupMenu m;
            m.addItem(1, "Rename...");
            m.addItem(2, "Play a BR41NROD device...");
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [this](int r) {
                if (r == 1)
                    panel.askRename(track);
                if (r == 2)
                    panel.showDeviceMenu(this, track);
            });
            return;
        }
        panel.selectTrack(track);
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (!mBox().contains(e.position) && !sBox().contains(e.position))
            panel.askRename(track);
    }

private:
    T0x1cPanel &panel;
    int track;
    R mBox() const { return R(88, (float)getHeight() - 33, 28, 24); }
    R sBox() const { return R(120, (float)getHeight() - 33, 28, 24); }
};

/* ============================================================================ the display === */
class Display : public juce::Component
{
public:
    explicit Display(T0x1cPanel &p) : panel(p) {}
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat();
        Track &tr = panel.trk();
        const int t = panel.ti();
        const juce::Colour c = look::track(t);
        auto &fo = panel.fonts;
        /* the track's colour down the left edge */
        look::block(g, r.removeFromLeft(10.0f), c, 5.0f);
        auto s = r.withTrimmedLeft(18.0f).reduced(0, 4.0f);
        auto text = [&](const juce::String &str, R b, const juce::Font &f, juce::Colour col_, juce::Justification j = juce::Justification::centredLeft) {
            g.setFont(f);
            g.setColour(col_);
            g.drawText(str, b, j, false);
        };
        /* the top line: the track */
        auto top = s.removeFromTop(40.0f);
        juce::String pt = "P" + juce::String(tr.pattern + 1);
        int q = panel.proc.engine.pendingPattern(t);
        if (q >= 0)
            pt += " > " + juce::String(q + 1);
        text(juce::String(t + 1).paddedLeft('0', 2) + "  " + juce::String(tr.name).toUpperCase(), top.removeFromLeft(380), fo.heavy(40.0f), col::text);
        text(juce::String(modeName(tr.mode)) + "   CH " + juce::String(tr.channel) + "   " + pt + "   " + rateName(tr.rate) + "   LEN " + juce::String(tr.pat().length),
             top, fo.label(24.0f), c, juce::Justification::centredRight);
        s.removeFromTop(4.0f);
        g.setColour(col::rule);
        g.fillRect(s.removeFromTop(2.0f));
        s.removeFromTop(8.0f);

        /* the bottom line: a message, or the key, scene, REC, FILL, FLOW and where the song is */
        auto bottom = s.removeFromBottom(26.0f);
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (panel.msg.isNotEmpty() && now < panel.msgUntil)
            text(panel.msg, bottom, fo.label(22.0f), col::sand);
        else {
            auto &pj = panel.proc.project();
            juce::String info = juce::String(noteName(pj.root + 60)).dropLastCharacters(1) + " " + juce::String(scaleName(pj.scale)) + "     ";
            int sc = panel.proc.engine.currentScene();
            if (sc >= 0)
                info += "SCENE " + juce::String(sc + 1) + "     ";
            if (panel.proc.rec.load())
                info += panel.proc.playing.load() ? "REC LIVE     " : "STEP REC  " + juce::String(panel.proc.recCursor.load() + 1) + "     ";
            if (panel.proc.engine.fill)
                info += "FILL     ";
            if (panel.proc.engine.flow)
                info += "FLOW " + juce::String(flowName(tr.flow)) + "     ";
            text(info, bottom, fo.label(22.0f), col::textDim);
            const double ppq = panel.proc.ppqNow.load();
            const double bpb = panel.proc.engine.beatsPerBar;
            juce::String pos = panel.proc.playing.load() ? juce::String((int)std::floor(ppq / bpb) + 1) + "." + juce::String((int)std::fmod(ppq, bpb) + 1)
                                                         : juce::String("STOP");
            text(pos + "     " + juce::String(panel.proc.bpmNow.load(), 1) + " BPM", bottom, fo.label(22.0f), col::text, juce::Justification::centredRight);
        }
        s.removeFromBottom(6.0f);
        if (panel.page == Page::Step && panel.view != View::Perf)
            stepInfo(g, s);
        else
            overview(g, s);
    }

private:
    T0x1cPanel &panel;
    void stepInfo(juce::Graphics &g, R s)
    {
        auto &fo = panel.fonts;
        const int i = panel.firstSelIndex();
        Track &tr = panel.trk();
        const juce::Colour c = look::track(panel.ti());
        if (i < 0) {
            g.setFont(fo.label(28.0f));
            g.setColour(col::textDim);
            g.drawText("TAP A STEP ON THE GRID TO EDIT IT", s, juce::Justification::centredLeft);
            return;
        }
        const Step &st = tr.pat().lanes[(size_t)panel.laneNow()].steps[(size_t)i];
        int n = (int)panel.sel.count();
        juce::String head = n > 1 ? juce::String(n) + " STEPS" : "STEP " + juce::String(i + 1);
        if (tr.mode == Mode::Drum)
            head += "  " + drumName(tr.pat().lanes[(size_t)panel.selLane].note);
        int notes[16];
        int cnt = st.on ? panel.proc.engine.stepNotes(panel.ti(), panel.laneNow(), i, 0, notes) : 0;
        juce::String ns;
        if (tr.mode == Mode::Stoch)
            ns = "NOTES FROM THE WEIGHTS";
        else if (!st.on)
            ns = "OFF";
        else if (tr.mode == Mode::Drum)
            ns = "ON";
        else {
            for (int k = 0; k < cnt && k < 6; k++)
                ns += juce::String(noteName(notes[k])) + "  ";
            if (tr.mode == Mode::Chord || (tr.mode == Mode::Poly && cnt >= 2))
                ns += "(" + juce::String(chordLabel(notes, cnt)) + ")";
        }
        auto row = s.removeFromTop(44.0f);
        g.setFont(fo.heavy(44.0f));
        g.setColour(col::text);
        g.drawText(head, row.removeFromLeft(320), juce::Justification::centredLeft);
        g.setColour(c);
        g.drawFittedText(ns, row.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        s.removeFromTop(4.0f);
        juce::String a = "VEL " + juce::String(st.vel) + "     GATE " + juce::String(st.gate) + "%     PROB " + juce::String(st.prob) + "%     " + condName(st.cond);
        juce::String b;
        if (st.ratchet > 1)
            b += "RATCH x" + juce::String(st.ratchet) + "     ";
        if (st.accum != 0)
            b += "ACCUM " + juce::String(st.accum > 0 ? "+" : "") + juce::String(st.accum) + " / " + juce::String(st.accumRange) + "     ";
        if (st.micro != 0)
            b += "MICRO " + juce::String(st.micro) + "%     ";
        if (tr.mode == Mode::Chord)
            b += juce::String(chordName(st.chord)) + "  INV " + juce::String(st.inversion) + "     ";
        g.setFont(fo.label(25.0f));
        g.setColour(col::text);
        g.drawText(a, s.removeFromTop(28.0f), juce::Justification::centredLeft);
        g.setColour(col::textDim);
        g.drawText(b, s.removeFromTop(28.0f), juce::Justification::centredLeft);
    }
    void overview(juce::Graphics &g, R s)
    {
        /* every track a line of its steps, in its colour; the playhead white */
        auto &pj = panel.proc.project();
        const float rh = s.getHeight() / kTracks;
        int longest = 16;
        for (auto &x : pj.tracks)
            longest = juce::jmax(longest, (int)x.pat().length);
        for (int t = 0; t < kTracks; t++) {
            auto row = R(s.getX(), s.getY() + t * rh, s.getWidth(), rh);
            const Track &tr = pj.tracks[(size_t)t];
            const juce::Colour c = tr.mute ? col::steel.withMultipliedBrightness(0.5f) : look::track(t);
            g.setFont(panel.fonts.label(juce::jmin(17.0f, rh + 2)));
            g.setColour(t == panel.ti() ? col::text : col::textDim);
            g.drawText(juce::String(t + 1), row.removeFromLeft(22), juce::Justification::centredLeft);
            const int L = tr.pat().length;
            const float w = row.getWidth() / longest;
            const int ph = panel.proc.playStep[(size_t)t].load();
            for (int i = 0; i < L; i++) {
                bool on = tr.mode == Mode::Stoch;
                for (int l = 0; l < (tr.mode == Mode::Drum ? kLanes : 1) && !on; l++)
                    on = tr.pat().lanes[(size_t)l].steps[(size_t)i].on;
                auto b = R(row.getX() + i * w + 1, row.getY() + rh * 0.22f, w - 3, rh * 0.56f);
                g.setColour(i == ph ? col::text : (on ? (tr.mode == Mode::Stoch ? look::dim(c) : c) : col::rule));
                g.fillRoundedRectangle(b, 1.5f);
            }
        }
    }
};

/* ============================================================================ the grid === */
class Grid : public juce::Component
{
public:
    explicit Grid(T0x1cPanel &p) : panel(p) {}
    static constexpr int C = 16, Rw = 8;
    R pad(int c, int r) const
    {
        float w = getWidth() / (float)C, h = getHeight() / (float)Rw;
        return R(c * w, r * h, w, h).reduced(4.0f, 4.0f);
    }
    void paint(juce::Graphics &g) override
    {
        Track &tr = panel.trk();
        const int t = panel.ti();
        const int L = tr.pat().length;
        const int ph = panel.proc.playStep[(size_t)t].load();
        const auto v = panel.view;
        ScaleMap sc = panel.scale();
        float light[C][Rw]{};
        juce::Colour colr[C][Rw];
        juce::String legend[C][Rw];
        for (int c = 0; c < C; c++) {
            above[c] = below[c] = false;
            for (int r = 0; r < Rw; r++)
                colr[c][r] = look::track(t);
        }
        if (v == View::Perf)
            perfLights(light, colr, legend);
        else if (v == View::Notes)
            noteLights(tr, sc, light, colr);
        else
            barLights(tr, light, colr);
        for (int c = 0; c < C; c++)
            for (int r = 0; r < Rw; r++) {
                const int i = panel.stepPage * 16 + c;
                const bool past = v != View::Perf && i >= L;
                const bool head = v != View::Perf && i == ph;
                auto b = pad(c, r);
                if (downC == c && downR == r)
                    b = b.reduced(1.5f);
                juce::Colour base = past ? col::offDeep : (head ? col::tileHi.brighter(0.18f) : col::off);
                juce::Colour fill = light[c][r] > 0 ? base.interpolatedWith(colr[c][r], 0.3f + 0.7f * light[c][r]) : base;
                if (head && light[c][r] > 0)
                    fill = fill.interpolatedWith(col::text, 0.5f);
                look::block(g, b, fill, 5.0f);
                if ((r == 0 && above[c]) || (r == Rw - 1 && below[c])) {
                    juce::Path tri;
                    auto cc = b.getCentre();
                    if (r == 0)
                        tri.addTriangle(cc.x - 7, b.getY() + 13, cc.x + 7, b.getY() + 13, cc.x, b.getY() + 5);
                    else
                        tri.addTriangle(cc.x - 7, b.getBottom() - 13, cc.x + 7, b.getBottom() - 13, cc.x, b.getBottom() - 5);
                    g.setColour(colr[c][r]);
                    g.fillPath(tri);
                }
                if (legend[c][r].isNotEmpty()) {
                    g.setFont(panel.fonts.label(18.0f));
                    g.setColour(light[c][r] > 0.5f ? col::ink : col::textDim);
                    g.drawFittedText(legend[c][r], b.toNearestInt().reduced(4, 2), juce::Justification::bottomRight, 1, 0.7f);
                }
            }
        /* the selected steps: a white frame round the column; small marks for ratchets, probability, conditions */
        if (v != View::Perf) {
            const int lane = panel.laneNow();
            for (int c = 0; c < C; c++) {
                const int i = panel.stepPage * 16 + c;
                if (i >= L)
                    continue;
                const Step &s = tr.pat().lanes[(size_t)lane].steps[(size_t)i];
                auto colR = R(pad(c, 0).getX() - 2, pad(c, 0).getY() - 2, pad(c, 0).getWidth() + 4, pad(c, Rw - 1).getBottom() - pad(c, 0).getY() + 4);
                if (panel.sel[(size_t)i]) {
                    g.setColour(col::text);
                    g.drawRoundedRectangle(colR, 7.0f, 2.0f);
                }
                if (s.on && tr.mode != Mode::Stoch) {
                    if (s.ratchet > 1)
                        for (int k = 0; k < s.ratchet; k++) {
                            g.setColour(col::text);
                            g.fillRect(R(colR.getX() + 6 + k * 5.0f, colR.getBottom() - 9, 3, 3));
                        }
                    if (s.cond != Cond::Always || s.prob < 100) {
                        juce::Path tri;
                        float x = colR.getRight() - 5, y = colR.getY() + 5;
                        tri.addTriangle(x - 9, y, x, y, x, y + 9);
                        g.setColour(s.cond != Cond::Always ? col::sand : col::text.withAlpha(0.8f));
                        g.fillPath(tri);
                    }
                }
            }
        }
    }
    void mouseDown(const juce::MouseEvent &e) override;
    void mouseDrag(const juce::MouseEvent &e) override;
    void mouseUp(const juce::MouseEvent &) override
    {
        downC = downR = -1;
        dragStep = -1;
        repaint();
    }
    void mouseMove(const juce::MouseEvent &e) override;

private:
    T0x1cPanel &panel;
    int downC = -1, downR = -1, dragStep = -1, dragCol = -1;
    bool above[C]{}, below[C]{};
    bool hit(juce::Point<float> p, int &c, int &r) const
    {
        c = juce::jlimit(0, C - 1, (int)(p.x / (getWidth() / (float)C)));
        r = juce::jlimit(0, Rw - 1, (int)(p.y / (getHeight() / (float)Rw)));
        return getLocalBounds().toFloat().contains(p);
    }
    float level(float y) const { return juce::jlimit(0.0f, 1.0f, 1.0f - y / (float)getHeight()); }
    void noteLights(Track &tr, const ScaleMap &sc, float (&light)[C][Rw], juce::Colour (&colr)[C][Rw]);
    void barLights(Track &tr, float (&light)[C][Rw], juce::Colour (&colr)[C][Rw]);
    void perfLights(float (&light)[C][Rw], juce::Colour (&colr)[C][Rw], juce::String (&legend)[C][Rw]);
    void setBar(int c, float lv, bool right);
    void notePress(int c, int r, const juce::ModifierKeys &m);
    void perfPress(int c, int r);
};

/* the value of a view as 0..1 (bars) and back */
static float viewNorm(View v, const Step &s, int modLane)
{
    switch (v) {
    case View::Vel: return s.vel / 127.0f;
    case View::Gate: return juce::jlimit(0.0f, 1.0f, std::log((float)s.gate / 5.0f) / std::log(320.0f));
    case View::Prob: return s.prob / 100.0f;
    case View::Ratch: return s.ratchet / 8.0f;
    case View::Accum: return (s.accum + 6) / 12.0f;
    case View::Micro: return (s.micro + 50) / 100.0f;
    case View::Mod: return s.mod[(size_t)modLane] < 0 ? -1.0f : s.mod[(size_t)modLane] / 127.0f;
    default: return 0;
    }
}
static void viewSet(View v, Step &s, float x, int modLane)
{
    switch (v) {
    case View::Vel: s.vel = (uint8_t)juce::jlimit(1, 127, (int)std::lround(x * 127)); break;
    case View::Gate: s.gate = (uint16_t)juce::jlimit(5, 1600, (int)std::lround(5.0 * std::pow(320.0, x) / 5.0) * 5); break;
    case View::Prob: s.prob = (uint8_t)juce::jlimit(0, 100, (int)std::lround(x * 20) * 5); break;
    case View::Ratch: s.ratchet = (uint8_t)juce::jlimit(1, 8, (int)std::ceil(x * 8)); break;
    case View::Accum: s.accum = (int8_t)juce::jlimit(-6, 6, (int)std::lround(x * 12 - 6)); break;
    case View::Micro: s.micro = (int8_t)juce::jlimit(-50, 50, (int)std::lround(x * 20 - 10) * 5); break;
    case View::Mod: s.mod[(size_t)modLane] = (int8_t)juce::jlimit(0, 127, (int)std::lround(x * 127)); break;
    default: break;
    }
}

void Grid::noteLights(Track &tr, const ScaleMap &sc, float (&light)[C][Rw], juce::Colour (&colr)[C][Rw])
{
    const int L = tr.pat().length;
    if (tr.mode == Mode::Drum) {
        for (int c = 0; c < C; c++) {
            const int i = panel.stepPage * 16 + c;
            if (i >= L)
                continue;
            for (int r = 0; r < Rw; r++) {
                const int lane = Rw - 1 - r;
                const Step &s = tr.pat().lanes[(size_t)lane].steps[(size_t)i];
                if (s.on)
                    light[c][r] = 0.45f + 0.55f * s.vel / 127.0f;
                if (lane == panel.selLane && !s.on)
                    light[c][r] = 0.06f;
                if (tr.pat().lanes[(size_t)lane].mute && s.on)
                    colr[c][r] = col::steel;
            }
        }
        return;
    }
    if (tr.mode == Mode::Stoch) {
        for (int c = 0; c < C; c++) {
            const int i = panel.stepPage * 16 + c;
            if (i < L && tr.pat().lanes[0].steps[(size_t)i].on) {
                light[c][0] = 1.0f;
                colr[c][0] = col::text;
            }
            if (c < 12)
                for (int r = 1; r < Rw; r++)
                    if (tr.stoch.weight[(size_t)c] >= 8 - r)
                        light[c][r] = 0.35f + 0.65f * (8 - r) / 7.0f;
        }
        return;
    }
    for (int c = 0; c < C; c++) {
        const int i = panel.stepPage * 16 + c;
        if (i >= L)
            continue;
        const Step &s = tr.pat().lanes[0].steps[(size_t)i];
        if (!s.on)
            continue;
        const int cnt = tr.mode == Mode::Mono ? std::min<int>(1, s.n) : s.n;
        int tones[16];
        int nt = 0;
        if (tr.mode == Mode::Chord && s.n > 0)
            nt = chordNotes(s, s.note[0], sc, tones);
        const int ties = s.gate > 100 ? (s.gate - 1) / 100 : 0;
        for (int r = 0; r < Rw; r++) {
            const int note = sc.note(tr.viewBase + Rw - 1 - r);
            for (int k = 0; k < cnt; k++)
                if (s.note[(size_t)k] == note) {
                    light[c][r] = 0.5f + 0.5f * s.vel / 127.0f;
                    for (int x = 1; x <= ties && c + x < C; x++)
                        light[c + x][r] = juce::jmax(light[c + x][r], 0.14f);
                }
            for (int k = 1; k < nt; k++)
                if (tones[k] == note && light[c][r] < 0.25f)
                    light[c][r] = 0.25f;
        }
        /* a note outside the rows: an arrow on the top or bottom pad (see paint) */
        for (int k = 0; k < cnt; k++) {
            int n = s.note[(size_t)k];
            if (n > sc.note(tr.viewBase + Rw - 1))
                above[c] = true;
            else if (n < sc.note(tr.viewBase))
                below[c] = true;
        }
    }
}

void Grid::barLights(Track &tr, float (&light)[C][Rw], juce::Colour (&colr)[C][Rw])
{
    const int L = tr.pat().length;
    const int lane = panel.laneNow();
    for (int c = 0; c < C; c++) {
        const int i = panel.stepPage * 16 + c;
        if (i >= L)
            continue;
        const Step &s = tr.pat().lanes[(size_t)lane].steps[(size_t)i];
        float x = viewNorm(panel.view, s, panel.modLane);
        if (x < 0)
            continue;
        const bool on = s.on || tr.mode == Mode::Stoch || panel.view == View::Mod;
        if (panel.view == View::Accum || panel.view == View::Micro) {
            /* (around the middle: up is more, down less) */
            float mid = 0.5f;
            for (int r = 0; r < Rw; r++) {
                float lo = (Rw - 1 - r) / (float)Rw, hi = lo + 1.0f / Rw;
                bool lit = (x >= mid && lo >= mid - 1e-4f && lo < x) || (x < mid && hi <= mid + 1e-4f && hi > x);
                if (lit)
                    light[c][r] = on ? 0.9f : 0.25f;
                if (x < mid)
                    colr[c][r] = col::sand;
            }
            continue;
        }
        for (int r = 0; r < Rw; r++) {
            float lo = (Rw - 1 - r) / (float)Rw;
            float f = juce::jlimit(0.0f, 1.0f, (x - lo) * Rw);
            if (f > 0)
                light[c][r] = (on ? 0.35f + 0.65f * f : 0.18f * f);
            if (!on)
                colr[c][r] = col::steel;
        }
    }
}

void Grid::perfLights(float (&light)[C][Rw], juce::Colour (&colr)[C][Rw], juce::String (&legend)[C][Rw])
{
    static const int tps[6] = {-12, -5, 0, 5, 7, 12};
    auto &pj = panel.proc.project();
    const bool blinkOn = (juce::Time::getMillisecondCounter() / 220) % 2 == 0;
    for (int r = 0; r < Rw; r++) {
        const Track &tr = pj.tracks[(size_t)r];
        light[0][r] = tr.mute ? 1.0f : 0.0f;
        colr[0][r] = col::red;
        legend[0][r] = "M";
        light[1][r] = tr.solo ? 1.0f : 0.0f;
        colr[1][r] = col::sand;
        legend[1][r] = "S";
        int q = panel.proc.engine.pendingPattern(r);
        for (int k = 0; k < kPatterns; k++) {
            const Pattern &p = tr.patterns[(size_t)k];
            bool content = false;
            for (auto &ln : p.lanes)
                for (int i = 0; i < p.length && !content; i++)
                    content = ln.steps[(size_t)i].on;
            float L = k == tr.pattern ? 1.0f : (content ? 0.3f : 0.0f);
            if (k == q)
                L = blinkOn ? 1.0f : 0.3f;
            light[2 + k][r] = L;
            colr[2 + k][r] = look::track(r);
            legend[2 + k][r] = juce::String(k + 1);
        }
        for (int k = 0; k < 6; k++) {
            light[10 + k][r] = tr.transpose == tps[k] ? (tps[k] == 0 ? 0.5f : 1.0f) : 0.0f;
            colr[10 + k][r] = tps[k] == 0 ? col::steel : look::track(r);
            legend[10 + k][r] = tps[k] > 0 ? "+" + juce::String(tps[k]) : juce::String(tps[k]);
        }
    }
}

void Grid::perfPress(int c, int r)
{
    static const int tps[6] = {-12, -5, 0, 5, 7, 12};
    const Track &tr = panel.proc.project().tracks[(size_t)r];
    if (c == 0)
        panel.proc.setParam(T0x1cProcessor::tid(r, "mute"), tr.mute ? 0.0f : 1.0f);
    else if (c == 1)
        panel.proc.setParam(T0x1cProcessor::tid(r, "solo"), tr.solo ? 0.0f : 1.0f);
    else if (c < 10)
        panel.proc.queuePattern(r, c - 2);
    else
        panel.proc.setParam(T0x1cProcessor::tid(r, "transpose"), (float)tps[c - 10]);
}

void Grid::notePress(int c, int r, const juce::ModifierKeys &m)
{
    Track &tr = panel.trk();
    const int i = panel.stepPage * 16 + c;
    const int L = tr.pat().length;
    if (i >= L) {
        if (m.isShiftDown()) {   /* (shift-click past the end: the pattern gets that long) */
            panel.proc.pushUndo();
            panel.edit([&](Project &p) { p.tracks[(size_t)panel.ti()].pat().length = (uint8_t)(i + 1); });
            panel.say("LENGTH " + juce::String(i + 1));
        }
        return;
    }
    const bool selectOnly = m.isPopupMenu() || m.isCommandDown() || m.isCtrlDown();
    if (tr.mode == Mode::Drum)
        panel.selLane = Rw - 1 - r;
    if (selectOnly) {
        panel.sel[(size_t)i] = !panel.sel[(size_t)i];
        panel.repaintDynamic();
        return;
    }
    panel.sel.reset();
    panel.sel[(size_t)i] = true;
    panel.proc.pushUndo();
    const int t = panel.ti();
    ScaleMap sc = panel.scale();
    if (tr.mode == Mode::Stoch) {
        if (r == 0)
            panel.edit([&](Project &p) { auto &s = p.tracks[(size_t)t].pat().lanes[0].steps[(size_t)i]; s.on = !s.on; });
        else if (c < 12)
            panel.edit([&](Project &p) {
                auto &w = p.tracks[(size_t)t].stoch.weight[(size_t)c];
                int lv = 8 - r;
                w = (uint8_t)(w == lv ? lv - 1 : lv);
            });
        panel.repaintDynamic();
        return;
    }
    if (tr.mode == Mode::Drum) {
        const int lane = Rw - 1 - r;
        panel.edit([&](Project &p) {
            auto &s = p.tracks[(size_t)t].pat().lanes[(size_t)lane].steps[(size_t)i];
            s.on = !s.on;
            if (s.on && s.gate == 50)
                s.gate = 25;
        });
        panel.repaintDynamic();
        return;
    }
    const int note = sc.note(tr.viewBase + Rw - 1 - r);
    panel.edit([&](Project &p) {
        Step &s = p.tracks[(size_t)t].pat().lanes[0].steps[(size_t)i];
        if (tr.mode == Mode::Poly) {
            int at = -1;
            for (int k = 0; k < s.n; k++)
                if (s.note[(size_t)k] == note)
                    at = k;
            if (!s.on) {
                s.on = true;
                s.n = 1;
                s.note[0] = (uint8_t)note;
            } else if (at >= 0) {
                for (int k = at; k < s.n - 1; k++)
                    s.note[(size_t)k] = s.note[(size_t)k + 1];
                s.n--;
                if (s.n == 0)
                    s.on = false;
            } else if (s.n < kPolyNotes)
                s.note[s.n++] = (uint8_t)note;
            return;
        }
        if (s.on && s.n > 0 && s.note[0] == note)
            s.on = false;
        else {
            s.on = true;
            s.n = 1;
            s.note[0] = (uint8_t)note;
        }
    });
    /* drag sets the gate only when the press lit the note; a press that turned it off ignores the drag */
    const Step &now = panel.pat().lanes[0].steps[(size_t)i];
    bool lit = false;
    for (int k = 0; now.on && k < now.n; k++)
        lit = lit || now.note[(size_t)k] == note;
    dragStep = lit ? i : -1;
    dragCol = c;
    panel.repaintDynamic();
}

void Grid::setBar(int c, float lv, bool right)
{
    Track &tr = panel.trk();
    const int i = panel.stepPage * 16 + c;
    if (i >= tr.pat().length)
        return;
    const int t = panel.ti(), lane = panel.laneNow();
    const View v = panel.view;
    const int ml = panel.modLane;
    panel.edit([&](Project &p) {
        Step &s = p.tracks[(size_t)t].pat().lanes[(size_t)lane].steps[(size_t)i];
        if (right && v == View::Mod)
            s.mod[(size_t)ml] = -1;
        else
            viewSet(v, s, lv, ml);
    });
    panel.sel.reset();
    panel.sel[(size_t)i] = true;
    panel.repaintDynamic();
}

void Grid::mouseDown(const juce::MouseEvent &e)
{
    int c, r;
    if (!hit(e.position, c, r))
        return;
    downC = c;
    downR = r;
    if (panel.view == View::Perf)
        perfPress(c, r);
    else if (panel.view == View::Notes)
        notePress(c, r, e.mods);
    else {
        panel.proc.pushUndo();
        setBar(c, level(e.position.y), e.mods.isPopupMenu());
    }
    repaint();
}

void Grid::mouseDrag(const juce::MouseEvent &e)
{
    int c, r;
    hit(e.position, c, r);
    if (panel.view == View::Notes && dragStep >= 0 && c != dragCol) {
        /* drag along: the note ties over the steps */
        const int t = panel.ti(), i = dragStep;
        const int span = juce::jmax(0, c - dragCol);
        panel.edit([&](Project &p) {
            Step &s = p.tracks[(size_t)t].pat().lanes[0].steps[(size_t)i];
            s.gate = (uint16_t)juce::jlimit(5, 1600, span == 0 ? 50 : (span + 1) * 100 - 5);
        });
        panel.say("GATE " + juce::String(panel.pat().lanes[0].steps[(size_t)i].gate) + "%", 1.5);
    } else if (panel.view != View::Notes && panel.view != View::Perf)
        setBar(c, level(e.position.y), e.mods.isPopupMenu());
    repaint();
}

void Grid::mouseMove(const juce::MouseEvent &e)
{
    int c, r;
    if (!hit(e.position, c, r) || panel.view == View::Perf || panel.view == View::Notes)
        return;
    const int i = panel.stepPage * 16 + c;
    if (i >= panel.pat().length)
        return;
    const Step &s = panel.pat().lanes[(size_t)panel.laneNow()].steps[(size_t)i];
    juce::String v;
    switch (panel.view) {
    case View::Vel: v = "VEL " + juce::String(s.vel); break;
    case View::Gate: v = "GATE " + juce::String(s.gate) + "%"; break;
    case View::Prob: v = "PROB " + juce::String(s.prob) + "%"; break;
    case View::Ratch: v = "RATCH x" + juce::String(s.ratchet); break;
    case View::Accum: v = "ACCUM " + juce::String(s.accum); break;
    case View::Micro: v = "MICRO " + juce::String(s.micro) + "%"; break;
    case View::Mod: v = "MOD " + juce::String(panel.modLane + 1) + ": " + (s.mod[(size_t)panel.modLane] < 0 ? juce::String("--") : juce::String(s.mod[(size_t)panel.modLane])); break;
    default: break;
    }
    panel.say("STEP " + juce::String(i + 1) + "  " + v, 1.5);
}

/* ============================================================================ the preset box === */
class PresetBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PresetBox(T0x1cPanel &p) : panel(p) { setTooltip("The project: factory and your own. Click for the list."); }
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(2.0f);
        look::block(g, r, col::tile, r.getHeight() * 0.5f);
        g.setFont(panel.fonts.heavy(32.0f));
        g.setColour(col::sand);
        g.drawFittedText(panel.proc.projectName().toUpperCase(), r.reduced(24.0f, 0).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        juce::Path tri;
        tri.addTriangle(r.getRight() - 34, r.getCentreY() - 4, r.getRight() - 20, r.getCentreY() - 4, r.getRight() - 27, r.getCentreY() + 4);
        g.setColour(col::textDim);
        g.fillPath(tri);
    }
    void mouseDown(const juce::MouseEvent &) override { panel.showPresetMenu(this); }

private:
    T0x1cPanel &panel;
};

/* ============================================================================ drag MIDI === */
class DragMidi : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragMidi(T0x1cPanel &p) : panel(p)
    {
        setTooltip("Drag this onto a track in your DAW: the selected track (or all tracks) as a MIDI clip. Right-click: save as a file.");
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(3.0f);
        look::block(g, r, hover ? col::lime.brighter(0.2f) : col::lime, 8.0f);
        /* three lines: something to take hold of */
        for (int k = 0; k < 3; k++)
            look::block(g, R(r.getX() + 14, r.getY() + 16 + k * 9.0f, 34, 4), col::ink, 2.0f);
        look::tag(g, "DRAG MIDI", r, panel.fonts.heavy(34.0f), col::ink);
        look::tag(g, (panel.exportAll ? juce::String("ALL TRACKS") : "T" + juce::String(panel.ti() + 1) + " " + juce::String(panel.trk().name)) + "   " +
                         juce::String(panel.exportBars) + (panel.exportBars == 1 ? " BAR" : " BARS"),
                  r.withTrimmedLeft(60), panel.fonts.label(18.0f), col::ink.withAlpha(0.7f), juce::Justification::topRight);
    }
    void mouseEnter(const juce::MouseEvent &) override
    {
        hover = true;
        repaint();
    }
    void mouseExit(const juce::MouseEvent &) override
    {
        hover = false;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        started = false;
        if (e.mods.isPopupMenu()) {
            juce::String m;
            auto f = make(m);
            if (f == juce::File()) {
                panel.say(m);
                return;
            }
            panel.chooser = std::make_unique<juce::FileChooser>("Save the MIDI file", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                                                                                         .getChildFile(f.getFileName()),
                                                                "*.mid");
            panel.chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this, f](const juce::FileChooser &fc) {
                auto dst = fc.getResult();
                if (dst != juce::File() && f.copyFileTo(dst.withFileExtension(".mid")))
                    panel.say("Saved " + dst.withFileExtension(".mid").getFileName());
            });
        }
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (started || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6)
            return;
        started = true;
        juce::String m;
        auto f = make(m);
        panel.say(m);
        if (f != juce::File())
            juce::DragAndDropContainer::performExternalDragDropOfFiles({f.getFullPathName()}, false, this);
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!started && !e.mods.isPopupMenu())
            panel.say("Drag DRAG MIDI onto a track in your DAW.");
    }

private:
    T0x1cPanel &panel;
    bool hover = false, started = false;
    juce::File make(juce::String &m) { return panel.proc.exportMidi(panel.exportAll ? 0xFF : (1 << panel.ti()), panel.exportBars, m); }
};

/* ============================================================================ the panel's parts === */
Key *T0x1cPanel::addKey(R r, const juce::String &text, juce::Colour led, std::function<float()> on, std::function<void(const juce::ModifierKeys &)> click,
                        const juce::String &tip, float fontH)
{
    auto k = std::make_unique<Key>(*this, (uint32_t)keys.size() * 13u + 7u);
    k->text = text;
    k->led = led;
    k->on = std::move(on);
    k->click = std::move(click);
    k->fontH = fontH;
    if (tip.isNotEmpty())
        k->setTooltip(tip);
    k->setBounds(r.toNearestInt());
    addAndMakeVisible(*k);
    keys.push_back(std::move(k));
    return keys.back().get();
}

T0x1cPanel::T0x1cPanel(T0x1cProcessor &p) : proc(p)
{
    fonts.semi = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedMedium_ttf, BinaryData::BarlowCondensedMedium_ttfSize);
    fonts.bold = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
    fonts.xbold = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
    fonts.mono = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedLight_ttf, BinaryData::BarlowCondensedLight_ttfSize);
    setOpaque(true);

    /* PHONE: the phone remote's QR code, a lamp in the header beside BR41NROD */
    phone = proc.remote.makeButton(col::textDim, col::off, swtd::remote::Remote::Style::lamp, fonts.label(19.0f));
    phone->setBounds(1500, 36, 100, 22);
    addAndMakeVisible(*phone);

    /* the track keys */
    const float th = place::tracks.getHeight() / kTracks;
    for (int t = 0; t < kTracks; t++) {
        auto k = std::make_unique<TrackKey>(*this, t);
        k->setBounds(R(place::tracks.getX(), place::tracks.getY() + t * th, place::tracks.getWidth(), th).toNearestInt());
        addAndMakeVisible(*k);
        trackKeys.push_back(std::move(k));
    }
    display = std::make_unique<Display>(*this);
    display->setBounds(place::display.toNearestInt());
    addAndMakeVisible(*display);
    grid = std::make_unique<Grid>(*this);
    grid->setBounds(place::grid.toNearestInt());
    addAndMakeVisible(*grid);

    /* the soft keys (their meaning: the page's) */
    const float sw = place::soft.getWidth() / 10.0f;
    for (int i = 0; i < 10; i++)
        softKeys.push_back(addKey(R(place::soft.getX() + i * sw, place::soft.getY(), sw, place::soft.getHeight()).expanded(0, 2), "", col::sky, nullptr, nullptr, {}, 13.0f));

    /* the page tabs */
    static const char *tabNames[] = {"TRACK", "STEP", "GEN", "MOD", "SETUP"};
    const float tw = place::tabs.getWidth() / 5.0f;
    for (int i = 0; i < 5; i++)
        tabKeys.push_back(addKey(R(place::tabs.getX() + i * tw, place::tabs.getY(), tw, place::tabs.getHeight()).expanded(0, 2), tabNames[i], col::lilac,
                                 [this, i] { return page == (Page)i ? 1.0f : 0.0f; }, [this, i](const juce::ModifierKeys &) { setPage((Page)i); }, {}, 14.0f));
    for (auto *k : tabKeys)
        k->radius = 20.0f;
    /* the encoders */
    const float ew = place::encoders.getWidth() / 4.0f, eh = place::encoders.getHeight() / 3.0f;
    for (int i = 0; i < 12; i++) {
        auto e = std::make_unique<Encoder>(*this, (uint32_t)i * 977u + 3u);
        e->setBounds(R(place::encoders.getX() + (i % 4) * ew, place::encoders.getY() + (i / 4) * eh, ew, eh).toNearestInt());
        addAndMakeVisible(*e);
        encs.push_back(std::move(e));
    }
    /* the views */
    static const char *viewNames[] = {"NOTES", "VEL", "GATE", "PROB", "RATCH", "ACCUM", "MICRO", "MOD", "PERF"};
    static const char *viewTips[] = {"The notes (drums: lanes; STOCH: the weights)", "Velocity of every step", "Gate: how long (over 100%: tied)",
                                     "Probability", "Ratchets: hits in the step", "Accumulator: added every cycle", "Micro timing: early or late",
                                     "The mod lane (MOD page: which one)", "Perform: mute, solo, patterns and transpose of every track"};
    const float vw = place::views.getWidth() / 4.0f, vh = place::views.getHeight() / 3.0f;
    for (int i = 0; i < 12; i++) {
        R b(place::views.getX() + (i % 4) * vw, place::views.getY() + (i / 4) * vh, vw, vh);
        if (i < 9)
            viewKeys.push_back(addKey(b, viewNames[i], i == 8 ? col::coral : col::sky, [this, i] { return view == (View)i ? 1.0f : 0.0f; },
                                      [this, i](const juce::ModifierKeys &) { setView((View)i); }, viewTips[i]));
        else if (i == 9)
            addKey(b, "OCT +", col::steel, nullptr, [this](const juce::ModifierKeys &) {
                edit([&](Project &pj) {
                    auto &t = pj.tracks[(size_t)ti()];
                    t.viewBase = (uint8_t)juce::jlimit(0, 190, t.viewBase + (int)(t.mode == Mode::Stoch ? 1 : ScaleMap(pj.root, pj.scale).size));
                });
                say("ROWS FROM " + juce::String(noteName(scale().note(trk().viewBase))));
            }, "The grid's rows an octave up");
        else if (i == 10)
            addKey(b, "OCT -", col::steel, nullptr, [this](const juce::ModifierKeys &) {
                edit([&](Project &pj) {
                    auto &t = pj.tracks[(size_t)ti()];
                    t.viewBase = (uint8_t)juce::jlimit(0, 190, t.viewBase - (int)(t.mode == Mode::Stoch ? 1 : ScaleMap(pj.root, pj.scale).size));
                });
                say("ROWS FROM " + juce::String(noteName(scale().note(trk().viewBase))));
            }, "The grid's rows an octave down");
        else
            addKey(b, "ALL", col::steel, [this] { return sel.count() > 1 ? 1.0f : 0.0f; }, [this](const juce::ModifierKeys &) {
                if (sel.count() == (size_t)pat().length)
                    sel.reset();
                else {
                    sel.reset();
                    for (int k = 0; k < pat().length; k++)
                        sel[(size_t)k] = true;
                }
                repaintDynamic();
            }, "Select every step (again: none)");
    }

    /* PERFORM: FILL (held), FLOW (latched; held: momentary), REC, CAPTURE */
    const R pf = place::perform;
    auto *fill = addKey(R(pf.getX(), pf.getY(), pf.getWidth() / 2, 100), "FILL", col::coral, [this] { return proc.engine.fill ? 1.0f : 0.0f; }, nullptr,
                        "Hold: the FILL steps play (and !FILL ones rest)", 20.0f);
    fill->press = [this] { proc.setParam("fill", 1.0f); };
    fill->release = [this] { proc.setParam("fill", 0.0f); };
    auto *flow = addKey(R(pf.getX() + pf.getWidth() / 2, pf.getY(), pf.getWidth() / 2, 100), "FLOW", col::lime,
                        [this] { return proc.engine.flow ? 1.0f : 0.0f; }, nullptr, "FLOW: every track does its FLOW effect (SETUP page). Click: on/off. Hold: while held.", 20.0f);
    flow->press = [this, flow] {
        flowPressed = juce::Time::getMillisecondCounterHiRes();
        flowWas = proc.engine.flow;
        proc.setParam("flow", 1.0f);
        (void)flow;
    };
    flow->release = [this] {
        const bool held = juce::Time::getMillisecondCounterHiRes() - flowPressed > 350.0;
        proc.setParam("flow", held ? 0.0f : (flowWas ? 0.0f : 1.0f));
    };
    addKey(R(pf.getX(), pf.getY() + 100, pf.getWidth() / 2, 100), "REC", col::red, [this] { return proc.rec.load() ? 1.0f : 0.0f; },
           [this](const juce::ModifierKeys &) {
               if (!proc.rec.load())
                   proc.pushUndo();
               proc.rec = !proc.rec.load();
               proc.recCursor = sel.any() ? firstSelIndex() : 0;
               say(proc.rec.load() ? (proc.playing.load() ? "REC: play, it goes into the track" : "STEP REC: each note goes on the next step") : "REC off");
           },
           "Record what you play into the selected track (running: live, quantized; stopped: step by step)", 20.0f);
    addKey(R(pf.getX() + pf.getWidth() / 2, pf.getY() + 100, pf.getWidth() / 2, 100), "CAPTURE", col::teal, nullptr,
           [this](const juce::ModifierKeys &) {
               juce::String m;
               proc.capture(m);
               say(m);
           },
           "What you just played (without REC) becomes the selected track's pattern", 18.0f);

    /* row 1: the step pages and the patterns */
    const float bw = place::row1.getWidth() / 12.0f;
    for (int i = 0; i < 4; i++)
        pageKeys.push_back(addKey(R(place::row1.getX() + i * bw, place::row1.getY(), bw, place::row1.getHeight()), juce::String(i * 16 + 1) + "-" + juce::String(i * 16 + 16),
                                  col::sand, [this, i] { return stepPage == i ? 1.0f : (i * 16 < pat().length ? 0.15f : 0.0f); },
                                  [this, i](const juce::ModifierKeys &m) {
                                      if (m.isShiftDown()) {
                                          proc.pushUndo();
                                          edit([&](Project &pj) { pj.tracks[(size_t)ti()].pat().length = (uint8_t)((i + 1) * 16); });
                                      }
                                      stepPage = i;
                                      repaintDynamic();
                                  },
                                  "The grid shows these steps (shift: the pattern this long)", 15.0f));
    for (int i = 0; i < kPatterns; i++) {
        auto *k = addKey(R(place::row1.getX() + (4 + i) * bw, place::row1.getY(), bw, place::row1.getHeight()), "P" + juce::String(i + 1), col::lime,
                         [this, i] { return trk().pattern == i ? 1.0f : 0.0f; },
                         [this, i](const juce::ModifierKeys &) {
                             proc.queuePattern(ti(), i);
                             repaintDynamic();
                         },
                         "The selected track's pattern (running: switches at the bar, SETUP: QUANT)", 17.0f);
        k->blink = [this, i] { return proc.engine.pendingPattern(ti()) == i; };
        patKeys.push_back(k);
    }
    /* row 2: scenes, STORE, COPY, PASTE, CLEAR */
    for (int i = 0; i < kScenes; i++) {
        auto *k = addKey(R(place::row2.getX() + i * bw, place::row2.getY(), bw, place::row2.getHeight()), "SCENE " + juce::String(i + 1), col::lilac,
                         [this, i] { return proc.engine.currentScene() == i ? 1.0f : (proc.project().scenes[(size_t)i].used ? 0.2f : 0.0f); },
                         [this, i](const juce::ModifierKeys &m) {
                             if (storeArmed || m.isShiftDown()) {
                                 proc.storeScene(i);
                                 storeArmed = false;
                                 say("SCENE " + juce::String(i + 1) + " STORED");
                             } else if (proc.project().scenes[(size_t)i].used) {
                                 proc.playScene(i);
                                 say("SCENE " + juce::String(i + 1));
                             } else
                                 say("SCENE " + juce::String(i + 1) + " IS EMPTY: STORE, THEN THIS KEY");
                         },
                         "A scene: every track's pattern at once. STORE then a scene key keeps what plays now. From the DAW: notes C-2..G-2 on channel 16, or the Scene parameter.", 14.0f);
        k->blink = [this, i] { return proc.engine.pendingScene() == i; };
        sceneKeys.push_back(k);
    }
    addKey(R(place::row2.getX() + 8 * bw, place::row2.getY(), bw, place::row2.getHeight()), "STORE", col::sand, [this] { return storeArmed ? 1.0f : 0.0f; },
           [this](const juce::ModifierKeys &) {
               storeArmed = !storeArmed;
               if (storeArmed)
                   say("STORE: NOW A SCENE KEY");
           },
           "Then a scene key: it keeps the patterns that play now");
    addKey(R(place::row2.getX() + 9 * bw, place::row2.getY(), bw, place::row2.getHeight()), "COPY", col::steel, nullptr,
           [this](const juce::ModifierKeys &) {
               clip = pat();
               hasClip = true;
               say("PATTERN COPIED");
           },
           "Copy the pattern");
    addKey(R(place::row2.getX() + 10 * bw, place::row2.getY(), bw, place::row2.getHeight()), "PASTE", col::steel, [this] { return hasClip ? 0.2f : 0.0f; },
           [this](const juce::ModifierKeys &) {
               if (!hasClip)
                   return;
               proc.pushUndo();
               edit([&](Project &pj) { pj.tracks[(size_t)ti()].pat() = clip; });
               say("PATTERN PASTED");
           },
           "Paste into the selected track's pattern");
    addKey(R(place::row2.getX() + 11 * bw, place::row2.getY(), bw, place::row2.getHeight()), "CLEAR", col::rose, nullptr,
           [this](const juce::ModifierKeys &) {
               proc.pushUndo();
               if (sel.count() > 1 || (sel.any() && page == Page::Step)) {
                   forSel([](Step &s, int) { s = Step{}; });
                   say("STEPS CLEARED");
               } else {
                   edit([&](Project &pj) { gen::clear(pj, ti(), -1); });
                   say("PATTERN CLEARED (UNDO BRINGS IT BACK)");
               }
           },
           "Clear the selected steps, or the whole pattern");

    /* transport: PLAY, UNDO, REDO; DRAG MIDI, its tracks and bars */
    const R tp = place::transport;
    addKey(R(tp.getX(), tp.getY(), tp.getWidth() * 0.5f, 100), "PLAY", col::lime, [this] { return proc.playing.load() ? 1.0f : 0.0f; },
           [this](const juce::ModifierKeys &) {
               if (proc.hostPlaying.load()) {
                   say("THE DAW IS PLAYING: ITS TRANSPORT RUNS T0X1C");
                   return;
               }
               proc.internalPlay = !proc.internalPlay.load();
           },
           "Run T0X1C on its own clock (in a DAW: when its transport stands still)", 22.0f);
    addKey(R(tp.getX() + tp.getWidth() * 0.5f, tp.getY(), tp.getWidth() * 0.25f, 100), "UNDO", col::steel, [this] { return proc.canUndo() ? 0.15f : 0.0f; },
           [this](const juce::ModifierKeys &) {
               proc.undo();
               say("UNDO");
           });
    addKey(R(tp.getX() + tp.getWidth() * 0.75f, tp.getY(), tp.getWidth() * 0.25f, 100), "REDO", col::steel, [this] { return proc.canRedo() ? 0.15f : 0.0f; },
           [this](const juce::ModifierKeys &) {
               proc.redo();
               say("REDO");
           });
    dragMidi = std::make_unique<DragMidi>(*this);
    dragMidi->setBounds(R(tp.getX(), tp.getY() + 100, tp.getWidth() * 0.6f, 100).toNearestInt());
    addAndMakeVisible(*dragMidi);
    addKey(R(tp.getX() + tp.getWidth() * 0.6f, tp.getY() + 100, tp.getWidth() * 0.2f, 100), "TRACK\nALL", col::sand, [this] { return exportAll ? 1.0f : 0.25f; },
           [this](const juce::ModifierKeys &) {
               exportAll = !exportAll;
               dragMidi->repaint();
           },
           "DRAG MIDI: the selected track, or all tracks (one MIDI track each)", 13.0f);
    addKey(R(tp.getX() + tp.getWidth() * 0.8f, tp.getY() + 100, tp.getWidth() * 0.2f, 100), "BARS", col::sand, nullptr,
           [this](const juce::ModifierKeys &) {
               static const int b[] = {1, 2, 4, 8, 16, 32};
               int k = 0;
               while (k < 5 && b[k] != exportBars)
                   k++;
               exportBars = b[(k + 1) % 6];
               dragMidi->repaint();
               say("DRAG MIDI: " + juce::String(exportBars) + (exportBars == 1 ? " BAR" : " BARS"));
           },
           "How many bars DRAG MIDI makes", 14.0f);

    /* the header: the project */
    addKey(R(520, 22, 48, 54), "<", col::steel, nullptr, [this](const juce::ModifierKeys &) { stepPreset(-1); }, "The previous project", 22.0f);
    presetBox = std::make_unique<PresetBox>(*this);
    presetBox->setBounds(572, 24, 380, 50);
    addAndMakeVisible(*presetBox);
    addKey(R(956, 22, 48, 54), ">", col::steel, nullptr, [this](const juce::ModifierKeys &) { stepPreset(1); }, "The next project", 22.0f);
    addKey(R(1010, 22, 86, 54), "SAVE", col::lime, nullptr, [this](const juce::ModifierKeys &) { askSave(); }, "Save the project as one of your own", 16.0f);

    devices = br41nrod::devices();
    loadUi();
    fitView();
    rebuild();
    startTimerHz(30);
}

T0x1cPanel::~T0x1cPanel()
{
    stopTimer();
    saveUi();
}

/* ---- pages and views ---- */
void T0x1cPanel::fitView()
{
    Track &tr = trk();
    if (tr.mode == Mode::Drum || tr.mode == Mode::Stoch)
        return;
    int lo = 200, hi = -1;
    for (int i = 0; i < tr.pat().length; i++) {
        const Step &s = tr.pat().lanes[0].steps[(size_t)i];
        if (s.on)
            for (int k = 0; k < (tr.mode == Mode::Mono ? std::min<int>(1, s.n) : s.n); k++) {
                lo = juce::jmin(lo, (int)s.note[(size_t)k]);
                hi = juce::jmax(hi, (int)s.note[(size_t)k]);
            }
    }
    if (hi < 0)
        return;
    ScaleMap sc = scale();
    const int a = sc.index(lo), b = sc.index(hi);
    if (a >= tr.viewBase && b <= tr.viewBase + 7)
        return;
    const int base = juce::jmax(0, b - a <= 7 ? a - (7 - (b - a)) / 2 : a);
    edit([&](Project &p) { p.tracks[(size_t)ti()].viewBase = (uint8_t)base; });
}

void T0x1cPanel::selectTrack(int t)
{
    if (t != ti()) {
        proc.selected = t;
        sel.reset();
        selLane = 0;
        if (stepPage * 16 >= pat().length)
            stepPage = 0;
    }
    fitView();
    rebuild();
    repaintDynamic();
}

void T0x1cPanel::setPage(Page p)
{
    page = p;
    rebuild();
    repaintDynamic();
}

void T0x1cPanel::setView(View v)
{
    view = v;
    repaintDynamic();
}

void T0x1cPanel::saveUi()
{
    proc.uiState = juce::String((int)page) + "," + juce::String((int)view) + "," + juce::String(stepPage) + "," + juce::String(selLane) + "," +
                   juce::String(modLane) + "," + juce::String(exportBars) + "," + juce::String((int)exportAll);
}

void T0x1cPanel::loadUi()
{
    auto a = juce::StringArray::fromTokens(proc.uiState, ",", "");
    if (a.size() >= 7) {
        page = (Page)juce::jlimit(0, 4, a[0].getIntValue());
        view = (View)juce::jlimit(0, 8, a[1].getIntValue());
        stepPage = juce::jlimit(0, 3, a[2].getIntValue());
        selLane = juce::jlimit(0, kLanes - 1, a[3].getIntValue());
        modLane = juce::jlimit(0, kModLanes - 1, a[4].getIntValue());
        exportBars = juce::jlimit(1, 32, a[5].getIntValue());
        exportAll = a[6].getIntValue() != 0;
    }
}

void T0x1cPanel::repaintDynamic()
{
    grid->repaint();
    display->repaint();
    for (auto &k : trackKeys)
        k->repaint();
    for (auto &e : encs)
        e->repaint();
    for (auto &k : keys)
        k->poll();
    dragMidi->repaint();
    presetBox->repaint();
}

void T0x1cPanel::timerCallback()
{
    bool dirty = false;
    for (int t = 0; t < kTracks; t++) {
        int f = proc.flash[(size_t)t].load();
        if (f != flashSeen[(size_t)t]) {
            flashSeen[(size_t)t] = f;
            flashLevel[(size_t)t] = 1.0f;
            trackKeys[(size_t)t]->repaint();
        } else if (flashLevel[(size_t)t] > 0.0f) {
            flashLevel[(size_t)t] = juce::jmax(0.0f, flashLevel[(size_t)t] - 0.12f);
            trackKeys[(size_t)t]->repaint();
        }
    }
    {
        int f = proc.inputFlash.load();
        if (f != inputSeen) {
            inputSeen = f;
            inputLevel = 1.0f;
            repaint(R(1130, 30, 520, 36).toNearestInt());
        } else if (inputLevel > 0) {
            inputLevel = juce::jmax(0.0f, inputLevel - 0.15f);
            repaint(R(1130, 30, 520, 36).toNearestInt());
        }
        bool pl = proc.playing.load();
        if (pl != lastPlaying) {
            lastPlaying = pl;
            repaint(R(1130, 30, 520, 36).toNearestInt());
        }
    }
    const int ch = proc.changed.load();
    if (ch != seenChange) {
        seenChange = ch;
        dirty = true;
        rebuild();
    }
    if (dirty)
        repaintDynamic();
    else {
        if (proc.playing.load() || view == View::Perf) {
            grid->repaint();
            display->repaint();
        } else if (msg.isNotEmpty())
            display->repaint();
        for (auto &k : keys)
            k->poll();
    }
}

/* ---- parameters for the encoders ---- */
juce::String T0x1cPanel::paramText(const juce::String &id)
{
    if (auto *p = proc.param(id))
        return p->getCurrentValueAsText();
    return {};
}
float T0x1cPanel::paramNorm(const juce::String &id)
{
    if (auto *p = proc.param(id))
        return p->getValue();
    return -1;
}
void T0x1cPanel::paramDelta(const juce::String &id, int d)
{
    if (auto *p = proc.param(id)) {
        float plain = p->convertFrom0to1(p->getValue()) + (float)d;
        p->setValueNotifyingHost(p->convertTo0to1(plain));
    }
}
void T0x1cPanel::paramReset(const juce::String &id)
{
    if (auto *p = proc.param(id)) {
        swtd::gestureBegin(p);
        p->setValueNotifyingHost(p->getDefaultValue());
        swtd::gestureEnd(p);
    }
}

/* ---- the pages: what the twelve encoders and ten soft keys do ---- */
/* ---- the pages: what the twelve encoders and ten soft keys do (one function each: smaller for the compiler) ---- */
void T0x1cPanel::pageTrack(std::vector<Slot> &s, SoftList &soft)
{

    Track &tr = trk();
    const int t = ti();
    auto P = [&](const juce::String &label, const char *what) {
        Slot x;
        juce::String id = T0x1cProcessor::tid(t, what);
        x.label = label;
        x.param = id;
        x.value = [this, id] { return paramText(id); };
        x.delta = [this, id](int d) { paramDelta(id, d); };
        x.reset = [this, id] { paramReset(id); };
        x.norm = [this, id] { return paramNorm(id); };
        return x;
    };
    auto D = [&](const juce::String &label, std::function<juce::String()> v, std::function<void(int)> d, std::function<void()> r,
                 std::function<float()> n = nullptr) {
        Slot x;
        x.label = label;
        x.value = std::move(v);
        x.delta = std::move(d);
        x.reset = std::move(r);
        x.norm = n ? std::move(n) : std::function<float()>([] { return -1.0f; });
        return x;
    };
    /* a list value: turning steps through it, a click opens it */
    auto List = [&](const juce::String &label, int count, std::function<int()> get, std::function<void(int)> setv, std::function<juce::String(int)> name) {
        Slot x = D(
            label, [get, name] { return name(get()); }, [get, setv, count](int d) { setv(juce::jlimit(0, count - 1, get() + (d > 0 ? 1 : -1))); },
            [setv] { setv(0); }, [get, count] { return count > 1 ? get() / (float)(count - 1) : 0.0f; });
        x.click = [this, count, get, setv, name] {
            juce::PopupMenu m;
            for (int k = 0; k < count; k++)
                m.addItem(k + 1, name(k), true, k == get());
            m.showMenuAsync(juce::PopupMenu::Options(), [this, setv](int r) {
                if (r > 0) {
                    proc.pushUndo();
                    setv(r - 1);
                    repaintDynamic();
                }
            });
        };
        return x;
    };
    auto stepVal = [this](std::function<int(const Step &)> get, std::function<juce::String(int)> fmt) {
        return [this, get, fmt]() -> juce::String {
            Step *st = firstSel();
            return st ? fmt(get(*st)) : juce::String("--");
        };
    };
    auto stepD = [this](std::function<void(Step &, int)> f) { return [this, f](int d) { forSel([&](Step &s, int) { f(s, d); }); }; };
    auto num = [](int v) { return juce::String(v); };
    auto pct = [](int v) { return juce::String(v) + "%"; };
    auto sgn = [](int v) { return (v > 0 ? "+" : "") + juce::String(v); };
    auto stepN = [this](std::function<float(const Step &)> f) {
        return [this, f]() -> float {
            Step *st = firstSel();
            return st ? f(*st) : -1.0f;
        };
    };

    (void)soft;
        s[0] = List(
            "MODE", (int)Mode::Count, [this] { return (int)trk().mode; },
            [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].mode = (Mode)v; }); }, [](int v) { return juce::String(modeName((Mode)v)); });
        s[1] = D(
            "LENGTH", [this] { return juce::String(pat().length); },
            [this](int d) { edit([&](Project &p) { auto &l = p.tracks[(size_t)ti()].pat().length; l = (uint8_t)juce::jlimit(1, kSteps, l + d); }); },
            [this] { edit([&](Project &p) { p.tracks[(size_t)ti()].pat().length = 16; }); }, [this] { return (pat().length - 1) / 63.0f; });
        s[2] = P("RATE", "rate");
        s[2].click = [this, t] {
            juce::PopupMenu m;
            for (int k = 0; k < kRates; k++)
                m.addItem(k + 1, rateName(k), true, k == trk().rate);
            m.showMenuAsync(juce::PopupMenu::Options(), [this, t](int r) {
                if (r > 0)
                    proc.setParam(T0x1cProcessor::tid(t, "rate"), (float)(r - 1));
            });
        };
        s[3] = List(
            "DIRECTION", (int)Dir::Count, [this] { return (int)trk().dir; },
            [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].dir = (Dir)v; }); }, [](int v) { return juce::String(dirName((Dir)v)); });
        s[4] = P("SWING", "swing");
        s[5] = P("HUMANIZE", "human");
        s[6] = P("TRANSPOSE", "transpose");
        s[7] = P("OCTAVE", "octave");
        s[8] = P("GATE %", "gate");
        s[9] = P("VELO %", "velo");
        s[10] = D(
            "CHANNEL", [this] { return juce::String(trk().channel); },
            [this](int d) { edit([&](Project &p) { auto &c = p.tracks[(size_t)ti()].channel; c = (uint8_t)juce::jlimit(1, 16, c + d); }); },
            [this] { edit([&](Project &p) { p.tracks[(size_t)ti()].channel = (uint8_t)(ti() + 1); }); }, [this] { return (trk().channel - 1) / 15.0f; });
        s[11] = List(
            "FOLLOW", kTracks + 1, [this] { return trk().follow + 1; },
            [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].follow = (int8_t)(v - 1); }); },
            [this](int v) {
                return v == 0 ? juce::String("OFF") : "T" + juce::String(v) + " " + juce::String(proc.project().tracks[(size_t)v - 1].name).substring(0, 6);
            });
        s[11].label = "HARMONIZE";
        soft = {{"MUTE", [this, t] { proc.setParam(T0x1cProcessor::tid(t, "mute"), trk().mute ? 0.0f : 1.0f); }},
                {"SOLO", [this, t] { proc.setParam(T0x1cProcessor::tid(t, "solo"), trk().solo ? 0.0f : 1.0f); }},
                {"KEYS", [this] {
                     proc.pushUndo();
                     edit([&](Project &p) { p.tracks[(size_t)ti()].keys = !p.tracks[(size_t)ti()].keys; });
                     say(trk().keys ? "KEYS ON: NOTES INTO T0X1C TRANSPOSE THIS TRACK (C3 = AS IS)" : "KEYS OFF");
                 }},
                {"RENAME", [this, t] { askRename(t); }},
                {"DEVICE", [this, t] { showDeviceMenu(softKeys[4], t); }},
                {"COPY TRK", [this] {
                     clip = pat();
                     hasClip = true;
                     say("PATTERN COPIED");
                 }},
                {"PASTE TRK", [this] {
                     if (!hasClip)
                         return;
                     proc.pushUndo();
                     edit([&](Project &p) { p.tracks[(size_t)ti()].pat() = clip; });
                 }},
                {"PREV TRK", [this] { selectTrack((ti() + kTracks - 1) % kTracks); }},
                {"NEXT TRK", [this] { selectTrack((ti() + 1) % kTracks); }},
                {"PREVIEW", [this] {
                     proc.preview = !proc.preview.load();
                     say(proc.preview.load() ? "PREVIEW SOUND ON" : "PREVIEW SOUND OFF: ONLY MIDI OUT");
                 }}};
}

void T0x1cPanel::pageStep(std::vector<Slot> &s, SoftList &soft)
{

    Track &tr = trk();
    const int t = ti();
    auto P = [&](const juce::String &label, const char *what) {
        Slot x;
        juce::String id = T0x1cProcessor::tid(t, what);
        x.label = label;
        x.param = id;
        x.value = [this, id] { return paramText(id); };
        x.delta = [this, id](int d) { paramDelta(id, d); };
        x.reset = [this, id] { paramReset(id); };
        x.norm = [this, id] { return paramNorm(id); };
        return x;
    };
    auto D = [&](const juce::String &label, std::function<juce::String()> v, std::function<void(int)> d, std::function<void()> r,
                 std::function<float()> n = nullptr) {
        Slot x;
        x.label = label;
        x.value = std::move(v);
        x.delta = std::move(d);
        x.reset = std::move(r);
        x.norm = n ? std::move(n) : std::function<float()>([] { return -1.0f; });
        return x;
    };
    /* a list value: turning steps through it, a click opens it */
    auto List = [&](const juce::String &label, int count, std::function<int()> get, std::function<void(int)> setv, std::function<juce::String(int)> name) {
        Slot x = D(
            label, [get, name] { return name(get()); }, [get, setv, count](int d) { setv(juce::jlimit(0, count - 1, get() + (d > 0 ? 1 : -1))); },
            [setv] { setv(0); }, [get, count] { return count > 1 ? get() / (float)(count - 1) : 0.0f; });
        x.click = [this, count, get, setv, name] {
            juce::PopupMenu m;
            for (int k = 0; k < count; k++)
                m.addItem(k + 1, name(k), true, k == get());
            m.showMenuAsync(juce::PopupMenu::Options(), [this, setv](int r) {
                if (r > 0) {
                    proc.pushUndo();
                    setv(r - 1);
                    repaintDynamic();
                }
            });
        };
        return x;
    };
    auto stepVal = [this](std::function<int(const Step &)> get, std::function<juce::String(int)> fmt) {
        return [this, get, fmt]() -> juce::String {
            Step *st = firstSel();
            return st ? fmt(get(*st)) : juce::String("--");
        };
    };
    auto stepD = [this](std::function<void(Step &, int)> f) { return [this, f](int d) { forSel([&](Step &s, int) { f(s, d); }); }; };
    auto num = [](int v) { return juce::String(v); };
    auto pct = [](int v) { return juce::String(v) + "%"; };
    auto sgn = [](int v) { return (v > 0 ? "+" : "") + juce::String(v); };
    auto stepN = [this](std::function<float(const Step &)> f) {
        return [this, f]() -> float {
            Step *st = firstSel();
            return st ? f(*st) : -1.0f;
        };
    };

    (void)soft;
        const Mode m = tr.mode;
        auto noteSlot = D(
            m == Mode::Chord ? "ROOT" : (m == Mode::Drum ? "SOUND" : "NOTE"),
            [this, m]() -> juce::String {
                if (m == Mode::Drum)
                    return drumName(pat().lanes[(size_t)selLane].note);
                Step *st = firstSel();
                return st && st->n > 0 ? juce::String(noteName(st->note[0])) : juce::String("--");
            },
            [this, m](int d) {
                if (m == Mode::Drum) {
                    edit([&](Project &p) {
                        auto &n = p.tracks[(size_t)ti()].pat().lanes[(size_t)selLane].note;
                        n = (uint8_t)juce::jlimit(0, 127, n + d);
                    });
                    return;
                }
                ScaleMap sc = scale();
                forSel([&](Step &s, int) {
                    for (int k = 0; k < s.n; k++) {
                        int n = s.note[(size_t)k];
                        s.note[(size_t)k] = (uint8_t)juce::jlimit(0, 127, sc.contains(n) && proc.project().scale != 0 ? sc.note(sc.index(n) + d) : n + d);
                    }
                });
            },
            nullptr, [this] {
                Step *st = firstSel();
                return st && st->n > 0 ? st->note[0] / 127.0f : -1.0f;
            });
        s[0] = noteSlot;
        s[1] = D("VELOCITY", stepVal([](const Step &x) { return (int)x.vel; }, num), stepD([](Step &x, int d) { x.vel = (uint8_t)juce::jlimit(1, 127, x.vel + d); }),
                 [this] { forSel([](Step &x, int) { x.vel = 100; }); }, stepN([](const Step &x) { return x.vel / 127.0f; }));
        s[2] = D("GATE", stepVal([](const Step &x) { return (int)x.gate; }, pct),
                 stepD([](Step &x, int d) { x.gate = (uint16_t)juce::jlimit(5, 1600, x.gate + d * (x.gate >= 100 ? 25 : 5)); }),
                 [this] { forSel([](Step &x, int) { x.gate = 50; }); }, stepN([](const Step &x) { return juce::jmin(1.0f, x.gate / 400.0f); }));
        s[3] = D("PROB", stepVal([](const Step &x) { return (int)x.prob; }, pct), stepD([](Step &x, int d) { x.prob = (uint8_t)juce::jlimit(0, 100, x.prob + d * 5); }),
                 [this] { forSel([](Step &x, int) { x.prob = 100; }); }, stepN([](const Step &x) { return x.prob / 100.0f; }));
        s[4] = List(
            "CONDITION", (int)Cond::Count, [this] { Step *st = firstSel(); return st ? (int)st->cond : 0; },
            [this](int v) { forSel([&](Step &x, int) { x.cond = (Cond)v; }); }, [](int v) { return juce::String(condName((Cond)v)); });
        s[5] = D("MICRO", stepVal([](const Step &x) { return (int)x.micro; }, sgn), stepD([](Step &x, int d) { x.micro = (int8_t)juce::jlimit(-50, 50, x.micro + d * 2); }),
                 [this] { forSel([](Step &x, int) { x.micro = 0; }); }, stepN([](const Step &x) { return (x.micro + 50) / 100.0f; }));
        auto ratch = D("RATCHET", stepVal([](const Step &x) { return (int)x.ratchet; }, [](int v) { return "x" + juce::String(v); }),
                       stepD([](Step &x, int d) { x.ratchet = (uint8_t)juce::jlimit(1, 8, x.ratchet + d); }), [this] { forSel([](Step &x, int) { x.ratchet = 1; }); },
                       stepN([](const Step &x) { return (x.ratchet - 1) / 7.0f; }));
        auto ramp = D("RAMP", stepVal([](const Step &x) { return (int)x.ramp; }, sgn), stepD([](Step &x, int d) { x.ramp = (int8_t)juce::jlimit(-100, 100, x.ramp + d * 10); }),
                      [this] { forSel([](Step &x, int) { x.ramp = 0; }); }, stepN([](const Step &x) { return (x.ramp + 100) / 200.0f; }));
        auto accel = D("ACCEL", stepVal([](const Step &x) { return (int)x.accel; }, sgn),
                       stepD([](Step &x, int d) { x.accel = (int8_t)juce::jlimit(-100, 100, x.accel + d * 10); }), [this] { forSel([](Step &x, int) { x.accel = 0; }); },
                       stepN([](const Step &x) { return (x.accel + 100) / 200.0f; }));
        auto accum = D("ACCUM", stepVal([](const Step &x) { return (int)x.accum; }, sgn), stepD([](Step &x, int d) { x.accum = (int8_t)juce::jlimit(-12, 12, x.accum + d); }),
                       [this] { forSel([](Step &x, int) { x.accum = 0; }); }, stepN([](const Step &x) { return (x.accum + 12) / 24.0f; }));
        auto range = D("ACC RANGE", stepVal([](const Step &x) { return (int)x.accumRange; }, num),
                       stepD([](Step &x, int d) { x.accumRange = (uint8_t)juce::jlimit(1, 36, x.accumRange + d); }),
                       [this] { forSel([](Step &x, int) { x.accumRange = 12; }); }, stepN([](const Step &x) { return (x.accumRange - 1) / 35.0f; }));
        auto strum = D("STRUM", stepVal([](const Step &x) { return (int)x.strum; }, pct), stepD([](Step &x, int d) { x.strum = (uint8_t)juce::jlimit(0, 100, x.strum + d * 5); }),
                       [this] { forSel([](Step &x, int) { x.strum = 0; }); }, stepN([](const Step &x) { return x.strum / 100.0f; }));
        if (m == Mode::Chord) {
            s[6] = List(
                "CHORD", (int)ChordType::Count, [this] { Step *st = firstSel(); return st ? (int)st->chord : 0; },
                [this](int v) { forSel([&](Step &x, int) { x.chord = (ChordType)v; }); }, [](int v) { return juce::String(chordName((ChordType)v)); });
            s[7] = D("INVERSION", stepVal([](const Step &x) { return (int)x.inversion; }, num),
                     stepD([](Step &x, int d) { x.inversion = (uint8_t)juce::jlimit(0, 3, x.inversion + d); }), [this] { forSel([](Step &x, int) { x.inversion = 0; }); },
                     stepN([](const Step &x) { return x.inversion / 3.0f; }));
            s[8] = List(
                "SPREAD", 3, [this] { Step *st = firstSel(); return st ? (int)st->spread : 0; }, [this](int v) { forSel([&](Step &x, int) { x.spread = (uint8_t)v; }); },
                [](int v) { static const char *n[] = {"CLOSE", "OPEN", "WIDE"}; return juce::String(n[v]); });
            s[9] = strum;
            s[10] = accum;
            s[11] = range;
        } else {
            s[6] = ratch;
            s[7] = ramp;
            s[8] = accel;
            s[9] = accum;
            s[10] = range;
            if (m == Mode::Poly)
                s[11] = strum;
            else if (m == Mode::Drum)
                s[11] = List(
                    "LANE", kLanes, [this] { return selLane; }, [this](int v) { selLane = v; repaintDynamic(); },
                    [this](int v) { return juce::String(v + 1) + " " + drumName(pat().lanes[(size_t)v].note); });
            else
                s[11] = D("OCTAVE", [] { return juce::String("+/-"); },
                          [this](int d) { forSel([&](Step &x, int) { for (int k = 0; k < juce::jmin((int)x.n, kPolyNotes); k++) x.note[(size_t)k] = (uint8_t)juce::jlimit(0, 127, x.note[(size_t)k] + (d > 0 ? 12 : -12)); }); },
                          nullptr);
        }
        if (m == Mode::Drum)
            s[11].undo = false;
        soft = {{"ALL", [this] { sel.reset(); for (int k = 0; k < pat().length; k++) sel[(size_t)k] = true; repaintDynamic(); }},
                {"NONE", [this] { sel.reset(); repaintDynamic(); }},
                {"< STEP", [this] { int i = firstSelIndex(); sel.reset(); sel[(size_t)((i <= 0 ? pat().length : i) - 1)] = true; stepPage = firstSelIndex() / 16; repaintDynamic(); }},
                {"STEP >", [this] { int i = firstSelIndex(); sel.reset(); sel[(size_t)((i + 1) % pat().length)] = true; stepPage = firstSelIndex() / 16; repaintDynamic(); }},
                {"TIE", [this] {
                     proc.pushUndo();
                     const int L = pat().length;
                     const int lane = laneNow();
                     edit([&](Project &p) {
                         auto &st = p.tracks[(size_t)ti()].pat().lanes[(size_t)lane].steps;
                         for (int i = 0; i < L; i++) {
                             if (!sel[(size_t)i] || !st[(size_t)i].on)
                                 continue;
                             int k = 1;
                             while (k < L && !st[(size_t)((i + k) % L)].on)
                                 k++;
                             st[(size_t)i].gate = (uint16_t)juce::jlimit(5, 1600, k * 100 + 5);
                         }
                     });
                     say("TIED TO THE NEXT NOTE");
                 }},
                {"COND +", [this] { proc.pushUndo(); forSel([](Step &x, int) { x.cond = (Cond)(((int)x.cond + 1) % (int)Cond::Count); }); }},
                {"RND VEL", [this] {
                     proc.pushUndo();
                     uint32_t sd = (uint32_t)juce::Random::getSystemRandom().nextInt();
                     forSel([&](Step &x, int i) { x.vel = (uint8_t)(60 + hash32(sd, (uint32_t)i) % 67); });
                 }},
                {"RND PROB", [this] {
                     proc.pushUndo();
                     uint32_t sd = (uint32_t)juce::Random::getSystemRandom().nextInt();
                     forSel([&](Step &x, int i) { x.prob = (uint8_t)(30 + (hash32(sd, (uint32_t)i) % 15) * 5); });
                 }},
                {"RESET", [this] { proc.pushUndo(); forSel([](Step &x, int) { bool on = x.on; auto n = x.n; auto nt = x.note; x = Step{}; x.on = on; x.n = n; x.note = nt; }); say("STEP SETTINGS RESET (NOTES KEPT)"); }},
                {"CLEAR", [this] { proc.pushUndo(); forSel([](Step &x, int) { x = Step{}; }); }}};
}

void T0x1cPanel::pageGen(std::vector<Slot> &s, SoftList &soft)
{

    Track &tr = trk();
    const int t = ti();
    auto P = [&](const juce::String &label, const char *what) {
        Slot x;
        juce::String id = T0x1cProcessor::tid(t, what);
        x.label = label;
        x.param = id;
        x.value = [this, id] { return paramText(id); };
        x.delta = [this, id](int d) { paramDelta(id, d); };
        x.reset = [this, id] { paramReset(id); };
        x.norm = [this, id] { return paramNorm(id); };
        return x;
    };
    auto D = [&](const juce::String &label, std::function<juce::String()> v, std::function<void(int)> d, std::function<void()> r,
                 std::function<float()> n = nullptr) {
        Slot x;
        x.label = label;
        x.value = std::move(v);
        x.delta = std::move(d);
        x.reset = std::move(r);
        x.norm = n ? std::move(n) : std::function<float()>([] { return -1.0f; });
        return x;
    };
    /* a list value: turning steps through it, a click opens it */
    auto List = [&](const juce::String &label, int count, std::function<int()> get, std::function<void(int)> setv, std::function<juce::String(int)> name) {
        Slot x = D(
            label, [get, name] { return name(get()); }, [get, setv, count](int d) { setv(juce::jlimit(0, count - 1, get() + (d > 0 ? 1 : -1))); },
            [setv] { setv(0); }, [get, count] { return count > 1 ? get() / (float)(count - 1) : 0.0f; });
        x.click = [this, count, get, setv, name] {
            juce::PopupMenu m;
            for (int k = 0; k < count; k++)
                m.addItem(k + 1, name(k), true, k == get());
            m.showMenuAsync(juce::PopupMenu::Options(), [this, setv](int r) {
                if (r > 0) {
                    proc.pushUndo();
                    setv(r - 1);
                    repaintDynamic();
                }
            });
        };
        return x;
    };
    auto stepVal = [this](std::function<int(const Step &)> get, std::function<juce::String(int)> fmt) {
        return [this, get, fmt]() -> juce::String {
            Step *st = firstSel();
            return st ? fmt(get(*st)) : juce::String("--");
        };
    };
    auto stepD = [this](std::function<void(Step &, int)> f) { return [this, f](int d) { forSel([&](Step &s, int) { f(s, d); }); }; };
    auto num = [](int v) { return juce::String(v); };
    auto pct = [](int v) { return juce::String(v) + "%"; };
    auto sgn = [](int v) { return (v > 0 ? "+" : "") + juce::String(v); };
    auto stepN = [this](std::function<float(const Step &)> f) {
        return [this, f]() -> float {
            Step *st = firstSel();
            return st ? f(*st) : -1.0f;
        };
    };

    (void)soft;
        auto G = [&](const juce::String &label, int *v, int lo, int hi, std::function<juce::String(int)> f = nullptr) {
            return D(label, [v, f] { return f ? f(*v) : juce::String(*v); }, [this, v, lo, hi](int d) { *v = juce::jlimit(lo, hi, *v + d); repaintDynamic(); },
                     nullptr, [v, lo, hi] { return (*v - lo) / (float)(hi - lo); });
        };
        s[0] = G("HITS", &genHits, 0, 32);
        s[1] = G("STEPS", &genSteps, 1, 64);
        s[2] = G("ROTATE", &genRot, -16, 16);
        s[3] = G("DENSITY", &genDensity, 5, 100, [](int v) { return juce::String(v) + "%"; });
        s[4] = G("RANGE", &genRange, 2, 24);
        s[5] = G("MUTATE", &mutateAmt, 5, 100, [](int v) { return juce::String(v) + "%"; });
        s[6] = G("DRUM STYLE", &drumStyle, 0, gen::kDrumStyles - 1, [](int v) { return juce::String(gen::drumStyleName(v)); });
        s[7] = G("PROGRESSION", &prog, 0, gen::kProgressions - 1, [](int v) { return juce::String(gen::progressionName(v)); });
        auto ST = [&](const juce::String &label, uint8_t Stoch::*f, int lo, int hi, const char *unit) {
            return D(
                label, [this, f, unit] { return juce::String((int)(trk().stoch.*f)) + unit; },
                [this, f, lo, hi](int d) { edit([&](Project &p) { auto &x = p.tracks[(size_t)ti()].stoch.*f; x = (uint8_t)juce::jlimit(lo, hi, x + d * (hi > 10 ? 5 : 1)); }); },
                nullptr, [this, f, lo, hi] { return ((trk().stoch.*f) - lo) / (float)(hi - lo); });
        };
        if (tr.mode == Mode::Stoch) {
            s[8] = ST("ST DENSITY", &Stoch::density, 0, 100, "%");
            s[9] = ST("ST CHANGE", &Stoch::change, 0, 100, "%");
            s[10] = ST("ST OCTAVES", &Stoch::octaves, 1, 3, "");
            s[11] = ST("ST VARY", &Stoch::velVar, 0, 100, "%");
        }
        auto act = [this](std::function<void(Project &)> f, juce::String what) {
            return [this, f, what] {
                proc.pushUndo();
                edit([&](Project &p) { f(p); });
                say(what);
            };
        };
        uint32_t sd = (uint32_t)juce::Time::getMillisecondCounter();
        soft = {{"EUCLID", act([this](Project &p) { gen::euclidFill(p, ti(), laneNow(), genHits, genSteps, genRot); },
                               "EUCLID " + juce::String(genHits) + "/" + juce::String(genSteps))},
                {"RANDOM", act([this, sd](Project &p) { gen::randomMelody(p, ti(), genDensity, genRange, sd); }, "A NEW MELODY (IN KEY)")},
                {"MUTATE", act([this, sd](Project &p) { gen::mutate(p, ti(), mutateAmt, sd); }, "MUTATED")},
                {"DRUMS", act([this, sd](Project &p) {
                     p.tracks[(size_t)ti()].mode = Mode::Drum;
                     gen::randomDrums(p, ti(), drumStyle, sd);
                 }, "DRUMS: " + juce::String(gen::drumStyleName(drumStyle)))},
                {"CHORDS", act([this, sd](Project &p) {
                     p.tracks[(size_t)ti()].mode = Mode::Chord;
                     gen::chordProgression(p, ti(), prog, sd);
                 }, "CHORDS: " + juce::String(gen::progressionName(prog)))},
                {"< SHIFT", act([this](Project &p) { gen::shift(p, ti(), laneNow(), -1); }, "SHIFTED LEFT")},
                {"SHIFT >", act([this](Project &p) { gen::shift(p, ti(), laneNow(), 1); }, "SHIFTED RIGHT")},
                {"REVERSE", act([this](Project &p) { gen::reverse(p, ti(), laneNow()); }, "REVERSED")},
                {"x2 LEN", act([this](Project &p) { gen::doubleLength(p, ti()); }, "DOUBLED")},
                {"/2 LEN", act([this](Project &p) { gen::halfLength(p, ti()); }, "HALVED")}};
}

void T0x1cPanel::pageMod(std::vector<Slot> &s, SoftList &soft)
{

    Track &tr = trk();
    const int t = ti();
    auto P = [&](const juce::String &label, const char *what) {
        Slot x;
        juce::String id = T0x1cProcessor::tid(t, what);
        x.label = label;
        x.param = id;
        x.value = [this, id] { return paramText(id); };
        x.delta = [this, id](int d) { paramDelta(id, d); };
        x.reset = [this, id] { paramReset(id); };
        x.norm = [this, id] { return paramNorm(id); };
        return x;
    };
    auto D = [&](const juce::String &label, std::function<juce::String()> v, std::function<void(int)> d, std::function<void()> r,
                 std::function<float()> n = nullptr) {
        Slot x;
        x.label = label;
        x.value = std::move(v);
        x.delta = std::move(d);
        x.reset = std::move(r);
        x.norm = n ? std::move(n) : std::function<float()>([] { return -1.0f; });
        return x;
    };
    /* a list value: turning steps through it, a click opens it */
    auto List = [&](const juce::String &label, int count, std::function<int()> get, std::function<void(int)> setv, std::function<juce::String(int)> name) {
        Slot x = D(
            label, [get, name] { return name(get()); }, [get, setv, count](int d) { setv(juce::jlimit(0, count - 1, get() + (d > 0 ? 1 : -1))); },
            [setv] { setv(0); }, [get, count] { return count > 1 ? get() / (float)(count - 1) : 0.0f; });
        x.click = [this, count, get, setv, name] {
            juce::PopupMenu m;
            for (int k = 0; k < count; k++)
                m.addItem(k + 1, name(k), true, k == get());
            m.showMenuAsync(juce::PopupMenu::Options(), [this, setv](int r) {
                if (r > 0) {
                    proc.pushUndo();
                    setv(r - 1);
                    repaintDynamic();
                }
            });
        };
        return x;
    };
    auto stepVal = [this](std::function<int(const Step &)> get, std::function<juce::String(int)> fmt) {
        return [this, get, fmt]() -> juce::String {
            Step *st = firstSel();
            return st ? fmt(get(*st)) : juce::String("--");
        };
    };
    auto stepD = [this](std::function<void(Step &, int)> f) { return [this, f](int d) { forSel([&](Step &s, int) { f(s, d); }); }; };
    auto num = [](int v) { return juce::String(v); };
    auto pct = [](int v) { return juce::String(v) + "%"; };
    auto sgn = [](int v) { return (v > 0 ? "+" : "") + juce::String(v); };
    auto stepN = [this](std::function<float(const Step &)> f) {
        return [this, f]() -> float {
            Step *st = firstSel();
            return st ? f(*st) : -1.0f;
        };
    };

    (void)soft;
        auto ccName = [](int v) { return v == 0 ? juce::String("OFF") : v == 128 ? juce::String("BEND") : v == 129 ? juce::String("AFTERT") : "CC " + juce::String(v); };
        for (int k = 0; k < kModLanes; k++)
            s[(size_t)k] = D(
                "LANE " + juce::String(k + 1), [this, k, ccName] { return ccName(trk().mods[(size_t)k].cc); },
                [this, k](int d) { edit([&](Project &p) { auto &c = p.tracks[(size_t)ti()].mods[(size_t)k].cc; c = (uint8_t)juce::jlimit(0, 129, c + d); }); modLane = k; },
                [this, k] { edit([&](Project &p) { p.tracks[(size_t)ti()].mods[(size_t)k].cc = 0; }); }, [this, k] { return trk().mods[(size_t)k].cc / 129.0f; });
        s[4] = List(
            "LFO SHAPE", 6, [this] { return (int)trk().lfo.shape; }, [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].lfo.shape = (uint8_t)v; }); },
            [](int v) { return juce::String(lfoShapeName(v)); });
        s[5] = List(
            "LFO RATE", 10, [this] { return (int)trk().lfo.rate; }, [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].lfo.rate = (uint8_t)v; }); },
            [](int v) { return juce::String(lfoRateName(v)); });
        s[6] = D("LFO DEPTH", [this] { return juce::String(trk().lfo.depth); },
                 [this](int d) { edit([&](Project &p) { auto &x = p.tracks[(size_t)ti()].lfo.depth; x = (uint8_t)juce::jlimit(0, 127, x + d); }); },
                 [this] { edit([&](Project &p) { p.tracks[(size_t)ti()].lfo.depth = 0; }); }, [this] { return trk().lfo.depth / 127.0f; });
        s[7] = D("LFO CENTER", [this] { return juce::String(trk().lfo.center); },
                 [this](int d) { edit([&](Project &p) { auto &x = p.tracks[(size_t)ti()].lfo.center; x = (uint8_t)juce::jlimit(0, 127, x + d); }); },
                 [this] { edit([&](Project &p) { p.tracks[(size_t)ti()].lfo.center = 64; }); }, [this] { return trk().lfo.center / 127.0f; });
        s[8] = D("LFO TO", [this, ccName] { return ccName(trk().lfo.cc); },
                 [this](int d) { edit([&](Project &p) { auto &c = p.tracks[(size_t)ti()].lfo.cc; c = (uint8_t)juce::jlimit(0, 129, c + d); }); },
                 [this] { edit([&](Project &p) { p.tracks[(size_t)ti()].lfo.cc = 0; }); }, [this] { return trk().lfo.cc / 129.0f; });
        s[9] = List(
            "GRID SHOWS", kModLanes, [this] { return modLane; }, [this](int v) { modLane = v; repaintDynamic(); },
            [](int v) { return "LANE " + juce::String(v + 1); });
        s[9].undo = false;
        s[10] = D("STEP VALUE", stepVal([this](const Step &x) { return (int)x.mod[(size_t)modLane]; }, [](int v) { return v < 0 ? juce::String("--") : juce::String(v); }),
                  [this](int d) { forSel([&](Step &x, int) { auto &m = x.mod[(size_t)modLane]; m = (int8_t)juce::jlimit(-1, 127, (m < 0 ? 63 : m) + d); }); },
                  [this] { forSel([&](Step &x, int) { x.mod[(size_t)modLane] = -1; }); },
                  stepN([this](const Step &x) { return x.mod[(size_t)modLane] < 0 ? -1.0f : x.mod[(size_t)modLane] / 127.0f; }));
        soft = {{"LANE 1", [this] { modLane = 0; setView(View::Mod); }},
                {"LANE 2", [this] { modLane = 1; setView(View::Mod); }},
                {"LANE 3", [this] { modLane = 2; setView(View::Mod); }},
                {"LANE 4", [this] { modLane = 3; setView(View::Mod); }},
                {"CUTOFF", [this] { proc.pushUndo(); edit([&](Project &p) { p.tracks[(size_t)ti()].mods[(size_t)modLane].cc = 74; }); say("LANE " + juce::String(modLane + 1) + " SENDS CC 74 (CUTOFF)"); }},
                {"RESO", [this] { proc.pushUndo(); edit([&](Project &p) { p.tracks[(size_t)ti()].mods[(size_t)modLane].cc = 71; }); say("LANE " + juce::String(modLane + 1) + " SENDS CC 71 (RESONANCE)"); }},
                {"RAMP UP", [this] {
                     proc.pushUndo();
                     const int L = pat().length, lane = laneNow();
                     edit([&](Project &p) { for (int i = 0; i < L; i++) p.tracks[(size_t)ti()].pat().lanes[(size_t)lane].steps[(size_t)i].mod[(size_t)modLane] = (int8_t)(i * 127 / juce::jmax(1, L - 1)); });
                 }},
                {"RANDOM", [this] {
                     proc.pushUndo();
                     const int L = pat().length, lane = laneNow();
                     uint32_t sd = (uint32_t)juce::Time::getMillisecondCounter();
                     edit([&](Project &p) { for (int i = 0; i < L; i++) p.tracks[(size_t)ti()].pat().lanes[(size_t)lane].steps[(size_t)i].mod[(size_t)modLane] = (int8_t)(hash32(sd, (uint32_t)i) % 128); });
                 }},
                {"SMOOTH", [this] {
                     proc.pushUndo();
                     const int L = pat().length, lane = laneNow();
                     edit([&](Project &p) {
                         auto &st = p.tracks[(size_t)ti()].pat().lanes[(size_t)lane].steps;
                         std::array<int, kSteps> v{};
                         for (int i = 0; i < L; i++) v[(size_t)i] = st[(size_t)i].mod[(size_t)modLane];
                         for (int i = 0; i < L; i++) {
                             int a = v[(size_t)((i + L - 1) % L)], b = v[(size_t)i], c = v[(size_t)((i + 1) % L)];
                             if (a >= 0 && b >= 0 && c >= 0) st[(size_t)i].mod[(size_t)modLane] = (int8_t)((a + 2 * b + c) / 4);
                         }
                     });
                 }},
                {"CLR LANE", [this] {
                     proc.pushUndo();
                     const int lane = laneNow();
                     edit([&](Project &p) { for (auto &x : p.tracks[(size_t)ti()].pat().lanes[(size_t)lane].steps) x.mod[(size_t)modLane] = -1; });
                 }}};
}

void T0x1cPanel::pageSetup(std::vector<Slot> &s, SoftList &soft)
{

    Track &tr = trk();
    const int t = ti();
    auto P = [&](const juce::String &label, const char *what) {
        Slot x;
        juce::String id = T0x1cProcessor::tid(t, what);
        x.label = label;
        x.param = id;
        x.value = [this, id] { return paramText(id); };
        x.delta = [this, id](int d) { paramDelta(id, d); };
        x.reset = [this, id] { paramReset(id); };
        x.norm = [this, id] { return paramNorm(id); };
        return x;
    };
    auto D = [&](const juce::String &label, std::function<juce::String()> v, std::function<void(int)> d, std::function<void()> r,
                 std::function<float()> n = nullptr) {
        Slot x;
        x.label = label;
        x.value = std::move(v);
        x.delta = std::move(d);
        x.reset = std::move(r);
        x.norm = n ? std::move(n) : std::function<float()>([] { return -1.0f; });
        return x;
    };
    /* a list value: turning steps through it, a click opens it */
    auto List = [&](const juce::String &label, int count, std::function<int()> get, std::function<void(int)> setv, std::function<juce::String(int)> name) {
        Slot x = D(
            label, [get, name] { return name(get()); }, [get, setv, count](int d) { setv(juce::jlimit(0, count - 1, get() + (d > 0 ? 1 : -1))); },
            [setv] { setv(0); }, [get, count] { return count > 1 ? get() / (float)(count - 1) : 0.0f; });
        x.click = [this, count, get, setv, name] {
            juce::PopupMenu m;
            for (int k = 0; k < count; k++)
                m.addItem(k + 1, name(k), true, k == get());
            m.showMenuAsync(juce::PopupMenu::Options(), [this, setv](int r) {
                if (r > 0) {
                    proc.pushUndo();
                    setv(r - 1);
                    repaintDynamic();
                }
            });
        };
        return x;
    };
    auto stepVal = [this](std::function<int(const Step &)> get, std::function<juce::String(int)> fmt) {
        return [this, get, fmt]() -> juce::String {
            Step *st = firstSel();
            return st ? fmt(get(*st)) : juce::String("--");
        };
    };
    auto stepD = [this](std::function<void(Step &, int)> f) { return [this, f](int d) { forSel([&](Step &s, int) { f(s, d); }); }; };
    auto num = [](int v) { return juce::String(v); };
    auto pct = [](int v) { return juce::String(v) + "%"; };
    auto sgn = [](int v) { return (v > 0 ? "+" : "") + juce::String(v); };
    auto stepN = [this](std::function<float(const Step &)> f) {
        return [this, f]() -> float {
            Step *st = firstSel();
            return st ? f(*st) : -1.0f;
        };
    };

    (void)soft;
        static const char *roots[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        s[0] = List(
            "KEY", 12, [this] { return (int)proc.project().root; }, [this](int v) { proc.setKey(v, proc.project().scale); },
            [](int v) { return juce::String(roots[v]); });
        s[0].delta = [this](int d) { proc.setKey(juce::jlimit(0, 11, proc.project().root + d), proc.project().scale); };
        s[1] = List(
            "SCALE", kScales, [this] { return (int)proc.project().scale; }, [this](int v) { proc.setKey(proc.project().root, v); },
            [](int v) { return juce::String(scaleName(v)); });
        s[1].delta = [this](int d) { proc.setKey(proc.project().root, juce::jlimit(0, kScales - 1, proc.project().scale + d)); };
        s[2] = List(
            "QUANTIZE", 3, [this] { return (int)proc.project().sceneQuant; }, [this](int v) { edit([&](Project &p) { p.sceneQuant = (uint8_t)v; }); },
            [](int v) { static const char *n[] = {"AT ONCE", "NEXT BAR", "PATT END"}; return juce::String(n[v]); });
        s[3] = D("BPM", [this] { return juce::String(proc.project().bpm, 1); },
                 [this](int d) { edit([&](Project &p) { p.bpm = juce::jlimit(20.0, 300.0, p.bpm + d); }); },
                 [this] { edit([&](Project &p) { p.bpm = 120.0; }); }, [this] { return (float)((proc.project().bpm - 20.0) / 280.0); });
        s[4] = List(
            "FLOW FX", (int)Flow::Count, [this] { return (int)trk().flow; }, [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].flow = (Flow)v; }); },
            [](int v) { return juce::String(flowName((Flow)v)); });
        s[5] = List(
            "KEYS", 2, [this] { return trk().keys ? 1 : 0; }, [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].keys = v != 0; }); },
            [](int v) { return juce::String(v ? "FOLLOW" : "OFF"); });
        s[6] = List(
            "VOICE", 5, [this] { return (int)trk().voice; }, [this](int v) { edit([&](Project &p) { p.tracks[(size_t)ti()].voice = (uint8_t)v; }); },
            [](int v) { static const char *n[] = {"AUTO", "PLUCK", "PAD", "BASS", "DRUMS"}; return juce::String(n[v]); });
        s[7] = D("DEVICE", [this] { return trk().device.empty() ? juce::String("--") : juce::String(trk().device); }, [this](int) {}, nullptr);
        s[7].click = [this, t] { showDeviceMenu(encs[7].get(), t); };
        s[8] = D("SEED", [this] { return juce::String::toHexString((int)(proc.project().seed & 0xFFFF)).toUpperCase(); },
                 [this](int d) { edit([&](Project &p) { p.seed = (uint32_t)((int)p.seed + d); }); }, nullptr);
        s[9] = List(
            "PREVIEW", 2, [this] { return proc.preview.load() ? 1 : 0; }, [this](int v) { proc.preview = v != 0; }, [](int v) { return juce::String(v ? "ON" : "OFF"); });
        s[10] = List(
            "THRU", 2, [this] { return proc.thru.load() ? 1 : 0; }, [this](int v) { proc.thru = v != 0; }, [](int v) { return juce::String(v ? "ON" : "OFF"); });
        s[11] = List(
            "CLOCK OUT", 2, [this] { return proc.clockOut.load() ? 1 : 0; }, [this](int v) { proc.clockOut = v != 0; }, [](int v) { return juce::String(v ? "ON" : "OFF"); });
        for (int k : {9, 10, 11})
            s[(size_t)k].undo = false;
        soft = {{"NEW SEED", [this] {
                     proc.pushUndo();
                     edit([&](Project &p) { p.seed = (uint32_t)juce::Random::getSystemRandom().nextInt(); });
                     say("NEW SEED: EVERY PROBABILITY AND STOCH TRACK ROLLS NEW DICE");
                 }},
                {"LINK BR41NROD", [this] {
                     devices = br41nrod::devices();
                     say(devices.isEmpty() ? "NO BR41NROD RIG FOUND (START BR41NROD ONCE, ADD YOUR DEVICES)"
                                           : "BR41NROD: " + juce::String(devices.size()) + " DEVICES. TRACK: RIGHT-CLICK > DEVICE");
                 }},
                {"FOLDER", [] { T0x1cProcessor::userFolder().createDirectory(); T0x1cProcessor::userFolder().startAsProcess(); }},
                {"ALL CH 1-8", [this] {
                     proc.pushUndo();
                     edit([&](Project &p) { for (int k = 0; k < kTracks; k++) p.tracks[(size_t)k].channel = (uint8_t)(k + 1); });
                     say("TRACK 1-8 ON CHANNEL 1-8");
                 }},
                {"PANIC", [this] {
                     proc.panic = true;
                     say("ALL NOTES OFF (EVERY CHANNEL)");
                 }}};
}

void T0x1cPanel::rebuild()
{
    std::vector<Slot> s(12);
    SoftList soft;
    switch (page) {
    case Page::Track: pageTrack(s, soft); break;
    case Page::Step: pageStep(s, soft); break;
    case Page::Gen: pageGen(s, soft); break;
    case Page::Mod: pageMod(s, soft); break;
    case Page::Setup: pageSetup(s, soft); break;
    }
    for (int i = 0; i < 12; i++) {
        encs[(size_t)i]->set(s[(size_t)i]);
        encs[(size_t)i]->setTooltip(s[(size_t)i].param.isNotEmpty() ? s[(size_t)i].label + ": automatable. Right-click: MIDI learn and automation (host menu)." : juce::String());
    }
    for (size_t i = 0; i < softKeys.size(); i++) {
        auto *k = softKeys[i];
        if (i < soft.size()) {
            k->text = soft[i].first;
            auto f = soft[i].second;
            k->click = [this, f](const juce::ModifierKeys &) {
                f();
                repaintDynamic();
            };
            k->setVisible(true);
        } else {
            k->text = {};
            k->click = nullptr;
            k->setVisible(false);
        }
        k->on = nullptr;
        if (page == Page::Track && i == 0)
            k->on = [this] { return trk().mute ? 1.0f : 0.0f; };
        if (page == Page::Track && i == 1)
            k->on = [this] { return trk().solo ? 1.0f : 0.0f; };
        if (page == Page::Track && i == 2)
            k->on = [this] { return trk().keys ? 1.0f : 0.0f; };
        if (page == Page::Track && i == 9)
            k->on = [this] { return proc.preview.load() ? 1.0f : 0.0f; };
        if (page == Page::Mod && i < 4)
            k->on = [this, i] { return modLane == (int)i ? 1.0f : 0.0f; };
        k->lastOn = -2;
        k->repaint();
    }
}

/* ---- projects, names, devices ---- */
void T0x1cPanel::showPresetMenu(juce::Component *c)
{
    juce::PopupMenu m;
    auto list = proc.userProjects();
    m.addSectionHeader("FACTORY");
    for (int i = 0; i < factoryCount(); i++)
        m.addItem(1 + i, factoryName(i), true, proc.presetIndex == i);
    m.addSectionHeader("YOURS");
    if (list.isEmpty())
        m.addItem(-1, "(none yet: SAVE makes one)", false);
    for (int i = 0; i < list.size(); i++)
        m.addItem(100 + i, list[i].getFileNameWithoutExtension(), true, proc.presetIndex == factoryCount() + i);
    m.addSeparator();
    m.addItem(900, "Save as...");
    m.addItem(901, "Open a .t0x1c file...");
    m.addItem(902, "Show the folder");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(c), [this, list, here = juce::Component::SafePointer<juce::Component>(this)](int r) {
        if (r == 0 || here == nullptr) return;   /* (nothing chosen, or the window was closed under the open menu: this is gone) */
        if (r >= 1 && r <= factoryCount()) {
            auto p = std::make_unique<Project>();
            factoryProject(r - 1, *p);
            proc.loadProject(*p);
            proc.presetIndex = r - 1;
            say("LOADED " + juce::String(factoryName(r - 1)));
        } else if (r >= 100 && r < 900) {
            if (proc.loadProjectFile(list[r - 100])) {
                proc.presetIndex = factoryCount() + r - 100;
                say("LOADED " + list[r - 100].getFileNameWithoutExtension());
            }
        } else if (r == 900)
            askSave();
        else if (r == 901) {
            chooser = std::make_unique<juce::FileChooser>("Open a T0X1C project", T0x1cProcessor::userFolder(), "*.t0x1c");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser &fc) {
                auto f = fc.getResult();
                if (f.existsAsFile() && proc.loadProjectFile(f))
                    say("LOADED " + f.getFileNameWithoutExtension());
            });
        } else if (r == 902) {
            T0x1cProcessor::userFolder().createDirectory();
            T0x1cProcessor::userFolder().startAsProcess();
        }
        sel.reset();
        fitView();
        rebuild();
        repaintDynamic();
    });
}

void T0x1cPanel::stepPreset(int d)
{
    auto list = proc.userProjects();
    const int n = factoryCount() + list.size();
    int i = ((proc.presetIndex + d) % n + n) % n;
    if (i < factoryCount()) {
        auto p = std::make_unique<Project>();
        factoryProject(i, *p);
        proc.loadProject(*p);
    } else if (!proc.loadProjectFile(list[i - factoryCount()]))
        return;
    proc.presetIndex = i;
    sel.reset();
    fitView();
    say("LOADED " + proc.projectName().toUpperCase(), 2.0);
    rebuild();
    repaintDynamic();
}

void T0x1cPanel::askSave()
{
    auto *w = new juce::AlertWindow("SAVE PROJECT", "A name for this project (it goes into Documents / SWTD AUDIO / T0X1C Projects):", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor("name", proc.projectName());
    w->addButton("SAVE", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("CANCEL", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(true, juce::ModalCallbackFunction::create([this, w](int r) {
                           if (r == 1) {
                               auto name = w->getTextEditorContents("name");
                               say(proc.saveUserProject(name) ? "SAVED " + name.toUpperCase() : juce::String("COULD NOT SAVE"));
                               repaintDynamic();
                           }
                       }),
                       true);
}

void T0x1cPanel::askRename(int t)
{
    auto *w = new juce::AlertWindow("RENAME TRACK " + juce::String(t + 1), {}, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor("name", juce::String(proc.project().tracks[(size_t)t].name));
    w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("CANCEL", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(true, juce::ModalCallbackFunction::create([this, w, t](int r) {
                           if (r == 1) {
                               auto name = w->getTextEditorContents("name").trim().toUpperCase().substring(0, 14);
                               if (name.isNotEmpty()) {
                                   proc.pushUndo();
                                   edit([&](Project &p) { p.tracks[(size_t)t].name = name.toStdString(); });
                               }
                               repaintDynamic();
                           }
                       }),
                       true);
}

void T0x1cPanel::showDeviceMenu(juce::Component *c, int t)
{
    devices = br41nrod::devices();
    juce::PopupMenu m;
    m.addSectionHeader("BR41NROD DEVICES");
    if (devices.isEmpty())
        m.addItem(-1, "No BR41NROD rig found on this computer", false);
    for (int i = 0; i < devices.size(); i++)
        m.addItem(1 + i, devices[i].port + "  (" + devices[i].role + ", ch " + juce::String(devices[i].channel) + ")");
    m.addSeparator();
    m.addItem(999, "None");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(c), [this, t](int r) {
        if (r <= 0)
            return;
        proc.pushUndo();
        if (r == 999) {
            edit([&](Project &p) { p.tracks[(size_t)t].device.clear(); });
        } else {
            auto d = devices[r - 1];
            edit([&](Project &p) {
                Track &tr = p.tracks[(size_t)t];
                tr.device = d.port.toStdString();
                tr.channel = (uint8_t)d.channel;
                tr.name = d.port.toUpperCase().substring(0, 14).toStdString();
                if (d.role.containsIgnoreCase("drum"))
                    tr.mode = Mode::Drum;
            });
            say("T" + juce::String(t + 1) + " PLAYS " + d.port.toUpperCase() + " (CH " + juce::String(d.channel) + ")");
        }
        rebuild();
        repaintDynamic();
    });
}

/* ---- the picture ---- */
void T0x1cPanel::drawBackground(juce::Graphics &g)
{
    g.fillAll(col::bg);
    /* the name: T-zero-X-one-C, the zero with its slash */
    {
        auto logo = R(34, 10, 240, 70);
        g.setFont(fonts.heavy(76.0f));
        g.setColour(col::lime);
        g.drawText("T0X1C", logo, juce::Justification::centredLeft);
        juce::GlyphArrangement ga;
        ga.addFittedText(fonts.heavy(76.0f), "T0X1C", logo.getX(), logo.getY(), logo.getWidth(), logo.getHeight(), juce::Justification::centredLeft, 1);
        if (ga.getNumGlyphs() >= 2) {
            auto z = ga.getBoundingBox(1, 1, true).reduced(6.0f, 14.0f);
            g.drawLine(z.getX() + 2, z.getBottom() - 2, z.getRight() - 2, z.getY() + 2, 5.0f);
        }
        g.setFont(fonts.label(19.0f));
        g.setColour(col::textDim);
        g.drawText("PERFORMANCE SEQUENCER", R(230, 24, 260, 22), juce::Justification::centredLeft);
        g.setColour(col::brand);
        g.drawText("SWTD AUDIO", R(230, 46, 260, 22), juce::Justification::centredLeft);
        g.setFont(fonts.label(17.0f));
        g.setColour(col::textDim);
        g.drawText("V" JucePlugin_VersionString, R(1500, 38, 140, 20), juce::Justification::centredRight);
    }
    /* the frames: an elbow over the tracks into a bar over the display; its mirror over the controls; the bars
     * between the rows. The section names sit in the bars, in black. */
    g.setColour(col::lilac);
    g.fillPath(look::elbow(40, 302, 1190, 96, 22, 124, 28, 6, true));
    g.setColour(col::sky);
    g.fillPath(look::elbow(1590, 1640, 1210, 96, 22, 124, 28, 6, false));
    auto bar = [&](R r, juce::Colour c) { look::block(g, r, c, r.getHeight() * 0.5f); };
    bar(R(40, 774, 262, 16), col::coral);
    bar(R(320, 774, 870, 16), col::sand);
    bar(R(1210, 774, 430, 16), col::steel);
    bar(R(320, 886, 870, 16), col::lilac);
    auto lab = [&](const char *s, float x, float y) {
        g.setFont(fonts.label(17.0f));
        g.setColour(col::ink);
        g.drawText(s, R(x, y, 300, 18), juce::Justification::centredLeft);
    };
    lab("TRACKS", 46, 98);
    lab("DISPLAY", 326, 98);
    lab("CONTROL", 1216, 98);
    lab("PERFORM", 52, 773);
    lab("STEPS", 332, 773);
    lab("PATTERNS", 332 + 4 * 72.5f, 773);
    lab("GRID", 1100, 773);
    lab("TRANSPORT", 1222, 773);
    lab("SCENES", 332, 885);
    lab("EDIT", 332 + 8 * 72.5f, 885);
}

void T0x1cPanel::paint(juce::Graphics &g)
{
    const float s = (float)g.getInternalContext().getPhysicalPixelScaleFactor();
    if (bg.isNull() || std::abs(s - bgScale) > 0.05f) {
        bgScale = juce::jlimit(0.25f, 4.0f, s);
        bg = juce::Image(juce::Image::RGB, (int)std::ceil(T0x1cEditor::W * bgScale), (int)std::ceil(T0x1cEditor::H * bgScale), true);
        juce::Graphics ig(bg);
        ig.addTransform(juce::AffineTransform::scale(bgScale));
        drawBackground(ig);
    }
    g.drawImageTransformed(bg, juce::AffineTransform::scale(1.0f / bgScale));

    /* the header's lamps: MIDI coming in, the clock T0X1C runs on, BR41NROD */
    {
        auto lamp = [&](float x, const juce::String &t, juce::Colour c, float L) {
            auto d = R(x, 41, 12, 12);
            g.setColour(L > 0.05f ? col::off.interpolatedWith(c, 0.3f + 0.7f * L) : col::off);
            g.fillRect(d);
            g.setFont(fonts.label(19.0f));
            g.setColour(col::textDim);
            g.drawText(t, R(x + 20, 36, 160, 22), juce::Justification::centredLeft);
        };
        lamp(1130, "MIDI IN", col::lime, inputLevel);
        const bool host = proc.hostPlaying.load();
        lamp(1240, proc.isStandalone() ? "OWN CLOCK" : (host ? "DAW SYNC" : (proc.playing.load() ? "OWN CLOCK" : "DAW SYNC")), col::toxic,
             proc.playing.load() ? 1.0f : 0.15f);
        lamp(1380, devices.isEmpty() ? "NO BR41NROD" : "BR41NROD " + juce::String(devices.size()), col::brand, devices.isEmpty() ? 0.0f : 0.8f);
    }

    /* the row labels: notes, lanes, weights, tracks */
    Track &tr = trk();
    const float rh = place::grid.getHeight() / 8.0f;
    ScaleMap sc = scale();
    g.setFont(fonts.label(16.0f));
    for (int r = 0; r < 8; r++) {
        auto b = R(place::labels.getX(), place::labels.getY() + r * rh, place::labels.getWidth() + 2, rh);
        juce::String t;
        if (view == View::Perf)
            t = "T" + juce::String(r + 1);
        else if (view == View::Notes) {
            if (tr.mode == Mode::Drum)
                t = drumName(tr.pat().lanes[(size_t)(7 - r)].note).substring(0, 5);
            else if (tr.mode == Mode::Stoch)
                t = r == 0 ? "RHY" : juce::String(8 - r);
            else
                t = noteName(sc.note(tr.viewBase + 7 - r));
        } else if (r == 0)
            t = "MAX";
        else if (r == 7)
            t = "MIN";
        bool hot = view == View::Notes && tr.mode == Mode::Drum && 7 - r == selLane;
        g.setColour(hot ? look::track(ti()) : col::textDim);
        g.drawFittedText(t, b.toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
}

/* ============================================================================ the editor === */
T0x1cEditor::T0x1cEditor(T0x1cProcessor &p) : AudioProcessorEditor(&p), proc(p)
{
    panel = std::make_unique<T0x1cPanel>(p);
    addAndMakeVisible(*panel);
    panel->setBounds(0, 0, W, H);
    kofi.setBounds(1649, 37, 22, 22);
    panel->addAndMakeVisible(kofi);
    zoom = std::make_unique<szoom::Driver>(*this, *panel, (float)W, (float)H, col::lime, col::ink, nullptr);
    {
        juce::Font f = panel->fonts.label(17.0f);
        std::vector<szoom::Section> v;
        auto add = [&](R area, const char *name, float x, float y) { v.push_back({area.expanded(6.0f), szoom::tabFor(name, f, x, y, 18.0f)}); };
        add(place::tracks, "TRACKS", 46, 98);
        add(place::display.getUnion(place::soft), "DISPLAY", 326, 98);
        add(place::tabs.getUnion(place::encoders), "CONTROL", 1216, 98);
        add(place::grid.getUnion(place::labels), "GRID", 1100, 773);
        add(place::perform, "PERFORM", 52, 773);
        zoom->setSections(v);
    }
    const double w = W, h = H;
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    double fit = juce::jmin((area.getWidth() - 40) / w, (area.getHeight() - 90) / h);
    fit = juce::jlimit(0.45, 1.6, fit);
    /* the very first time: its own size (100 %), smaller only where the screen is too small for it (then 78 % of the
     * screen's width, 74 % of its height). Never larger: on a 4K screen "as large as the screen allows" was huge. */
    const double first = juce::jlimit(0.45, juce::jmin(1.0, fit), juce::jmin(area.getWidth() * 0.78 / w, area.getHeight() * 0.74 / h));
    setResizable(true, true);
    setResizeLimits((int)(w * 0.45), (int)(h * 0.45), (int)(w * juce::jmax(0.5, fit)), (int)(h * juce::jmax(0.5, fit)));
    getConstrainer()->setFixedAspectRatio(w / h);
    double s = proc.uiScaleSet ? (double)proc.uiScale.load() : winsize::last("T0X1C Window", first);
    s = juce::jlimit(0.45, juce::jmax(0.5, fit), s);
    sized = true;
    setSize((int)std::lround(w * s), (int)std::lround(h * s));
}

T0x1cEditor::~T0x1cEditor()
{
    zoom.reset();
    panel.reset();
}

void T0x1cEditor::resized()
{
    if (zoom)
        zoom->resized();
    if (!sized)
        return;
    const float s = (float)getWidth() / (float)W;
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("T0X1C Window", (double)s);
}
