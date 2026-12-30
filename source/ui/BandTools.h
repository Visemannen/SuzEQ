#pragma once
#include "LookAndFeel.h"
#include "dsp/BandChannels.h"

namespace SuzEQ
{
inline juce::Colour laneInk(const juce::Component& c,int lane)
{
    const auto light=SuzEQLookAndFeel::of(c).graph.getBrightness()>.65f;
    if(lane==BandChannels::mid) return juce::Colour(light?0xff925000:0xffffca80);
    return juce::Colour(light?0xff006955:0xff79ddd1);
}

class BandTools final : public juce::Component
{
    class Listen final : public juce::TextButton
    {
    public:
        std::function<void()> start;
        std::function<void(int)> move;
        std::function<void(bool)> finish;
        bool keyboard=false, sweeping=false;
        void mouseDown(const juce::MouseEvent& e) override
        {
            if(e.mods.isLeftButtonDown() && isEnabled() && !keyboard)
            {
                sweeping=false;
                start();
            }
        }
        void mouseDrag(const juce::MouseEvent& e) override
        {
            if(keyboard || !e.mods.isLeftButtonDown())return;
            // Do not mistake an isolated cursor jump during capture for
            // the start of a sweep. Once started, use the whole graph.
            const int dx=sweepDistance(e);
            if(!sweeping)
            {
                if(dx==0 || std::abs(dx)>getWidth() ||
                   std::abs(e.getDistanceFromDragStartY())>getHeight())return;
                sweeping=true;
            }
            move(dx);
        }
        static int sweepDistance(const juce::MouseEvent& e) noexcept
        {
            const int dx=e.getDistanceFromDragStartX();
            return std::abs(dx)<3 ? 0 : dx;
        }
        void mouseUp(const juce::MouseEvent& e) override
        {
            if(keyboard || !e.mods.isLeftButtonDown())return;
            // A synthetic drag can arrive during capture. Only the actual
            // release position may commit a frequency automation gesture.
            const int dx=sweepDistance(e);
            if(dx!=0)move(dx);
            finish(dx!=0);
        }
        bool keyPressed(const juce::KeyPress& k) override
        {
            if(k!=juce::KeyPress::returnKey || !isEnabled()) return false;
            if(!keyboard) {keyboard=true;start();}
            return true;
        }
        bool keyStateChanged(bool) override
        {
            if(!keyboard)return false;
            if(!juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::returnKey))
            {keyboard=false;finish(true);}
            return true;
        }
        void focusLost(FocusChangeType cause) override
        {
            keyboard=false;
            if(finish) finish(false);
            TextButton::focusLost(cause);
        }
        void paintButton(juce::Graphics& g,bool over,bool down) override
        {
            auto& look=getLookAndFeel();
            look.drawButtonBackground(g,*this,findColour(juce::TextButton::buttonColourId),over,down);
            const auto& p=SuzEQLookAndFeel::of(*this);
            g.setColour(getToggleState()?p.selected:p.ink);
            g.setFont(juce::FontOptions(13.f,juce::Font::bold));
            g.drawText("Solo",29,0,40,getHeight(),juce::Justification::centred);
            juce::Path arc;
            arc.addCentredArc(16,14,7,7,0,-1.65f,1.65f,true);
            g.strokePath(arc,juce::PathStrokeType(1.7f));
            for(float x:{8.f,20.f})g.fillRoundedRectangle(x,13,4,8,1);
        }
    };
public:
    Listen solo;
    std::array<juce::TextButton,3> lanes;
    std::function<void(int)> route;
    BandTools()
    {
        setSize(264,39);
        const char* tips[]={"Apply this band to both channels.",
            "Mid is the sum of left and right. Try it on a centred voice.",
            "Side is the difference between left and right. Identical channels have no Side."};
        int x=6;
        for(int i=0;i<3;++i)
        {
            auto& btn=lanes[size_t(i)];
            btn.setButtonText(BandChannels::name(i));
            btn.setTooltip(tips[i]);
            btn.setDescription(tips[i]);
            btn.setBounds(x,6,i==0?64:49,27);
            x=btn.getRight()+3;
            btn.onClick=[this,i]{route(i);};
            addAndMakeVisible(btn);
        }
        solo.setButtonText("Solo");
        solo.setName("Hold for Band Solo");
        solo.setComponentID("bandSolo");
        solo.setTooltip("Hold or press Enter to listen. Drag sideways to sweep. Release to keep the frequency. Escape cancels. Stop before real-time export.");
        solo.setDescription(solo.getTooltip());
        solo.setBounds(181,6,77,27);
        addAndMakeVisible(solo);
    }
    void select(int lane)
    {
        for(int i=0;i<3;++i)
            lanes[size_t(i)].setToggleState(i==lane,juce::dontSendNotification);
    }
    void paint(juce::Graphics& g) override
    {
        const auto& p=SuzEQLookAndFeel::of(*this);
        const auto rect=getLocalBounds().toFloat().reduced(.5f);
        g.setColour(p.panel);g.fillRoundedRectangle(rect,6.f);
        g.setColour(p.edge);g.drawRoundedRectangle(rect,6.f,1.f);
    }
};
}
