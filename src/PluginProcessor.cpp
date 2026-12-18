/* SPDX-License-Identifier: MPL-2.0 */
#include "PluginProcessor.h"
#include "SwtdGesture.h"
#include "PluginEditor.h"
#include <cmath>

using namespace tx;

juce::AudioProcessorValueTreeState::ParameterLayout T0x1cProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    using namespace juce;
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"fill", 1}, "Fill", false));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"flow", 1}, "Flow", false));
    l.add(std::make_unique<AudioParameterInt>(ParameterID{"scene", 1}, "Scene", 0, kScenes, 0));
    StringArray rates;
    for (int r = 0; r < kRates; r++)
        rates.add(rateName(r));
    for (int t = 0; t < kTracks; t++) {
        String n = "T" + String(t + 1) + " ";
        l.add(std::make_unique<AudioParameterBool>(ParameterID{tid(t, "mute"), 1}, n + "Mute", false));
        l.add(std::make_unique<AudioParameterBool>(ParameterID{tid(t, "solo"), 1}, n + "Solo", false));
        l.add(std::make_unique<AudioParameterInt>(ParameterID{tid(t, "transpose"), 1}, n + "Transpose", -24, 24, 0));
        l.add(std::make_unique<AudioParameterInt>(ParameterID{tid(t, "octave"), 1}, n + "Octave", -3, 3, 0));
        l.add(std::make_unique<AudioParameterInt>(ParameterID{tid(t, "swing"), 1}, n + "Swing", 50, 75, 50));
        l.add(std::make_unique<AudioParameterInt>(ParameterID{tid(t, "gate"), 1}, n + "Gate", 10, 200, 100));
        l.add(std::make_unique<AudioParameterInt>(ParameterID{tid(t, "velo"), 1}, n + "Velocity", 10, 200, 100));
        l.add(std::make_unique<AudioParameterInt>(ParameterID{tid(t, "human"), 1}, n + "Humanize", 0, 100, 0));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID{tid(t, "rate"), 1}, n + "Rate", rates, 2));
    }
    return l;
}

T0x1cProcessor::T0x1cProcessor()
    : AudioProcessor(BusesProperties().withOutput("Preview", juce::AudioChannelSet::stereo(), true)),
      params(*this, nullptr, "PARAMS", layout())
{
    fillP = dynamic_cast<juce::AudioParameterBool *>(param("fill"));
    flowP = dynamic_cast<juce::AudioParameterBool *>(param("flow"));
    sceneP = dynamic_cast<juce::AudioParameterInt *>(param("scene"));
    for (int t = 0; t < kTracks; t++) {
        auto &x = tp[(size_t)t];
        x.mute = dynamic_cast<juce::AudioParameterBool *>(param(tid(t, "mute")));
        x.solo = dynamic_cast<juce::AudioParameterBool *>(param(tid(t, "solo")));
        x.transpose = dynamic_cast<juce::AudioParameterInt *>(param(tid(t, "transpose")));
        x.octave = dynamic_cast<juce::AudioParameterInt *>(param(tid(t, "octave")));
        x.swing = dynamic_cast<juce::AudioParameterInt *>(param(tid(t, "swing")));
        x.gate = dynamic_cast<juce::AudioParameterInt *>(param(tid(t, "gate")));
        x.velo = dynamic_cast<juce::AudioParameterInt *>(param(tid(t, "velo")));
        x.human = dynamic_cast<juce::AudioParameterInt *>(param(tid(t, "human")));
        x.rate = dynamic_cast<juce::AudioParameterChoice *>(param(tid(t, "rate")));
    }
    for (auto &f : playStep)
        f = -1;
    for (auto &f : flash)
        f = 0;
    for (auto &f : laneFlash)
        f = 0;
    recStart.fill(-1);
    recAt.fill(-1e9);
    factoryProject(1, engine.p);   /* (a new instance plays something: TOXIC TECHNO) */
    presetIndex = 1;
    projectToParams();
    setupRemote();
}

