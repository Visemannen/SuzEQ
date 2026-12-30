#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace SuzEQ
{
// JUCE buttons normally click on any Return, including DAW key combinations.
struct EditorButton : juce::TextButton
{
    using TextButton::TextButton;
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key.isKeyCode(juce::KeyPress::returnKey) && key.getModifiers().isAnyModifierKeyDown())
            return false;
        return TextButton::keyPressed(key);
    }
};

// Use local panels for pointer, keyboard and accessibility activation.
struct PanelCombo : juce::ComboBox
{
    std::function<void()> open;
    void showPopup() override { if (open) open(); }
    void mouseDown(const juce::MouseEvent&) override { showPopup(); }
    void mouseUp(const juce::MouseEvent&) override {}
    void mouseDrag(const juce::MouseEvent&) override {}
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (k==juce::KeyPress::returnKey || k==juce::KeyPress::spaceKey)
        {
            showPopup();
            return true;
        }
        return ComboBox::keyPressed(k);
    }
};

inline void revealRow(juce::Component& row)
{
    if (auto* view=row.findParentComponentOfClass<juce::Viewport>())
    {
        const int height=view->getViewHeight();
        if (height>=row.getHeight())
            view->setViewPosition(0,juce::jlimit(row.getBottom()-height,row.getY(),view->getViewPositionY()));
    }
}
}
