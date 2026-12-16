/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* T0X1C - the editor: one panel (drawn at a fixed size, scaled to the window), the section zoom over it.
 *  - TRACKS (left): the eight sequencers. Click: select. Double-click: rename. M / S: mute, solo.
 *  - DISPLAY: the selected track, the step, the playheads of all eight, messages. The soft keys under it do what
 *    the page says.
 *  - GRID: 16 x 8 pads. NOTES draws notes (rows: the scale), drums (rows: lanes), STOCH weights; VEL GATE PROB RATCH
 *    ACCUM MICRO MOD show that value of every step as bars, click or drag to set it; PERF: mute, solo, the eight
 *    patterns and transposes of every track, live.
 *  - CONTROL (right): twelve encoders; their page: TRACK, STEP, GEN, MOD, SETUP. Drag or wheel, double-click resets,
 *    a click on a list value opens the list, right-click on an automatable one: the host's menu (MIDI learn).
 *  - Below: FILL, FLOW, REC, CAPTURE; step pages, patterns, scenes; PLAY, UNDO, REDO; DRAG MIDI into the DAW. */
#include "PluginProcessor.h"
#include "SwtdKofi.h"   /* (a copy of swtd-common's) */
#include "SectionZoom.h"
#include <juce_gui_extra/juce_gui_extra.h>

class T0x1cPanel;

class T0x1cEditor : public juce::AudioProcessorEditor
{
public:
    explicit T0x1cEditor(T0x1cProcessor &);
    ~T0x1cEditor() override;
    void paint(juce::Graphics &) override {}
    void resized() override;
    static constexpr int W = 1680, H = 1040;

private:
    T0x1cProcessor &proc;
    std::unique_ptr<T0x1cPanel> panel;
    swtd::KofiButton kofi;   /* behind the version, on its height */
    std::unique_ptr<szoom::Driver> zoom;
    juce::TooltipWindow tips{this, 600};
    bool sized = false;
};
