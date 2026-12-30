#pragma once
#include "LookAndFeel.h"
#include "KeyboardNavigation.h"

namespace SuzEQ
{
// One local, keyboard-contained surface. No extra desktop or modal event loop.
class ChoicePanel final : public juce::Component
{
    using Text=juce::String;
    using Rect=juce::Rectangle<int>;
public:
    struct Row final : EditorButton
    {
        Text detail;
        std::function<void(juce::Graphics&,Rect)> icon;
        bool card=false, centred=false, toggle=false;
        void focusGained(FocusChangeType cause) override
        {
            EditorButton::focusGained(cause);
            revealRow(*this);
        }
        void paintButton(juce::Graphics& g,bool hover,bool down) override
        {
            const auto& p=SuzEQLookAndFeel::of(*this);
            const bool hot=isEnabled() && (hover || down || hasKeyboardFocus(false));
            const bool on=getToggleState();
            auto r=getLocalBounds().reduced(2);
            const auto bg=on?p.surface.interpolatedWith(p.accent,.16f):p.surface;
            g.setColour(bg);
            if (hot || on || card || centred) g.fillRoundedRectangle(r.toFloat(),4);
            g.setColour(hot || on?p.accent:p.edge);
            if (hot || on || card || centred) g.drawRoundedRectangle(r.toFloat(),4,hot?2.f:1.f);
            r.reduce(8,0);
            if (icon) icon(g,card?r.removeFromTop(r.getHeight()-24).reduced(0,5):r.removeFromLeft(42));
            if (toggle)
            {
                auto track=r.removeFromRight(30).withSizeKeepingCentre(28,16).toFloat();
                g.setColour(on?p.accent:p.muted);
                g.fillRoundedRectangle(track,8);
                g.setColour(p.graph);
                g.fillEllipse(track.getX()+(on?14:2),track.getY()+2,12,12);
            }
            else if (on)
            {
                auto a=r.removeFromRight(15).getCentre().toFloat();
                g.setColour(p.accent);
                g.drawLine(a.x-5,a.y,a.x-2,a.y+4,2);
                g.drawLine(a.x-2,a.y+4,a.x+5,a.y-5,2);
            }
            g.setFont(juce::FontOptions(13.f,juce::Font::bold));
            g.setColour(p.readable(!isEnabled()?p.muted:on?p.accent:p.ink,bg));
            if (detail.isNotEmpty())
            {
                g.drawText(getButtonText(),r.removeFromTop(r.getHeight()/2+2),juce::Justification::centredLeft);
                g.setFont(juce::FontOptions(12.5f));
                g.setColour(p.readable(p.muted,bg));
                g.drawText(detail,r,juce::Justification::centredLeft);
            }
            else g.drawText(getButtonText(),r,centred?juce::Justification::centred:juce::Justification::centredLeft);
        }
    };
    ChoicePanel()
    {
        setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        addAndMakeVisible(close);
        close.setTitle("Close menu");
        close.onClick=[this]{ dismiss(); };
        addAndMakeVisible(scroll);
        scroll.setViewedComponent(&body,false);
        scroll.setScrollBarsShown(true,false);
        scroll.setScrollBarThickness(10);
    }
    void begin(juce::Component& button,Text title,int width,std::function<void(int)> callback)
    {
        anchor=&button;
        heading=title;
        setTitle(title);
        pick=std::move(callback);
        rows.clear();
        body.setSize(width-30,1);
        scroll.setViewPosition(0,0);
    }
    Row& add(int id,Text name,bool enabled=true,bool selected=false,Text detail={},int columns=1,int col=0,int height=0)
    {
        auto& row=*rows.emplace_back(std::make_unique<Row>());
        row.setButtonText(name);
        row.setName(name);
        row.setTitle(name+(selected?" (selected)":""));
        row.setDescription(detail);
        row.setTooltip(name+(detail.isEmpty()?Text():"\n"+detail));
        row.detail=detail;
        row.setToggleState(selected,juce::dontSendNotification);
        row.setEnabled(enabled);
        row.onClick=[this,id]
        {
            if (!isVisible()) return;
            auto fn=pick;
            dismiss();
            fn(id);
        };
        if (!height) height=detail.isEmpty()?32:46;
        if (!col) body.setSize(body.getWidth(),body.getHeight()+height);
        const int w=body.getWidth()/columns;
        row.setBounds(col*w,body.getHeight()-height,w,height);
        body.addAndMakeVisible(row);
        return row;
    }
    void show(int first=0)
    {
        resized();
        setVisible(true);
        toFront(false);
        auto* focus=rows.at(size_t(first)).get();
        if (!focus->isEnabled())
            for (auto& r:rows) if (r->isEnabled()) { focus=r.get(); break; }
        revealRow(*focus);
        if (isShowing() && getPeer())
        {
            if (focus->isEnabled()) focus->grabKeyboardFocus();
            else close.grabKeyboardFocus();
        }
        repaint();
    }
    void dismiss()
    {
        setVisible(false);
        if (anchor && anchor->isShowing() && anchor->getPeer()) anchor->grabKeyboardFocus();
    }
    void resized() override
    {
        if (!anchor) return;
        auto at=getLocalArea(anchor,anchor->getLocalBounds());
        box=Rect(at.getX(),at.getBottom()+4,body.getWidth()+30,body.getHeight()+48)
                .constrainedWithin(getLocalBounds().reduced(6));
        close.setBounds(box.getRight()-34,box.getY()+6,26,24);
        scroll.setBounds(box.reduced(10,6).withTrimmedTop(36));
    }
    void paint(juce::Graphics& g) override
    {
        const auto& p=SuzEQLookAndFeel::of(*this);
        g.setColour(p.panel);
        g.fillRoundedRectangle(box.toFloat(),7);
        g.setColour(p.edge);
        g.drawRoundedRectangle(box.toFloat(),7,1);
        g.setColour(p.ink);
        g.setFont(juce::FontOptions(15.f,juce::Font::bold));
        g.drawText(heading,box.getX()+13,box.getY(),box.getWidth()-55,36,juce::Justification::centredLeft);
    }
    void mouseDown(const juce::MouseEvent& e) override { if (!box.contains(e.getPosition())) dismiss(); }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (k==juce::KeyPress::escapeKey) { dismiss(); return true; }
        const bool tab=k.isKeyCode(juce::KeyPress::tabKey);
        const bool back=k==juce::KeyPress::upKey || k==juce::KeyPress::leftKey || (tab && k.getModifiers().isShiftDown());
        if (!back && !tab && k!=juce::KeyPress::downKey && k!=juce::KeyPress::rightKey) return false;
        int n=int(rows.size()),i=n;
        for(int j=0;j<n;++j) if(rows[size_t(j)]->hasKeyboardFocus(false)) i=j;
        do { i=(i+(back?n:1))%(n+1); } while(i<n && !rows[size_t(i)]->isEnabled());
        if (i==n) close.grabKeyboardFocus();
        else rows[size_t(i)]->grabKeyboardFocus();
        return true;
    }
private:
    juce::Component::SafePointer<juce::Component> anchor;
    Text heading;
    Rect box;
    std::function<void(int)> pick;
    juce::Component body;
    struct MenuViewport final : juce::Viewport
    {
        bool keyPressed(const juce::KeyPress& k) override
        {
            // Let the menu move focus even when 100 rows require a scrollbar.
            if (k==juce::KeyPress::upKey || k==juce::KeyPress::downKey) return false;
            return Viewport::keyPressed(k);
        }
    } scroll;
    EditorButton close{"x"};
    std::vector<std::unique_ptr<Row>> rows;
};
}