/* the phone remote: what a phone on the Wi-Fi gets */
void T0x1cProcessor::setupRemote()
{
    using K = swtd::remote::Kind;
    remote.addValue("play", "PLAY", "PERFORM", K::toggle, [this] { return playing.load() ? 1.0f : 0.0f; },
                    [this](float v) {
                        if (!hostPlaying.load())
                            internalPlay = v >= 0.5f;
                    },
                    [this] { return juce::String(playing.load() ? "PLAYING" : "STOPPED"); });
    remote.addValue("fill", "FILL", "PERFORM", K::hold, [this] { return fillP->get() ? 1.0f : 0.0f; },
                    [this](float v) { setParam("fill", v >= 0.5f ? 1.0f : 0.0f); });
    remote.addParam("flow", "FLOW", "PERFORM", K::toggle);
    remote.addAction("panic", "PANIC", "PERFORM", [this] { panic = true; }, K::pad);
    for (int s = 0; s < tx::kScenes; s++) {
        const juce::String id = "scene" + juce::String(s + 1);
        remote.addAction(id, "SCENE " + juce::String(s + 1), "SCENES", [this, s] { playScene(s); }, K::pad);
        remote.setLitGetter(id, [this, s] { return sceneP->get() == s + 1; });
    }
    for (int t = 0; t < tx::kTracks; t++)
        remote.addParam(tid(t, "mute"), "MUTE " + juce::String(t + 1), "MUTES", K::toggle);
    for (int t = 0; t < tx::kTracks; t++)
        remote.addParam(tid(t, "solo"), "SOLO " + juce::String(t + 1), "SOLOS", K::toggle);
    remote.setStatusGetter([this] {
        return projectName().toUpperCase() + " - " + juce::String(bpmNow.load(), 1) + " BPM" + (playing.load() ? " - PLAYING" : "");
    });
    remote.start();
}

bool T0x1cProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    auto o = layouts.getMainOutputChannelSet();
    return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono();
}

void T0x1cProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    synth.prepare(sr);
    events.reserve(4096);
    timedBuffer.reserve(4096);
    monoR.assign((size_t)juce::jmax(512, samplesPerBlock), 0.0f);
    outBuffer.ensureSize(8192);
}

void T0x1cProcessor::setParam(const juce::String &id, float plain)
{
    if (auto *p = param(id)) {
        swtd::gestureBegin(p);
        p->setValueNotifyingHost(p->convertTo0to1(plain));
        swtd::gestureEnd(p);
    }
}

void T0x1cProcessor::paramsToProject()
{
    for (int t = 0; t < kTracks; t++) {
        auto &x = tp[(size_t)t];
        Track &tr = engine.p.tracks[(size_t)t];
        tr.mute = x.mute->get();
        tr.solo = x.solo->get();
        tr.transpose = (int8_t)x.transpose->get();
        tr.octave = (int8_t)x.octave->get();
        tr.swing = (uint8_t)x.swing->get();
        tr.gateScale = (uint8_t)x.gate->get();
        tr.velScale = (uint8_t)x.velo->get();
        tr.human = (uint8_t)x.human->get();
        tr.rate = (uint8_t)x.rate->getIndex();
    }
}

void T0x1cProcessor::projectToParams()
{
    for (int t = 0; t < kTracks; t++) {
        const Track &tr = engine.p.tracks[(size_t)t];
        auto set = [](juce::RangedAudioParameter *p, float v) { p->setValueNotifyingHost(p->convertTo0to1(v)); };
        auto &x = tp[(size_t)t];
        set(x.mute, tr.mute ? 1.0f : 0.0f);
        set(x.solo, tr.solo ? 1.0f : 0.0f);
        set(x.transpose, tr.transpose);
        set(x.octave, tr.octave);
        set(x.swing, tr.swing);
        set(x.gate, tr.gateScale);
        set(x.velo, tr.velScale);
        set(x.human, tr.human);
        set(x.rate, tr.rate);
    }
}

/* ---- undo, projects ---- */
void T0x1cProcessor::pushUndo()
{
    std::string s;
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        s = toText(engine.p);
    }
    if (!undoStack.empty() && undoStack.back() == juce::String(s))
        return;
    undoStack.push_back(juce::String(s));
    while (undoStack.size() > 80)
        undoStack.pop_front();
    redoStack.clear();
}

