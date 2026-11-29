/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* BR41NROD link: BR41NROD keeps its rig in "BR41NROD Setlist.json" in the shared SWTD AUDIO settings folder. T0X1C reads
 * the devices from there (port name, role, channel), so a track plays "TR-8S" rather than "channel 10": choosing a
 * device sets the track's channel and name, and a drum machine makes it a DRUM track. Read only: T0X1C never
 * changes BR41NROD's files. */
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

namespace tx::br41nrod
{
struct Device {
    juce::String port, role;
    int channel = 1;
};

inline juce::File settingsFolder()
{
    /* (the same folder BR41NROD and SYNC0P use: their PropertiesFile options) */
    juce::PropertiesFile::Options o;
    o.applicationName = "BR41NROD";
    o.folderName = "SWTD AUDIO";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    return o.getDefaultFile().getParentDirectory();
}

inline juce::File setlistFile() { return settingsFolder().getChildFile("BR41NROD Setlist.json"); }

inline juce::Array<Device> devices()
{
    juce::Array<Device> list;
    auto f = setlistFile();
    if (!f.existsAsFile())
        return list;
    auto v = juce::JSON::parse(f.loadFileAsString());
    if (auto *arr = v.getProperty("devices", {}).getArray())
        for (auto &d : *arr) {
            Device x;
            x.port = d.getProperty("port", {}).toString();
            x.role = d.getProperty("role", "Synth").toString();
            x.channel = juce::jlimit(1, 16, (int)d.getProperty("channel", 1));
            if (x.port.isNotEmpty())
                list.add(x);
        }
    return list;
}
} // namespace tx::br41nrod
