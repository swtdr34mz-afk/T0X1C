/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* T0X1C - the processor: runs the engine on the DAW's song position (or its own clock: the standalone, or PLAY while
 * the DAW stands still), sends the MIDI out, plays the preview sound, records what comes in (REC, step record,
 * CAPTURE), follows the keys, switches scenes from MIDI, sends MIDI clock, and keeps the project with the DAW's
 * project. The project is the GUI's to edit (under the lock); the per-track performance values are host parameters
 * (automation, MIDI learn) and are copied into the project every block. */
#include "../core/Engine.h"
#include "../core/Gen.h"
#include "Preview.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "SwtdRemote.h"
#include <atomic>
#include <deque>

class T0x1cProcessor : public juce::AudioProcessor
{
public:
    T0x1cProcessor();
    ~T0x1cProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "T0X1C"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    /* ---- the project (GUI side) ---- */
    juce::SpinLock lock;
    tx::Engine engine;
    tx::Project &project() { return engine.p; }
    /* an edit: the state before it goes on the undo stack */
    template <typename F> void edit(F &&f, bool undoable = true)
    {
        if (undoable)
            pushUndo();
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            f(engine.p);
        }
        changed++;
    }
    void pushUndo();
    void undo();
    void redo();
    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }
    void loadProject(const tx::Project &p, bool undoable = true);   /* (message thread) also sets the parameters */
    void setKey(int root, int scale);
    juce::String projectName() const { return juce::String(engine.p.name); }
    std::atomic<int> changed{0};   /* (bumped on every change: the editor repaints) */

    /* user projects: Documents/SWTD AUDIO/T0X1C Projects */
    static juce::File userFolder();
    juce::Array<juce::File> userProjects() const;
    bool saveUserProject(const juce::String &name);
    bool loadProjectFile(const juce::File &f);
    int presetIndex = 0;   /* in the list factory + user, for < > */

    /* scenes: store the current patterns in a scene / play it */
    void storeScene(int s);
    void playScene(int s);
    void queuePattern(int track, int pattern);

    /* ---- the performance parameters ---- */
    juce::AudioProcessorValueTreeState params;
    juce::RangedAudioParameter *param(const juce::String &id) { return params.getParameter(id); }
    static juce::String tid(int t, const char *what) { return "t" + juce::String(t + 1) + what; }
    void setParam(const juce::String &id, float plain);

    /* ---- transport and what the GUI shows ---- */
    std::atomic<bool> playing{false}, hostPlaying{false}, internalPlay{false};
    std::atomic<double> ppqNow{0.0}, bpmNow{120.0};
    std::array<std::atomic<int>, tx::kTracks> playStep{};
    std::array<std::atomic<int>, tx::kTracks> flash{};            /* note-ons per track (counts up) */
    std::array<std::atomic<int>, tx::kLanes> laneFlash{};         /* the selected drum track's lanes */
    std::atomic<int> inputFlash{0};
    bool isStandalone() const { return wrapperType == wrapperType_Standalone; }

    /* ---- options (kept with the project's state) ---- */
    std::atomic<bool> preview{true}, thru{true}, clockOut{false};
    std::atomic<bool> rec{false};
    std::atomic<bool> panic{false};   /* (next block: every note off, All Notes Off on all 16 channels) */
    std::atomic<int> selected{0};    /* the track the GUI edits, REC records into, THRU plays */
    std::atomic<int> recCursor{0};   /* step record (stopped): where the next note goes */
    std::atomic<float> uiScale{1.0f};
    bool uiScaleSet = false;
    juce::String uiState;             /* (the editor's page and view, as text) */

    /* CAPTURE: what was played in the last pattern's time becomes the selected track's pattern */
    bool capture(juce::String &message);
    /* a MIDI file of the selected track (or all, trackMask) over bars, for dragging into the DAW */
    juce::File exportMidi(int trackMask, int bars, juce::String &message);

    /* the phone remote (swtd-remote/): PLAY, FILL, FLOW, the scenes, mutes and solos from a phone on the Wi-Fi */
    swtd::remote::Remote remote{"T0X1C", juce::Colour(0xffc6f432), this};

private:
    void setupRemote();
    double sr = 44100.0;
    tx::Preview synth;
    std::vector<tx::Event> events;
    double freePpq = 0.0, lastTo = -1.0, internalPpq = 0.0;
    bool wasPlaying = false, wasPreview = true;
    std::vector<tx::Event> pendingOffs;
    struct Timed {
        int pos;
        juce::MidiMessage m;
        int track;
    };
    std::vector<Timed> timedBuffer;
    std::vector<float> monoR;
    juce::MidiBuffer outBuffer;   /* (a project loaded while notes hang: their offs, sent next block) */
    int lastScene = 0;
    std::array<int, 128> recStart{};    /* (REC: the step each held note went to, for its length) */
    std::array<double, 128> recAt{};
    double lastStepRecMs = 0.0;
    struct Captured {
        double ppq;
        int note, vel;
        bool on;
    };
    std::deque<Captured> captured;
    std::deque<juce::String> undoStack, redoStack;
    juce::AudioParameterBool *fillP = nullptr, *flowP = nullptr;
    juce::AudioParameterInt *sceneP = nullptr;
    struct TrackParams {
        juce::AudioParameterBool *mute, *solo;
        juce::AudioParameterInt *transpose, *octave, *swing, *gate, *velo, *human;
        juce::AudioParameterChoice *rate;
    };
    std::array<TrackParams, tx::kTracks> tp{};

    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void paramsToProject();
    void projectToParams();
    void handleInput(const juce::MidiMessage &m, double ppq, bool running);
    void recordNote(int note, int vel, double ppq);
    void recordOff(int note, double ppq);
    void stepRecord(int note, int vel);
    int kindOf(int track) const;
};
