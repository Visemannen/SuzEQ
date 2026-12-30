#pragma once
#include "ParameterIDs.h"
#include "PluginProcessor.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <charconv>
#include <optional>

namespace BandEditing
{
inline bool cut(int type) { return type == ParamIDs::LowCut || type == ParamIDs::HighCut; }
inline bool gain(int type) { return !cut(type) && type != ParamIDs::Notch && type != ParamIDs::BandPass; }
inline const char* qLabel(int type)
{
    return type==ParamIDs::LowShelf || type==ParamIDs::HighShelf || type==ParamIDs::TiltShelf
        ? "Shape (Q)" : "Width (Q)";
}

inline float nodeGain(int type, float db, float q)
{
    if (type == ParamIDs::BandPass) return juce::Decibels::gainToDecibels(q);
    return gain(type) ? db : 0.f;
}

enum class Unit { hz, db, q };

inline std::optional<float> parse(juce::String text, Unit unit)
{
    text = text.trim().toLowerCase().replaceCharacter(',', '.');
    float scale = 1.f;
    if (unit == Unit::hz)
    {
        if (text.endsWith("hz")) text = text.dropLastCharacters(2).trimEnd();
        if (text.endsWith("k"))
        {
            text = text.dropLastCharacters(1).trimEnd();
            scale = 1000.f;
        }
    }
    else if (unit == Unit::db && text.endsWith("db"))
        text = text.dropLastCharacters(2).trimEnd();
    if (text.startsWithChar('+')) text = text.substring(1);
    if (text.isEmpty() || !text.containsOnly("0123456789.-")) return {};
    const auto str = text.toStdString();
    float value = 0;
    const auto end = str.data()+str.size();
    const auto result = std::from_chars(str.data(), end, value, std::chars_format::fixed);
    if (result.ec != std::errc{} || result.ptr != end || std::abs(value) > 1.e9f
        || (unit != Unit::db && value <= 0.f)) return {};
    return value * scale;
}

// Capture the previous edit before starting a new gesture on the editor thread.
inline void begin(juce::AudioProcessorValueTreeState& state)
{
    if (auto* p = dynamic_cast<SuzEQAudioProcessor*>(&state.processor)) p->finishEdit();
    if (state.undoManager) state.undoManager->beginNewTransaction();
}

inline void write(juce::AudioProcessorValueTreeState& state, const juce::String& id,
                  float value, bool inDrag = false)
{
    if (auto* p = state.getParameter(id))
    {
        const float target = p->convertTo0to1(value);
        if (p->getValue() == target) return;
        if (!inDrag) p->beginChangeGesture();
        p->setValueNotifyingHost(target);
        if (!inDrag) p->endChangeGesture();
    }
}
}
