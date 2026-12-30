#pragma once
#include "KeyboardNavigation.h"
#include "LookAndFeel.h"
#include "PluginProcessor.h"

// An editor-local popover follows the plug-in's zoom, including small host windows.
class OversamplingPanel final : public juce::Component
{
    friend struct FilterChecks;
    friend class HelpOverlay;
    bool guideOnly=false;
    using String=juce::String;
    using Key=juce::KeyPress;
    SuzEQAudioProcessor& owner;
    std::array<SuzEQ::EditorButton,8> buttons;
    unsigned epoch=0;
    int depth=-1;
    bool linear=false,locked=false;
    static constexpr auto stopHint="Stop playback to change oversampling.";
    double rate=0;
    String latency,detail;

    juce::Rectangle<int> box() const { return {getWidth()-428,getHeight()-340,416,237}; }

    void select(int i)
    {
        if(!isVisible() || guideOnly)return;
        if(i==7 || epoch!=owner.getRestoreEpoch() || owner.editsProtected())return dismiss();
        owner.setOversampling(i<5?i:depth,i<5?linear:i==6,epoch);
        refresh();
        changed();
    }

public:
    std::function<void()> dismiss,changed;
    explicit OversamplingPanel(SuzEQAudioProcessor& p):owner(p)
    {
        setTitle("Oversampling");
        setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        const char* labels[]={"1x","2x","4x","8x","16x","Low Latency","Linear Phase","x"};
        for(int i=0;i<8;++i)
        {
            auto& b=buttons[size_t(i)];
            b.setButtonText(labels[i]);
            b.setTitle(i==7?"Close oversampling":labels[i]);
            b.setExplicitFocusOrder(i+1);
            b.onClick=[this,i]{select(i);};
            addAndMakeVisible(b);
        }
        buttons[0].setTooltip("Use the original sample rate. The selected filter is saved for higher rates.");
        buttons[5].setTooltip("Use the original filter for tracking. High frequencies may cancel with a separate dry track.");
        buttons[6].setTooltip("Align the oversampling filters for parallel mixing. Sharp attacks may have a short pre-ring.");
        buttons[7].setTooltip("Close oversampling (Escape)");
    }
    static String delayText(SuzEQ::EQProcessor& eq,int order,bool phase,double hz)
    {
        if (hz<=0) return "Sample rate unavailable";
        const int delay=eq.getLatencyForOrder(order,phase);
        return String(delay)+" samples   /   "+String(1000.*delay/hz,2)+" ms at "
            +String(hz/1000.,std::fmod(hz,1000.)==0?0:1)+" kHz";
    }
    void open(bool guide=false)
    {
        guideOnly=guide;
        epoch=owner.getRestoreEpoch();
        depth=-1;
        setVisible(true);
        toFront(false);
        refresh();
        if(!guide && isShowing() && getPeer() && depth>=0)buttons[size_t(depth)].grabKeyboardFocus();
    }
    void refresh()
    {
        if(!isVisible())return;
        if(!guideOnly && (epoch!=owner.getRestoreEpoch() || owner.editsProtected()))return dismiss();
        auto& eq=owner.getEQProcessor();
        const auto sr=eq.getSpectrumAnalyzer().getSampleRate();
        const bool busy=owner.oversamplingLocked();
        if(depth==owner.getOversamplingOrder() && linear==owner.usesLinearPhase() && sr==rate && locked==busy)return;
        locked=busy;
        rate=sr;
        depth=owner.getOversamplingOrder();
        linear=owner.usesLinearPhase();
        for(int i=0;i<7;++i)
            buttons[size_t(i)].setToggleState(i==depth || i==(linear?6:5),juce::dontSendNotification);
        latency=delayText(eq,depth,linear,rate);
        detail=depth==0?"At 1x, the selected filter is saved but inactive.":
            linear?"For parallel mixing. EQ bands keep their own phase response.":
                   "For tracking. Check the treble when mixing with a dry track.";
        setDescription(latency+". "+detail+(locked ? String(" ")+stopHint : String{}));
        for(int i=0;i<7;++i)buttons[size_t(i)].setDescription(locked ? stopHint : "");
        repaint(box());
    }
    void resized() override
    {
        auto r=box();
        for(int i=0;i<5;++i)buttons[size_t(i)].setBounds(r.getX()+17+i*78,r.getY()+45,70,33);
        for(int i=0;i<2;++i)buttons[size_t(i+5)].setBounds(r.getX()+17+i*195,r.getY()+114,187,33);
        buttons[7].setBounds(r.getRight()-44,r.getY()+9,28,26);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if(!box().contains(e.getPosition()))dismiss();
    }
    bool keyPressed(const Key& key) override
    {
        if(guideOnly)return false;
        if(key==Key::escapeKey){dismiss();return true;}
        if(key.getModifiers().isAnyModifierKeyDown())return false;
        int i=0;
        while(i<8 && !buttons[size_t(i)].hasKeyboardFocus(false))++i;
        if(i>=7)return false;
        if(key==Key::leftKey || key==Key::rightKey)
        {
            const int start=i<5?0:5, count=i<5?5:2;
            i=start+(i-start+count+(key==Key::rightKey?1:-1))%count;
        }
        else if(key==Key::upKey || key==Key::downKey)i=i<5?(linear?6:5):depth;
        else return false;
        buttons[size_t(i)].grabKeyboardFocus();
        return true;
    }
    void paint(juce::Graphics& g) override
    {
        const auto& p=SuzEQLookAndFeel::of(*this);
        auto r=box();
        g.setColour(p.surface);
        g.fillRoundedRectangle(r.toFloat(),7);
        g.setColour(p.edge);
        g.drawRoundedRectangle(r.toFloat().reduced(.5f),7,1);
        g.addTransform(juce::AffineTransform::translation(float(r.getX()),float(r.getY())));
        auto line=[&](String s,int y,float size,juce::Colour colour,bool bold)
        {
            g.setColour(colour);
            g.setFont(juce::FontOptions(size,bold?juce::Font::bold:juce::Font::plain));
            g.drawFittedText(s,17,y,382,22,juce::Justification::centredLeft,1);
        };
        line("Oversampling",10,18.f,p.ink,true);
        line("Oversampling filter",86,14.f,p.ink,true);
        line(latency,158,15.f,p.readable(p.accent,p.surface),true);
        line(detail,181,13.f,p.ink,false);
        if(locked)
            line(stopHint,204,13.f,p.id==SuzEQLookAndFeel::Classic ? p.band(4) : p.readable(p.accent,p.surface),true);
        else
            line("Stop playback before changing latency.",204,13.f,p.muted,false);
    }
};