void T0x1cProcessor::undo()
{
    if (undoStack.empty())
        return;
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        redoStack.push_back(juce::String(toText(engine.p)));
    }
    auto p = std::make_unique<Project>();
    if (fromText(undoStack.back().toStdString(), *p))
        loadProject(*p, false);
    undoStack.pop_back();
}

void T0x1cProcessor::redo()
{
    if (redoStack.empty())
        return;
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        undoStack.push_back(juce::String(toText(engine.p)));
    }
    auto p = std::make_unique<Project>();
    if (fromText(redoStack.back().toStdString(), *p))
        loadProject(*p, false);
    redoStack.pop_back();
}

void T0x1cProcessor::loadProject(const Project &p, bool undoable)
{
    if (undoable)
        pushUndo();
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        std::vector<Event> dummy;
        engine.allOff(0, dummy);
        pendingOffs.insert(pendingOffs.end(), dummy.begin(), dummy.end());
        engine.p = p;
        for (int t = 0; t < kTracks; t++)
            engine.requestPattern(t, engine.p.tracks[(size_t)t].pattern);   /* (clears what was queued) */
    }
    projectToParams();
    changed++;
}

void T0x1cProcessor::setKey(int root, int scale)
{
    edit([&](Project &p) { gen::setKey(p, root, scale); });
}

juce::File T0x1cProcessor::userFolder()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("SWTD AUDIO").getChildFile("T0X1C Projects");
}

juce::Array<juce::File> T0x1cProcessor::userProjects() const
{
    auto a = userFolder().findChildFiles(juce::File::findFiles, false, "*.t0x1c");
    std::sort(a.begin(), a.end(), [](const juce::File &x, const juce::File &y) { return x.getFileName().compareIgnoreCase(y.getFileName()) < 0; });
    return a;
}

bool T0x1cProcessor::saveUserProject(const juce::String &name)
{
    auto clean = juce::File::createLegalFileName(name.trim().toUpperCase());
    if (clean.isEmpty())
        return false;
    edit([&](Project &p) { p.name = clean.toStdString(); }, false);
    std::string s;
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        s = toText(engine.p);
    }
    auto f = userFolder().getChildFile(clean + ".t0x1c");
    f.getParentDirectory().createDirectory();
    bool ok = f.replaceWithText(juce::String(s));
    auto list = userProjects();
    for (int i = 0; i < list.size(); i++)
        if (list[i] == f)
            presetIndex = factoryCount() + i;
    return ok;
}

bool T0x1cProcessor::loadProjectFile(const juce::File &f)
{
    auto p = std::make_unique<Project>();
    if (!fromText(f.loadFileAsString().toStdString(), *p))
        return false;
    loadProject(*p);
    return true;
}

void T0x1cProcessor::storeScene(int s)
{
    edit([&](Project &p) {
        p.scenes[(size_t)s].used = true;
        for (int t = 0; t < kTracks; t++)
            p.scenes[(size_t)s].pattern[(size_t)t] = (int8_t)p.tracks[(size_t)t].pattern;
    });
}

void T0x1cProcessor::playScene(int s)
{
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        engine.requestScene(s);
        lastScene = s + 1;
    }
    setParam("scene", (float)(s + 1));   /* (so the DAW can record scene changes as automation) */
}

void T0x1cProcessor::queuePattern(int track, int pattern)
{
    const juce::SpinLock::ScopedLockType sl(lock);
    if (!playing.load())
        engine.p.tracks[(size_t)track].pattern = (uint8_t)pattern;   /* (stopped: at once) */
    else
        engine.requestPattern(track, pattern);
    changed++;
}

int T0x1cProcessor::kindOf(int t) const
{
    const Track &tr = engine.p.tracks[(size_t)t];
    if (tr.voice != 0)
        return tr.voice;
    switch (tr.mode) {
    case Mode::Drum: return 4;
    case Mode::Chord:
    case Mode::Poly: return 2;
    default: {
        ScaleMap sc(engine.p.root, engine.p.scale);
        return sc.note(tr.viewBase) < 48 ? 3 : 1;
    }
    }
}

