#pragma once
#include "LookAndFeel.h"

// Keep the prompt inside this editor. Other instances and the host stay usable.
class RecoveryPrompt final : public juce::Component
{
public:
    std::function<bool(juce::Point<int>)> coversEdit;
    std::function<void()> attempted;
    std::function<void(unsigned)> allow;

    RecoveryPrompt()
    {
        setAlwaysOnTop(true);
        setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        keep.setToggleState(true,juce::dontSendNotification);
        keep.onClick=[this]{ close(); };
        edit.onClick=[this]{ close(); allow(epoch); };
        addChildComponent(keep);
        addChildComponent(edit);
    }

    bool showing() const { return keep.isVisible(); }
    void close()
    {
        keep.setVisible(false);
        edit.setVisible(false);
        repaint();
    }
    void open(unsigned session,bool pairs)
    {
        epoch=session;
        setTitle(pairs ? "Some saved pairs could not be restored" : "Only the active sound was recovered");
        detail=pairs ? "Your snapshots are available. Some saved pairs or shortcuts may be missing."
                     : "A and B now contain the same sound. Other snapshots and saved pairs are unavailable.";
        setDescription(detail+" "+advice);
        keep.setVisible(true);
        edit.setVisible(true);
        toFront(false);
        if (isShowing()) keep.grabKeyboardFocus();
        repaint();
    }
    bool hitTest(int x,int y) override { return showing() || coversEdit({x,y}); }
    void mouseDown(const juce::MouseEvent&) override { if (!showing()) attempted(); }
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override
    {
        if (!showing()) attempted();
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (!showing()) return false;
        if (key==juce::KeyPress::escapeKey) close();
        return true;
    }
    void resized() override
    {
        box=getLocalBounds().withSizeKeepingCentre(432,216);
        keep.setBounds(box.getRight()-267,box.getBottom()-50,130,32);
        edit.setBounds(box.getRight()-128,box.getBottom()-50,108,32);
    }
    void paint(juce::Graphics& g) override
    {
        if (!showing()) return;
        const auto& p=SuzEQLookAndFeel::of(*this);
        const auto amber=p.surface.getPerceivedBrightness()>.55f ? juce::Colour(0xff823800)
                                                                 : juce::Colour(0xffffc476);
        g.fillAll(juce::Colours::black.withAlpha(.48f));
        g.setColour(p.surface);
        g.fillRoundedRectangle(box.toFloat(),8.f);
        g.setColour(amber);
        g.drawRoundedRectangle(box.toFloat(),8.f,1.5f);
        auto body=box.reduced(20,14);
        g.setFont(juce::Font(juce::FontOptions(18.f)).boldened());
        g.drawText(getTitle(),body.removeFromTop(30),juce::Justification::centredLeft);
        g.setColour(p.ink);
        g.setFont(juce::Font(juce::FontOptions(16.f)));
        for (auto text : {detail,advice})
            g.drawFittedText(text,body.removeFromTop(54),juce::Justification::centredLeft,3,1.f);
    }
private:
    unsigned epoch=0;
    juce::Rectangle<int> box;
    juce::TextButton keep{"Keep protected"}, edit{"Allow edits"};
    juce::String detail, advice{"Save a copy of the song in your host before editing. Saving changes can replace the original list."};
};
