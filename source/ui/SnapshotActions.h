#pragma once
#include "KeyboardNavigation.h"
#include "LookAndFeel.h"
#include "../SnapshotSet.h"

// A local flyout keeps the editor's scale, focus and colours in the host.
class SnapshotActions final : public juce::Component
{
    using Bank=SuzEQ::SnapshotSet;
    using Group=Bank::Group;
    struct Item final : SuzEQ::EditorButton
    {
        void paintButton(juce::Graphics& g,bool hover,bool down) override
        {
            const auto& p=SuzEQLookAndFeel::of(*this);
            const bool hot=isEnabled() && (hover || down || hasKeyboardFocus(false));
            if (hot)
            {
                g.setColour(p.accent);
                g.fillRoundedRectangle(getLocalBounds().toFloat(),3);
            }
            g.setColour(!isEnabled()?p.muted:hot?p.selected:p.ink);
            g.setFont(juce::FontOptions(13.f,juce::Font::bold));
            g.drawText(getButtonText(),getLocalBounds().reduced(9,0),juce::Justification::centredLeft);
        }
    };
    std::array<Item,4> items;
    juce::String ids;
    unsigned revision=0;
    bool confirm=false, unlock=false;
    juce::Rectangle<int> box() const { return {getWidth()-194,getHeight()-116,194,116}; }
    void label(int index,juce::String text,bool enabled=true)
    {
        auto& b=items[size_t(index)];
        b.setButtonText(text);
        b.setName(text);
        b.setTitle(text);
        b.setEnabled(enabled);
        b.setVisible(true);
    }
    void first()
    {
        if (isShowing() && getPeer()) items[0].grabKeyboardFocus();
    }
    void choose(int index)
    {
        if (!isVisible() || !items[size_t(index)].isEnabled()) return;
        if (!confirm && index==3)
        {
            confirm=true;
            label(0,"Cancel");
            label(1,"Remove "+juce::String(ids.length()));
            items[2].setVisible(false);
            items[3].setVisible(false);
            items[1].setTitle("Remove snapshots "+ids);
            resized();
            repaint();
            first();
            return;
        }
        dismiss();
        if (index==0)
        {
            if (!confirm) color();
            return;
        }
        apply(ids,confirm?Group::remove:index==1?Group::duplicate:unlock?Group::unlock:Group::lock,revision);
    }
public:
    std::function<void()> dismiss, color;
    std::function<void(juce::String,Group,unsigned)> apply;
    SnapshotActions()
    {
        for (int i=0;i<4;++i)
        {
            auto& item=items[size_t(i)];
            addAndMakeVisible(item);
            item.onClick=[this,i]{ choose(i); };
        }
    }
    void open(const Bank& bank,const juce::String& selected,unsigned edits)
    {
        if (selected.isEmpty()) return;
        int unlocked=0;
        juce::String reason;
        ids.clear();
        for (int i=0;i<bank.size();++i)
        {
            const auto id=bank.idAt(i);
            if (!selected.containsChar(id)) continue;
            ids+=juce::String::charToString(id);
            if (!bank.locked(id)) ++unlocked;
            if (reason.isEmpty() || bank.locked(id)) reason=bank.removalBlock(id);
        }
        if (ids.length()!=selected.length()) return;
        revision=edits;
        confirm=false;
        unlock=unlocked==0;
        const auto n=juce::String(ids.length());
        const int free=26-bank.size();
        label(0,"Set color...");
        label(1,free>=ids.length()?"Duplicate "+n:"Duplicate  /  "+juce::String(free)+" free",free>=ids.length());
        label(2,unlock?"Unlock "+n:"Lock "+juce::String(unlocked));
        label(3,reason.isEmpty()?juce::String("Remove..."):"Remove  /  "+reason,reason.isEmpty());
        resized();
        setVisible(true);
        toFront(false);
        first();
    }
    void resized() override
    {
        auto r=box().reduced(5,4);
        if (confirm)
        {
            // A second click at the original Remove position must cancel.
            items[0].setBounds(r.removeFromBottom(27));
            items[1].setBounds(r.removeFromBottom(27));
        }
        else for (auto& b:items) b.setBounds(r.removeFromTop(27));
    }
    void paint(juce::Graphics& g) override
    {
        const auto& p=SuzEQLookAndFeel::of(*this);
        auto area=box().toFloat().reduced(.5f);
        g.setColour(p.panel);
        g.fillRoundedRectangle(area,5);
        g.setColour(p.edge);
        g.drawRoundedRectangle(area,5,1);
        if (!confirm) return;
        g.setColour(p.ink);
        g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        auto r=box().reduced(12,5);
        g.drawText("Remove snapshots?",r.removeFromTop(18),juce::Justification::centredLeft);
        for (int i=0;i<ids.length();i+=13)
            g.drawText(ids.substring(i,i+13),r.removeFromTop(17),juce::Justification::centredLeft);
    }
    void mouseDown(const juce::MouseEvent&) override { dismiss(); }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key==juce::KeyPress::escapeKey) { dismiss(); return true; }
        const bool tab=key.isKeyCode(juce::KeyPress::tabKey);
        const auto mods=key.getModifiers().getRawFlags();
        if ((!tab && key!=juce::KeyPress::upKey && key!=juce::KeyPress::downKey)
            || (mods && !(tab && mods==juce::ModifierKeys::shiftModifier))) return false;
        const int step=key==juce::KeyPress::upKey || mods?3:1;
        for (int i=0;i<4;++i)
            if (items[size_t(i)].hasKeyboardFocus(false))
            {
                do { i=(i+step)%4; } while (!items[size_t(i)].isVisible() || !items[size_t(i)].isEnabled());
                items[size_t(i)].grabKeyboardFocus();
                return true;
            }
        return false;
    }
};
