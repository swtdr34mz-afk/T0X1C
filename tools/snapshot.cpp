/* SPDX-License-Identifier: MPL-2.0 */
/* T0x1cShot: the editor as a PNG, without a window - for checking the look (and the README's picture).
 *   T0x1cShot out.png [scale] [project] [view]      view: 0 notes ... 8 perf */
#include "../src/PluginEditor.h"
#include "../src/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 1 && juce::String(argv[1]) == "--selftest") {
        /* the processor's own check: sound, MIDI out, state round trip, MIDI export, capture */
        auto p = std::make_unique<T0x1cProcessor>();
        p->setPlayConfigDetails(0, 2, 48000.0, 256);
        p->prepareToPlay(48000.0, 256);
        p->internalPlay = true;
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        int notes = 0;
        double energy = 0;
        for (int i = 0; i < 800; i++) {
            midi.clear();
            if (i == 400)
                midi.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8)100), 10);
            if (i == 420)
                midi.addEvent(juce::MidiMessage::noteOff(1, 64), 10);
            p->processBlock(buf, midi);
            for (const auto m : midi)
                notes += m.getMessage().isNoteOn() ? 1 : 0;
            energy += buf.getRMSLevel(0, 0, 256);
        }
        juce::MemoryBlock mb;
        p->getStateInformation(mb);
        auto q = std::make_unique<T0x1cProcessor>();
        q->setStateInformation(mb.getData(), (int)mb.getSize());
        juce::MemoryBlock mb2;
        q->getStateInformation(mb2);
        juce::String m1, m2;
        auto f = p->exportMidi(0xFF, 4, m1);
        p->selected = 3;
        bool cap = p->capture(m2);
        bool ok = notes > 50 && energy > 1.0 && mb == mb2 && f.existsAsFile() && cap;
        std::printf("notes %d, energy %.1f, state %s, midi %s (%s), capture %s (%s)\n", notes, energy, mb == mb2 ? "same" : "DIFFERENT",
                    f.existsAsFile() ? "ok" : "MISSING", m1.toRawUTF8(), cap ? "ok" : "FAILED", m2.toRawUTF8());
        std::printf("%s\n", ok ? "SELFTEST OK" : "SELFTEST FAILED");
        return ok ? 0 : 1;
    }
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "t0x1c.png");
    float scale = argc > 2 ? (float)juce::String(argv[2]).getDoubleValue() : 1.0f;
    int project = argc > 3 ? juce::String(argv[3]).getIntValue() : 1;
    juce::String ui = argc > 4 ? juce::String(argv[4]) : juce::String("1,0,0,0,0,4,0");
    auto proc = std::make_unique<T0x1cProcessor>();
    auto p = std::make_unique<tx::Project>();
    tx::factoryProject(project, *p);
    proc->loadProject(*p, false);
    proc->uiState = ui;
    proc->uiScale = 1.0f;
    proc->uiScaleSet = true;
    proc->selected = argc > 5 ? juce::String(argv[5]).getIntValue() : 1;
    proc->setPlayConfigDetails(0, 2, 48000.0, 512);
    proc->prepareToPlay(48000.0, 512);
    proc->internalPlay = true;
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    for (int i = 0; i < 300; i++) {
        midi.clear();
        proc->processBlock(buf, midi);
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc->createEditor());
    ed->setSize(T0x1cEditor::W, T0x1cEditor::H);
    auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat png;
    bool ok = png.writeImageToStream(img, os);
    ed.reset();
    std::printf("%s %s (%dx%d)\n", ok ? "wrote" : "FAILED", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    return ok ? 0 : 1;
}