/* ---- recording ---- */
static int laneFor(const Pattern &pat, int note)
{
    int best = 0, d = 999;
    for (int l = 0; l < kLanes; l++) {
        int x = std::abs(pat.lanes[(size_t)l].note - note);
        if (x < d) {
            d = x;
            best = l;
        }
    }
    return best;
}

static void writeNote(Track &tr, int lane, int i, int note, int vel, bool fresh)
{
    Pattern &pat = tr.pat();
    Step &s = pat.lanes[(size_t)lane].steps[(size_t)i];
    if (tr.mode == Mode::Drum) {
        s.on = true;
        s.vel = (uint8_t)vel;
        s.gate = 25;
        return;
    }
    if (tr.mode == Mode::Poly && s.on && !fresh) {
        for (int k = 0; k < s.n; k++)
            if (s.note[(size_t)k] == note)
                return;
        if (s.n < kPolyNotes)
            s.note[s.n++] = (uint8_t)note;
        return;
    }
    if (tr.mode == Mode::Chord && s.on && !fresh) {
        s.note[0] = (uint8_t)std::min<int>(s.note[0], note);
        return;
    }
    s.on = true;
    s.n = 1;
    s.note[0] = (uint8_t)note;
    s.vel = (uint8_t)juce::jlimit(1, 127, vel);
    s.prob = 100;
}

void T0x1cProcessor::recordNote(int note, int vel, double ppq)
{
    const int t = selected.load();
    Track &tr = engine.p.tracks[(size_t)t];
    const double sb = engine.stepBeats(t), a = engine.anchorOf(t);
    long c = std::lround((ppq - a) / sb);
    if (c < 0)
        return;
    int i = engine.stepAt(t, a + (double)c * sb + 1e-6);
    if (i < 0)
        return;
    const int lane = tr.mode == Mode::Drum ? laneFor(tr.pat(), note) : 0;
    /* (a note that comes after the step it belongs to started: a chord grows only within the same pass) */
    const bool fresh = std::abs(ppq - recAt[(size_t)note]) > sb * tr.pat().length * 0.5 || recStart[(size_t)note] != i;
    writeNote(tr, lane, i, note, vel, fresh);
    recStart[(size_t)note] = i;
    recAt[(size_t)note] = ppq;
    changed++;
}

void T0x1cProcessor::recordOff(int note, double ppq)
{
    const int t = selected.load();
    Track &tr = engine.p.tracks[(size_t)t];
    if (tr.mode == Mode::Drum)
        return;
    const int i = recStart[(size_t)note];
    if (i < 0 || i >= kSteps)
        return;
    const double sb = engine.stepBeats(t);
    Step &s = tr.pat().lanes[0].steps[(size_t)i];
    if (s.on)
        s.gate = (uint16_t)juce::jlimit(5, 1600, (int)std::lround((ppq - recAt[(size_t)note]) / sb * 100.0));
    changed++;
}

void T0x1cProcessor::stepRecord(int note, int vel)
{
    const int t = selected.load();
    Track &tr = engine.p.tracks[(size_t)t];
    const int L = tr.pat().length;
    const double now = juce::Time::getMillisecondCounterHiRes();
    const bool chordy = tr.mode == Mode::Poly || tr.mode == Mode::Chord;
    int i = recCursor.load() % L;
    bool fresh = true;
    if (chordy && now - lastStepRecMs < 70.0) {   /* (keys pressed together: one step) */
        i = (i - 1 + L) % L;
        fresh = false;
    }
    const int lane = tr.mode == Mode::Drum ? laneFor(tr.pat(), note) : 0;
    writeNote(tr, lane, i, note, vel, fresh);
    if (fresh)
        recCursor = (i + 1) % L;
    lastStepRecMs = now;
    changed++;
}

