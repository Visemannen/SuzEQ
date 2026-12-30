#pragma once
#include "PluginProcessor.h"

namespace SuzEQ
{
struct CopyConfirmation
{
    using Processor = SuzEQAudioProcessor;
    char source, target;
    unsigned session, edits;
    juce::String details;

    static std::optional<CopyConfirmation> prepare(Processor& p, char from, char to, unsigned epoch)
    {
        const auto revision = p.getEditEpoch();
        const auto bank = p.snapshotView();
        if (p.getRestoreEpoch()!=epoch || bank.active()!=from || from==to
            || !bank.contains(to) || bank.locked(to)) return {};

        auto describe = [&](char id)
        {
            const auto name = bank.name(id).isNotEmpty() ? bank.name(id) : bank.origin(id);
            return juce::String::charToString(id) + (name.isEmpty() ? juce::String() : "   "+name);
        };
        juce::StringArray pairs;
        for (const auto& pair : bank.pairs())
            if (pair.key.containsChar(to))
                pairs.add(pair.key + (pair.label.isEmpty() ? juce::String() : "   "+pair.label));
        auto text = "From   "+describe(from)+"\nTo        "+describe(to)+"\n\n";
        text += pairs.isEmpty() ? "No saved pairs use this destination."
            : "Saved pairs that will use the new sound ("+juce::String(pairs.size())+")\n"+pairs.joinIntoString("\n");
        return CopyConfirmation{from,to,epoch,revision,text};
    }

    std::unique_ptr<juce::AlertWindow> dialog(juce::Component* owner) const
    {
        const auto id = juce::String::charToString(target);
        auto box = std::make_unique<juce::AlertWindow>("Copy "+juce::String::charToString(source)+" to "+id+"?",
            "This replaces the sound in "+id+". Its name and pair links stay the same.",
            juce::MessageBoxIconType::QuestionIcon, owner);
        box->addTextBlock(details);
        box->setEscapeKeyCancels(true);
        box->addButton("Cancel",0);
        box->addButton("Replace "+id,1);
        return box;
    }

    bool apply(Processor& p, int result) const
    {
        if (result!=1) return false;
        return p.editSnapshots([&](Processor::Snapshots& bank)
        {
            return p.getEditEpoch()==edits && bank.active()==source && bank.copyTo(source,target);
        },session);
    }
};
}
