#include "PresetManager.h"
#include "PresetValidation.h"

bool PresetManager::validName(const juce::String& name)
{
    if (name.isEmpty() || name.trim() != name || name.endsWithChar('.')
        || name.equalsIgnoreCase(FLAT_PRESET_NAME) || name == "-- none --"
        || name.containsAnyOf("\\/:*?\"<>|")) return false;
    for (auto c : name) if (c < 32) return false;
    const auto base = name.upToFirstOccurrenceOf(".", false, false).trimEnd().toUpperCase();
    if (base == "CON" || base == "NUL" || base == "PRN" || base == "AUX") return false;
    return !(base.length() == 4 && (base.startsWith("COM") || base.startsWith("LPT"))
             && juce::CharacterFunctions::isDigit(base[3]));
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& apvtsRef,
                              const juce::ValueTree& defaultStateIn,
                              juce::File directory)
    : apvts        (apvtsRef),
      defaultState (defaultStateIn.createCopy()),
      presetDirectory (std::move(directory))
{
}

//==============================================================================
juce::File PresetManager::getPresetsDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("SuzEQ/Presets");
}

juce::File PresetManager::presetFile (const juce::String& name) const
{
    return presetDirectory.getChildFile (name + PRESET_EXTENSION);
}

//==============================================================================
bool PresetManager::savePreset (const juce::String& name)
{
    return saveSound(name, apvts.copyState());
}

std::optional<PresetManager::Revision> PresetManager::inspect(const juce::String& name) const
{
    if (!validName(name)) return {};
    const auto file=presetFile(name);
    if (!file.exists()) return Revision{name,false,{}};
    juce::FileInputStream input(file);
    if (input.failedToOpen()) return {};
    const auto size=input.getTotalLength();
    if (size<0 || size>1024*1024) return {};
    Revision result{name,true,{}};
    if (input.readIntoMemoryBlock(result.bytes,1024*1024+1)!=size_t(size) || input.getTotalLength()!=size) return {};
    return result;
}

bool PresetManager::unchanged(const Revision& expected) const
{
    auto latest=inspect(expected.name);
    return latest && latest->exists==expected.exists && latest->bytes==expected.bytes;
}

bool PresetManager::saveConfirmed(const Revision& expected,const juce::ValueTree& sound)
{
    // Only the editor calls these commands. Serialise competing confirmations
    // across plug-in instances, without waiting for a busy writer.
    juce::InterProcessLock lock("Wiseman-SuzEQ-PresetCommit");
    if (!lock.enter(0)) return false;
    const juce::ScopeGuard release([&]{lock.exit();});
    return unchanged(expected) && saveSound(expected.name,sound);
}

bool PresetManager::deleteConfirmed(const Revision& expected)
{
    juce::InterProcessLock lock("Wiseman-SuzEQ-PresetCommit");
    if (!lock.enter(0)) return false;
    const juce::ScopeGuard release([&]{lock.exit();});
    return expected.exists && unchanged(expected) && deletePreset(expected.name);
}

bool PresetManager::saveSound(const juce::String& name, const juce::ValueTree& sound)
{
    if (!validName(name) || !sound.hasType("SuzEQState")) return false;
    auto stateXml = sound.createXml();
    if (!stateXml || !SuzEQ::validPresetState(*stateXml, apvts)) return false;

    // Create directory if it does not exist yet
    const auto& dir = presetDirectory;
    auto result = dir.createDirectory();
    if (result.failed())
    {
        DBG ("PresetManager::savePreset — could not create directory: " << result.getErrorMessage());
        return false;
    }

    // Wrap in outer element that carries metadata
    juce::XmlElement wrapper ("SuzEQPreset");
    wrapper.setAttribute ("name",    name);
    wrapper.setAttribute ("version", FORMAT_VERSION);
    wrapper.addChildElement (stateXml.release());

    // Write to disk
    const bool ok = wrapper.writeTo (presetFile (name));
    if (!ok)
    {
        DBG ("PresetManager::savePreset -- failed to write file for preset: " << name);
    }

    return ok;
}

//==============================================================================
bool PresetManager::loadPreset (const juce::String& name)
{
    auto sound = readPreset(name);
    if (!sound.isValid()) return false;
    apvts.replaceState(sound);
    return true;
}

juce::ValueTree PresetManager::readPreset(const juce::String& name) const
{
    if (name == FLAT_PRESET_NAME)
    {
        auto flat = defaultState.createCopy();
        if (!apvts.state.hasProperty("cleanStart")) flat.removeProperty("cleanStart",nullptr);
        if (!apvts.state.hasProperty("directStart")) flat.removeProperty("directStart",nullptr);
        if (!apvts.state.hasProperty("satBlend")) flat.removeProperty("satBlend",nullptr);
        if (!apvts.state.hasProperty("dspRevision")) flat.removeProperty("dspRevision", nullptr);
        else flat.setProperty("dspRevision", apvts.state["dspRevision"], nullptr);
        return flat;
    }
    auto file=inspect(name);
    return file ? decode(*file) : juce::ValueTree{};
}

juce::ValueTree PresetManager::decode(const Revision& file) const
{
    if (!file.exists || file.bytes.isEmpty() || file.bytes.getSize()>1024*1024) return {};
    auto xml=juce::XmlDocument::parse(juce::String::createStringFromData(file.bytes.getData(),int(file.bytes.getSize())));
    if (!xml || !xml->hasTagName("SuzEQPreset") || xml->getNumChildElements() != 1
        || xml->getStringAttribute("version") != juce::String(FORMAT_VERSION)) return {};
    auto* state = xml->getChildByName("SuzEQState");
    if (!state || !SuzEQ::validPresetState(*state, apvts)) return {};
    for (auto* child:state->getChildIterator()) if (child->getNumChildElements()) return {};
    return juce::ValueTree::fromXml(*state);
}

//==============================================================================
bool PresetManager::deletePreset(const juce::String& name)
{
    if (!presetExists(name)) return false;
    const auto trash = presetDirectory.getChildFile("Deleted");
    if (trash.createDirectory().failed()) return false;
    return presetFile(name).moveFileTo(trash.getNonexistentChildFile(name, PRESET_EXTENSION));
}

//==============================================================================
juce::StringArray PresetManager::getPresetNames() const
{
    juce::StringArray names;
    names.add (FLAT_PRESET_NAME);

    const auto& dir = presetDirectory;
    if (!dir.isDirectory())
        return names;

    juce::Array<juce::File> files;
    dir.findChildFiles (files, juce::File::findFiles, false,
                        juce::String ("*") + PRESET_EXTENSION);

    juce::StringArray userNames;
    for (const auto& f : files)
        if (validName(f.getFileNameWithoutExtension())) userNames.add(f.getFileNameWithoutExtension());

    userNames.sortNatural();
    names.addArray (userNames);

    return names;
}

//==============================================================================
bool PresetManager::presetExists (const juce::String& name) const
{
    return validName(name) && presetFile (name).existsAsFile();
}