void T0x1cProcessor::handleInput(const juce::MidiMessage &m, double ppq, bool running)
{
    inputFlash++;
    if (m.isNoteOn()) {
        if (m.getChannel() == 16 && m.getNoteNumber() < kScenes) {   /* (C-2 ... G-2 on channel 16: the scenes) */
            engine.requestScene(m.getNoteNumber());
            lastScene = m.getNoteNumber() + 1;
            changed++;
            return;
        }
        if (rec.load()) {
            if (running)
                recordNote(m.getNoteNumber(), m.getVelocity(), ppq);
            else
                stepRecord(m.getNoteNumber(), m.getVelocity());
        } else
            engine.keyShift = m.getNoteNumber() - 60;
        captured.push_back({ppq, m.getNoteNumber(), m.getVelocity(), true});
    } else if (m.isNoteOff()) {
        if (m.getChannel() == 16 && m.getNoteNumber() < kScenes)
            return;
        if (rec.load() && running)
            recordOff(m.getNoteNumber(), ppq);
        captured.push_back({ppq, m.getNoteNumber(), 0, false});
    }
    while (captured.size() > 4096 || (!captured.empty() && captured.front().ppq < ppq - 512.0))
        captured.pop_front();
}

bool T0x1cProcessor::capture(juce::String &message)
{
    pushUndo();
    const juce::SpinLock::ScopedLockType sl(lock);
    const int t = selected.load();
    Track &tr = engine.p.tracks[(size_t)t];
    const double sb = engine.stepBeats(t);
    const int L = tr.pat().length;
    const double span = sb * L;
    const double end = playing.load() ? ppqNow.load() : freePpq;
    /* the phrase: the notes of one pattern's time up to the last note played (up to 8 bars ago) */
    double last = -1e300;
    for (auto &c : captured)
        if (c.on)
            last = std::max(last, c.ppq);
    if (last < end - std::max(span * 4.0, 32.0)) {
        message = "Nothing played lately: play something, then CAPTURE.";
        return false;
    }
    double first = last;
    for (auto &c : captured)
        if (c.on && c.ppq > last - span + sb * 0.5)
            first = std::min(first, c.ppq);
    double start = playing.load() ? std::floor(first / sb) * sb : first;
    for (auto &ln : tr.pat().lanes)
        for (auto &s : ln.steps)
            s.on = false;
    int notes = 0;
    std::array<int, 128> where{};
    where.fill(-1);
    std::array<double, 128> at{};
    for (auto &c : captured) {
        if (c.ppq < start - sb * 0.5)
            continue;
        int i = (int)std::lround((c.ppq - start) / sb);
        if (c.on) {
            if (i >= L)
                continue;
            const int lane = tr.mode == Mode::Drum ? laneFor(tr.pat(), c.note) : 0;
            Step &s = tr.pat().lanes[(size_t)lane].steps[(size_t)i];
            writeNote(tr, lane, i, c.note, c.vel, !s.on);
            where[(size_t)c.note] = i;
            at[(size_t)c.note] = c.ppq;
            notes++;
        } else if (where[(size_t)c.note] >= 0 && tr.mode != Mode::Drum) {
            Step &s = tr.pat().lanes[0].steps[(size_t)where[(size_t)c.note]];
            s.gate = (uint16_t)juce::jlimit(5, 1600, (int)std::lround((c.ppq - at[(size_t)c.note]) / sb * 100.0));
            where[(size_t)c.note] = -1;
        }
    }
    changed++;
    message = "Captured " + juce::String(notes) + (notes == 1 ? " note" : " notes") + " into " + juce::String(tr.name) + ".";
    return notes > 0;
}

