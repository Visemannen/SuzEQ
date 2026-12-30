#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

/**
 * PresetManager — saves and loads named SuzEQ presets as .suzeq XML files.
 *
 * Presets are stored in ~/Documents/SuzEQ/Presets/.
 * The built-in "Flat" preset resets all parameters to their defaults without
 * touching the disk.
 *
 * This class is owned by the editor and holds a reference to the APVTS.
 * The browser scans on a worker. Writes and confirmations stay on the UI thread.
 */
class PresetManager
{
public:
    static constexpr const char* PRESET_EXTENSION = ".suzeq";
    static constexpr const char* FLAT_PRESET_NAME = "Flat";
    static constexpr int         FORMAT_VERSION   = 1;

    /** defaultState must be the APVTS snapshot captured at processor construction
     *  time (before any setStateInformation call). It is used as the authoritative
     *  "Flat" reset state. */
    PresetManager (juce::AudioProcessorValueTreeState& apvts,
                   const juce::ValueTree& defaultState,
                   juce::File directory = getPresetsDirectory());

    /** Save the current APVTS state under the given name.
     *  Returns false if name is empty or the file could not be written. */
    bool savePreset (const juce::String& name);

    /** Load a preset by name.
     *  "Flat" resets all parameters to their defaults (no disk access).
     *  Returns false if the file is missing or the XML is malformed;
     *  in that case the APVTS state is left unchanged. */
    bool loadPreset (const juce::String& name);

    // Validate without touching the playing sound, including for inactive slots.
    juce::ValueTree readPreset(const juce::String& name) const;
    bool saveSound(const juce::String& name, const juce::ValueTree& sound);

    // Capture the destination when asking the user, and recheck it at commit.
    // A missing file is distinct from an empty file or an unreadable one.
    struct Revision
    {
        juce::String name;
        bool exists;
        juce::MemoryBlock bytes;
    };
    std::optional<Revision> inspect(const juce::String& name) const;
    juce::ValueTree decode(const Revision&) const;
    bool unchanged(const Revision&) const;
    bool saveConfirmed(const Revision&, const juce::ValueTree&);
    bool deleteConfirmed(const Revision&);

    static bool validName(const juce::String& name);

    /** Move to Presets/Deleted, leaving previous backups intact. */
    bool deletePreset (const juce::String& name);

    /** Returns all preset names: "Flat" first, then user presets sorted A-Z.
     *  If the preset directory does not exist, returns just {"Flat"}. */
    juce::StringArray getPresetNames() const;

    /** True if a user preset with this exact name already exists on disk. */
    bool presetExists (const juce::String& name) const;

    /** Returns ~/Documents/SuzEQ/Presets/ */
    static juce::File getPresetsDirectory();

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::ValueTree                     defaultState;  // deep copy of factory defaults

    const juce::File presetDirectory;
    juce::File presetFile (const juce::String& name) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetManager)
};
