#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <charconv>
#include <set>
#include "dsp/BandChannels.h"

namespace SuzEQ
{
// Check the entire file before touching live parameters. The v1 serializer
// writes one PARAM per APVTS parameter, including all six saturation controls.
inline bool validPresetState(const juce::XmlElement& state,
                             juce::AudioProcessorValueTreeState& apvts)
{
    if(state.hasAttribute("bandChannels") && !BandChannels::valid(state.getStringAttribute("bandChannels"))) return false;
    const auto revision = state.getStringAttribute("dspRevision", "0");
    if (state.hasAttribute("directStart") && state.getStringAttribute("directStart")!="1") return false;
    if (state.hasAttribute("cleanStart") && state.getStringAttribute("cleanStart")!="1") return false;
    if (state.hasAttribute("satBlend") && state.getStringAttribute("satBlend")!="1") return false;
    if (revision != "0" && revision != "1" && revision != "2" && revision != "3") return false;
    std::set<juce::String> seen;
    for (auto* element : state.getChildIterator())
    {
        const auto id = element->getStringAttribute("id");
        auto* param = apvts.getParameter(id);
        if (!element->hasTagName("PARAM") || !param || !seen.insert(id).second) return false;
        const auto text = element->getStringAttribute("value").toStdString();
        if (text.empty() || text.find_first_not_of("0123456789.+-eE") != std::string::npos) return false;
        const auto end = text.data()+text.size();
        double v = 0;
        const auto parsed = std::from_chars(text.data(), end, v);
        if (parsed.ec != std::errc{} || parsed.ptr != end) return false;
        const auto& range = param->getNormalisableRange();
        const double tolerance = 1.e-6 * (range.end-range.start);
        if (v < range.start-tolerance || v > range.end+tolerance) return false;
        if (param->isDiscrete() && std::abs(v-std::round(v)) > .00001) return false;
    }
    return seen.size() == size_t(apvts.processor.getParameters().size());
}
}