juce::File T0x1cProcessor::exportMidi(int trackMask, int bars, juce::String &message)
{
    auto ep = std::make_unique<Engine>();   /* (a project is a megabyte: on the heap) */
    Engine &e = *ep;
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        e.p = engine.p;
        e.beatsPerBar = engine.beatsPerBar;
    }
    const bool single = trackMask != 0xFF;
    if (single)
        for (int t = 0; t < kTracks; t++) {
            e.p.tracks[(size_t)t].mute = !(trackMask & (1 << t));
            e.p.tracks[(size_t)t].solo = false;
        }
    const double end = bars * e.beatsPerBar;
    std::vector<Event> ev;
    for (double x = 0; x < end; x += 1.0)
        e.render(x, std::min(end, x + 1.0), ev);
    e.allOff(end, ev);

    juce::MidiFile mf;
    const int tpq = 960;
    mf.setTicksPerQuarterNote(tpq);
    juce::MidiMessageSequence tempo;
    tempo.addEvent(juce::MidiMessage::tempoMetaEvent((int)std::lround(60000000.0 / juce::jmax(20.0, bpmNow.load()))), 0);
    tempo.addEvent(juce::MidiMessage::timeSignatureMetaEvent((int)std::lround(e.beatsPerBar), 4), 0);
    mf.addTrack(tempo);
    int count = 0;
    juce::String what;
    for (int t = 0; t < kTracks; t++) {
        if (!(trackMask & (1 << t)))
            continue;
        juce::MidiMessageSequence seq;
        auto nm = juce::MidiMessage::textMetaEvent(3, juce::String(e.p.tracks[(size_t)t].name));
        seq.addEvent(nm, 0);
        for (auto &x : ev) {
            if (x.track != t)
                continue;
            const double tick = x.ppq * tpq;
            switch (x.type) {
            case Event::NoteOn: seq.addEvent(juce::MidiMessage::noteOn(x.ch, x.a, (juce::uint8)x.b), tick); count++; break;
            case Event::NoteOff: seq.addEvent(juce::MidiMessage::noteOff(x.ch, x.a), tick); break;
            case Event::CC: seq.addEvent(juce::MidiMessage::controllerEvent(x.ch, x.a, x.b), tick); break;
            case Event::PitchBend: seq.addEvent(juce::MidiMessage::pitchWheel(x.ch, x.bend + 8192), tick); break;
            case Event::Pressure: seq.addEvent(juce::MidiMessage::channelPressureChange(x.ch, x.a), tick); break;
            }
        }
        seq.updateMatchedPairs();
        if (seq.getNumEvents() > 1) {
            mf.addTrack(seq);
            what = juce::String(e.p.tracks[(size_t)t].name);
        }
    }
    if (count == 0) {
        message = "Nothing to export: the track plays no notes in " + juce::String(bars) + (bars == 1 ? " bar." : " bars.");
        return {};
    }
    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("T0X1C Drag");
    dir.createDirectory();
    auto name = juce::File::createLegalFileName("T0X1C " + juce::String(e.p.name) + " " + (single ? what : juce::String("ALL")) + " " +
                                                juce::String(bars) + (bars == 1 ? " BAR" : " BARS"));
    auto f = dir.getChildFile(name + ".mid");
    f.deleteFile();
    juce::FileOutputStream os(f);
    if (!os.openedOk() || !mf.writeTo(os)) {
        message = "Could not write the MIDI file.";
        return {};
    }
    os.flush();
    message = juce::String(count) + " notes, " + juce::String(bars) + (bars == 1 ? " bar" : " bars") + ". Drop it on a track in your DAW.";
    return f;
}

/* ---- the block ---- */
static juce::MidiMessage toMidi(const Event &e)
{
    switch (e.type) {
    case Event::NoteOn: return juce::MidiMessage::noteOn(e.ch, e.a, (juce::uint8)e.b);
    case Event::NoteOff: return juce::MidiMessage::noteOff(e.ch, e.a);
    case Event::CC: return juce::MidiMessage::controllerEvent(e.ch, e.a, e.b);
    case Event::PitchBend: return juce::MidiMessage::pitchWheel(e.ch, e.bend + 8192);
    default: return juce::MidiMessage::channelPressureChange(e.ch, e.a);
    }
}

