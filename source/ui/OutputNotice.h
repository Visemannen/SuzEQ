#pragma once
#include "LookAndFeel.h"
#include "dsp/OutputProtection.h"

// A non-modal notice inside the graph. The original controls never reflow.
// Move switches edges so even the points under the notice remain accessible.
class OutputNotice final : public juce::Component
{
    using Guard = SuzEQ::OutputProtection;
    using Phase = Guard::Phase;
public:
    OutputNotice(Guard& source, SuzEQ::ExportAlert& alert) : guard(source), exports(alert)
    {
        setComponentID("outputNotice");
        for (auto* b : {&move,&details,&action}) addAndMakeVisible(*b);
        move.setComponentID("moveNotice");
        move.setTooltip("Move the notice to the other edge of the graph");
        details.setComponentID("showDetails");
        action.setComponentID("resumeOutput");
        details.onClick=[this]
        {
            expanded=!expanded;
            details.setButtonText(expanded ? "Less" : "Details");
            place();
        };
        move.onClick=[this]{ top=!top; place(); };
        action.onClick=[this]
        {
            if (advisory)
            {
                exports.dismiss(ticket);
                update();
            }
            else if (seen.phase()==Phase::ready)
                guard.requestResume(seen);
            else if (seen.phase()==Phase::active)
            {
                guard.dismiss(seen);
                if (seen.offline() && exports.local(ticket)) exports.dismiss(ticket);
                update();
            }
        };
        update();
    }

    void setGraphArea(juce::Rectangle<int> r) { area=r; place(); }

    void update()
    {
        const auto now=guard.status();
        const auto next=exports.pending();
        const bool local=now.muted() || now.phase()==Phase::fading || guard.hasNotice(now);
        const bool visible=local || next!=0;
        if (now.token==seen.token && next==ticket && visible==isVisible() && advisory==(!local && next!=0)) return;
        ticket=next;
        advisory=!local && next!=0;
        seen=now;
        setVisible(visible);
        if (!visible) return;
        details.setVisible(!advisory);
        resized();
        if (advisory)
        {
            expanded=false;
            details.setButtonText("Details");
            action.setEnabled(true);
            action.setButtonText("Dismiss");
            title="Check export   /   Windows session";
            hint="A SuzEQ export was muted. Check your mix and stems.";
            setTitle(title);
            setDescription(hint+" The song and track are unknown.");
            place();
            repaint();
            return;
        }

        const auto phase=seen.phase();
        action.setEnabled(phase==Phase::ready || phase==Phase::active);
        action.setButtonText(phase==Phase::active ? "Close" : "Resume");
        title=seen.muted() ? "Output muted" : phase==Phase::fading ? "Resuming audio" : "Output active";
        if (seen.offline() || ticket) title+="   /   Check export";
        switch (phase)
        {
            case Phase::high: hint="Lower the level and check the signal chain."; break;
            case Phase::waiting: hint="Play a signal at a lower level to check it."; break;
            case Phase::checking: hint="Checking the corrected level…"; break;
            case Phase::ready: hint="Level back in range. Resume when ready."; break;
            case Phase::armed: hint="Waiting for audio to start the fade-in."; break;
            case Phase::fading: hint="Fading in under protection."; break;
            case Phase::active: hint="Audio restored. Check the last event in Details."; break;
        }
        reason=seen.numerical() ? "Numerical overload in the signal path." : "Output exceeded +24 dBFS after OUT.";
        setTitle(title);
        setDescription(reason+" "+hint);
        repaint();
    }

    void resized() override
    {
        const int right=getWidth()-10;
        action.setBounds(right-80,11,80,32);
        details.setBounds(right-157,11,71,32);
        move.setBounds(right-(advisory ? 144 : 221),11,58,32);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& p=SuzEQLookAndFeel::of(*this);
        auto box=getLocalBounds().toFloat().reduced(1.f);
        const auto amber=p.surface.getPerceivedBrightness()>.55f ? juce::Colour(0xff823800)
                                                                 : juce::Colour(0xffffc476);
        const auto accent=seen.muted() || advisory ? amber : p.accent;
        g.setColour(p.surface);
        g.fillRoundedRectangle(box,7.f);
        g.setColour(accent);
        g.drawRoundedRectangle(box,7.f,1.5f);
        g.setFont(juce::Font(juce::FontOptions(15.f)).boldened());
        const int textWidth=getWidth()-(advisory ? 178 : 250);
        g.setColour(p.readable(accent,p.surface));
        g.drawText(title,14,6,textWidth,20,juce::Justification::centredLeft);
        g.setFont(juce::Font(juce::FontOptions(13.5f)));
        g.setColour(p.ink);
        g.drawFittedText(hint,14,25,textWidth,21,juce::Justification::centredLeft,1);
        if (!expanded) return;
        g.setColour(p.edge);
        g.drawHorizontalLine(51,14.f,float(getWidth()-14));
        g.setColour(p.ink);
        g.drawText("Last event    "+reason,14,55,getWidth()-28,21,juce::Justification::centredLeft);
        g.drawText("Both channels were muted. Resume requires 250 ms at or below 0 dBFS.",
                   14,77,getWidth()-28,21,juce::Justification::centredLeft);
        g.drawText(seen.offline() || ticket ? "Offline audio was muted. Check the render and export again after correction."
                                  : "A silent input cannot clear a stop. Move keeps the graph accessible.",
                   14,99,getWidth()-28,21,juce::Justification::centredLeft);
    }

private:
    void place()
    {
        const auto frame=area.reduced(6);
        if (frame.isEmpty()) return;
        const int h=expanded?128:54;
        setBounds(frame.getRight()-juce::jmin(550,frame.getWidth()),
                  top ? frame.getY() : frame.getBottom()-h, juce::jmin(550,frame.getWidth()),h);
    }
    Guard& guard;
    SuzEQ::ExportAlert& exports;
    SuzEQ::ExportAlert::Ticket ticket=0;
    bool advisory=false;
    Guard::Status seen{};
    juce::TextButton move{"Move"}, details{"Details"}, action{"Resume"};
    juce::String title,hint,reason;
    juce::Rectangle<int> area;
    bool expanded=false,top=false;
};
