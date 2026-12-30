#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"
#include "ParameterIDs.h"
#include <cmath>

class SuzEQAudioProcessor;

//==============================================================================
// SaturationPanel
//
// Side panel shown by the Saturation label.
// Owns four rotary knobs (Drive, Mix, Out, Char) and a PRE/POST toggle.
// Caches a static example on the message thread. No audio tap.
//
// Lifecycle:
//   1. Created lazily on first SAT button press.
//   2. Added as a child of PluginEditor via addChildComponent() (not visible).
//   3. Fade in place so a resize always owns the panel geometry.
//   4. Fully destroyed when the editor is torn down.
//
// Thread safety: all methods called on the message thread only.
//==============================================================================

class SaturationPanel : public juce::Component,
                         private juce::Timer
{
public:
    explicit SaturationPanel(SuzEQAudioProcessor& processor);
    ~SaturationPanel() override;

    //==========================================================================
    // Call before startShow() to set where the panel should appear at full opacity.
    juce::Rectangle<int> targetBounds;

    void startShow();
    void startHide();
    void refreshExample();

    //==========================================================================
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    friend class HelpOverlay;
    //==========================================================================
    void timerCallback() override;

    friend struct SaturationControlChecks;
    juce::Rectangle<int> previewBounds() const;
    void drawCurvePreview(juce::Graphics& g) const;
    std::array<float,5> shown{-1,0,0,0,0};
    juce::Rectangle<int> lastArea;
    juce::Path dryExample, mixedExample;
    juce::Point<float> positive, negative;
    juce::String exampleLevel;
    double positiveDb=-12, dryScale=0;
    std::atomic<float>* power=nullptr;
    void updatePosButtonText();

    //==========================================================================
    juce::AudioProcessorValueTreeState& apvts;

    // ── Controls ──────────────────────────────────────────────────────────────
    juce::Slider     driveSlider, mixSlider, outSlider, charSlider;
    juce::Label      driveLabel,  mixLabel,  outLabel,  charLabel;
    juce::TextButton posButton;   // PRE / POST toggle

    // ── APVTS Attachments ─────────────────────────────────────────────────────
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> driveAttach, mixAttach, outAttach, charAttach;
    std::unique_ptr<ButtonAttachment> posAttach;

    // ── Animation state ───────────────────────────────────────────────────────
    float animAlpha   { 0.0f };
    bool  animFadeIn  { true };
    bool  animDone    { false };

    static constexpr float ANIM_STEP = 0.13f;  // ~130 ms to full opacity at 60 Hz

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SaturationPanel)
};