void T0x1cProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals nd;
    buffer.clear();
    const int n = buffer.getNumSamples();
    if (n <= 0)
        return;

    double bpm = engine.p.bpm, ppq = 0.0, bpb = 4.0;
    bool hostPlay = false, havePpq = false;
    if (!isStandalone())
        if (auto *ph = getPlayHead())
            if (auto pos = ph->getPosition()) {
                if (auto b = pos->getBpm())
                    bpm = *b;
                if (auto q = pos->getPpqPosition()) {
                    ppq = *q;
                    havePpq = true;
                }
                hostPlay = pos->getIsPlaying();
                if (auto ts = pos->getTimeSignature())
                    if (ts->numerator > 0 && ts->denominator > 0)
                        bpb = ts->numerator * 4.0 / ts->denominator;
            }
    bpm = juce::jlimit(20.0, 400.0, bpm);
    const bool host = hostPlay && havePpq;
    const bool run = host || internalPlay.load();
    const double from = host ? ppq : internalPpq;
    const double beats = n / sr * bpm / 60.0;
    const double to = from + beats;
    const double freeFrom = freePpq;
    freePpq += beats;

    events.clear();
    auto &out = outBuffer;
    out.clear();
    int lastSel = selected.load();
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        paramsToProject();
        engine.beatsPerBar = bpb;
        engine.fill = fillP->get();
        engine.flow = flowP->get();
        const int sc = sceneP->get();
        if (sc != lastScene) {
            if (sc > 0)
                engine.requestScene(sc - 1);
            lastScene = sc;
        }
        for (auto &e : pendingOffs)
            events.push_back(e);
        pendingOffs.clear();
        if (!run && wasPlaying)
            engine.allOff(from, events);
        if (panic.load())
            engine.allOff(from, events);
        if (run) {
            if (!wasPlaying || std::abs(from - lastTo) > 1e-4) {
                if (wasPlaying)
                    engine.allOff(from, events);
                engine.resetAnchors();   /* (a start or a jump: every track from the song's beginning) */
            }
            engine.render(from, to, events);
        }
        /* the input: recording, keys, scenes, capture */
        for (const auto meta : midi) {
            const auto m = meta.getMessage();
            const double at = (run ? from : freeFrom) + meta.samplePosition / sr * bpm / 60.0;
            handleInput(m, at, run);
        }
        for (int t = 0; t < kTracks; t++)
            playStep[(size_t)t] = run ? engine.stepAt(t, to) : -1;
    }

    /* the engine's events and THRU into the output, and the preview */
    auto &timed = timedBuffer;
    timed.clear();
    for (auto &e : events) {
        int pos = run ? (int)std::floor((e.ppq - from) / beats * n) : 0;
        pos = juce::jlimit(0, n - 1, pos);
        timed.push_back({pos, toMidi(e), e.track});
        if (e.type == Event::NoteOn) {
            flash[e.track]++;
            if (e.track == lastSel)
                laneFlash[e.lane]++;
        }
    }
    if (thru.load()) {
        const int ch = engine.p.tracks[(size_t)lastSel].channel;
        for (const auto meta : midi) {
            auto m = meta.getMessage();
            if (m.getChannel() == 16 && (m.isNoteOnOrOff()) && m.getNoteNumber() < kScenes)
                continue;
            if (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel() || m.isChannelPressure() || m.isAftertouch()) {
                m.setChannel(ch);
                timed.push_back({meta.samplePosition, m, 100 + lastSel});
            }
        }
    }
    if (panic.exchange(false)) {
        for (int ch = 1; ch <= 16; ch++)
            timed.push_back({n - 1, juce::MidiMessage::allNotesOff(ch), -1});
        synth.allOff();
    }
    /* MIDI clock out (24 per quarter note), Start / Stop, the song position */
    if (clockOut.load()) {
        if (run && !wasPlaying) {
            if (from < 1e-6)
                timed.push_back({0, juce::MidiMessage::midiStart(), -1});
            else {
                timed.push_back({0, juce::MidiMessage::songPositionPointer((int)std::floor(from * 4.0)), -1});
                timed.push_back({0, juce::MidiMessage::midiContinue(), -1});
            }
        }
        if (!run && wasPlaying)
            timed.push_back({0, juce::MidiMessage::midiStop(), -1});
        if (run)
            for (long k = (long)std::ceil(from * 24.0 - 1e-9); k / 24.0 < to; k++)
                timed.push_back({juce::jlimit(0, n - 1, (int)std::floor((k / 24.0 - from) / beats * n)), juce::MidiMessage::midiClock(), -1});
    }
    for (size_t i = 1; i < timed.size(); i++) {   /* (by position, keeping the order within one: no allocation) */
        Timed x = timed[i];
        size_t j = i;
        while (j > 0 && x.pos < timed[j - 1].pos) {
            timed[j] = timed[j - 1];
            j--;
        }
        timed[j] = x;
    }

    auto *l = buffer.getWritePointer(0);
    auto *r = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    if (r == nullptr) {
        if ((int)monoR.size() < n)
            monoR.resize((size_t)n);   /* (mono: only when the block is longer than ever before) */
        std::fill(monoR.begin(), monoR.begin() + n, 0.0f);
        r = monoR.data();
    }
    const bool pv = preview.load();
    int done = 0;
    for (auto &x : timed) {
        out.addEvent(x.m, x.pos);
        if (!pv || x.track < 0)
            continue;
        if (x.pos > done) {
            synth.render(l + done, r + done, x.pos - done);
            done = x.pos;
        }
        const int tr = x.track >= 100 ? x.track - 100 : x.track;
        if (x.m.isNoteOn())
            synth.noteOn(tr, x.m.getNoteNumber(), x.m.getVelocity(), kindOf(tr));
        else if (x.m.isNoteOff())
            synth.noteOff(tr, x.m.getNoteNumber());
    }
    if (!pv && wasPreview)
        synth.allOff();
    wasPreview = pv;
    if (n > done)
        synth.render(l + done, r + done, n - done);
    if (buffer.getNumChannels() == 1)
        for (int i = 0; i < n; i++)
            l[i] = (l[i] + r[i]) * 0.5f;
    if (!run && wasPlaying)
        synth.allOff();

    midi.swapWith(out);
    wasPlaying = run;
    lastTo = to;
    if (!host)
        internalPpq = run ? to : 0.0;
    playing = run;
    hostPlaying = host;
    ppqNow = run ? to : freePpq;
    bpmNow = bpm;
}

/* ---- state ---- */
void T0x1cProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    juce::XmlElement x("T0X1C");
    x.setAttribute("version", JucePlugin_VersionString);
    x.setAttribute("selected", selected.load());
    x.setAttribute("preview", preview.load());
    x.setAttribute("thru", thru.load());
    x.setAttribute("clockOut", clockOut.load());
    x.setAttribute("uiScale", (double)uiScale.load());
    x.setAttribute("uiScaleSet", uiScaleSet);
    x.setAttribute("ui", uiState);
    x.setAttribute("preset", presetIndex);
    {
        const juce::SpinLock::ScopedLockType sl(lock);
        x.createNewChildElement("PROJECT")->addTextElement(juce::String(toText(engine.p)));
    }
    if (auto ps = params.copyState().createXml())
        x.addChildElement(ps.release());
    copyXmlToBinary(x, destData);
}

void T0x1cProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    auto x = getXmlFromBinary(data, sizeInBytes);
    if (x == nullptr || !x->hasTagName("T0X1C"))
        return;
    selected = juce::jlimit(0, kTracks - 1, x->getIntAttribute("selected", 0));
    preview = x->getBoolAttribute("preview", true);
    thru = x->getBoolAttribute("thru", true);
    clockOut = x->getBoolAttribute("clockOut", false);
    uiScale = (float)x->getDoubleAttribute("uiScale", 1.0);
    uiScaleSet = x->getBoolAttribute("uiScaleSet", false);
    /* 1.1.0 and 1.1.1 opened far too large on big screens the first time, and kept that size: such a size is dropped */
    {
        const auto v = x->getStringAttribute("version");
        if ((v == "1.1.0" || v == "1.1.1") && uiScale.load() > 1.0f)
            uiScaleSet = false;
    }
    uiState = x->getStringAttribute("ui");
    presetIndex = x->getIntAttribute("preset", 0);
    if (auto *pj = x->getChildByName("PROJECT")) {
        auto p = std::make_unique<Project>();
        if (fromText(pj->getAllSubText().toStdString(), *p)) {
            const juce::SpinLock::ScopedLockType sl(lock);
            engine.p = *p;
        }
    }
    if (auto *ps = x->getChildByName(params.state.getType()))
        params.replaceState(juce::ValueTree::fromXml(*ps));
    else
        projectToParams();
    undoStack.clear();
    redoStack.clear();
    changed++;
}

juce::AudioProcessorEditor *T0x1cProcessor::createEditor() { return new T0x1cEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new T0x1cProcessor(); }
