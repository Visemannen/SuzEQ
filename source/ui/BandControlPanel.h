#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"
#include "KeyboardNavigation.h"
#include "ParameterIDs.h"

//==============================================================================
// BandControlPanel
//
// Bottom strip showing controls for the currently selected EQ band:
//   - Band selector (numbered buttons 1–24)
//   - Filter type buttons
//   - Frequency label + editable field
//   - Gain label + editable field
//   - Q label + editable field
//   - Slope selector (for cuts)
//   - Enable/Bypass toggle
//
// Updates reflect changes from both user interaction and APVTS automation.
//==============================================================================

class SuzEQAudioProcessor;

class BandControlPanel : public juce::Component,
                          private juce::Timer
{
public:
    static constexpr int rowHeight=27, rowPitch=31, topOffset=29;
    static constexpr int typeWidth=69, typePitch=typeWidth+3;
    static constexpr int controlsLeft=71+4*typePitch+5, rightReserve=204;
    explicit BandControlPanel(SuzEQAudioProcessor& processor);
    ~BandControlPanel() override;

    //==========================================================================
    std::function<void(int)> onBandTools;
    std::function<void(int)> onBandChosen;
    std::function<void(int,bool)> onKnobGesture;
    void setSelectedBand(int bandIndex);
    int  getSelectedBand() const noexcept { return selectedBand; }

    // Gain limit — caps typed gain entry (UI only, mirrors EQGraphComponent)
    void setGainLimit(float limitDb);
    void lookAndFeelChanged() override;

    //==========================================================================
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    friend class HelpOverlay;
    friend struct VisualChecks;
    //==========================================================================
    void timerCallback() override;

    void refreshFromAPVTS();
    void setParam(const juce::String& paramID, float value);

    std::array<std::atomic<float>*, ParamIDs::NUM_BANDS> enabledParams {};
    unsigned lastMask {};
    int lastSelection { -1 };
    std::array<float, 5> lastValues {};

    //==========================================================================
    // Filter type button labels
    static const juce::StringArray TYPE_NAMES;

    //==========================================================================
    SuzEQAudioProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;

    int   selectedBand    { 0 };
    bool  updatingFromAPVTS { false }; // prevent feedback loop
    float gainLimitDb     { 30.0f };   // max absolute gain for typed entry

    // ── Band selector strip ───────────────────────────────────────────────────
    std::array<juce::TextButton, ParamIDs::NUM_BANDS> bandButtons;

    // ── Type selector buttons ─────────────────────────────────────────────────
    std::array<juce::TextButton, 8> typeButtons;

    // ── Parameter display / edit labels ──────────────────────────────────────
    struct ValueField final : juce::Label
    {
        void paint(juce::Graphics&) override;
        void focusGained(FocusChangeType cause) override { Label::focusGained(cause); repaint(); }
        void focusLost(FocusChangeType cause) override { Label::focusLost(cause); repaint(); }
        bool keyPressed(const juce::KeyPress& key) override
        {
            if (isEditable() && isEnabled() && !isBeingEdited() && key==juce::KeyPress::returnKey)
            {
                showEditor();
                return true;
            }
            return Label::keyPressed(key);
        }
    };
    juce::Label freqLabel, gainLabel, qLabel;
    ValueField freqValue, gainValue, qValue;
    juce::Label slopeLabel;
    SuzEQ::PanelCombo slopeCombo;
    friend class SuzEQAudioProcessorEditor;

    std::array<juce::Slider,3> knobs;
    struct Drag
    {
        juce::RangedAudioParameter* target {};
        int band = -1;
        void end();
    };
    std::array<Drag,3> drags;
    void bindKnob(int index, const char* suffix);

    juce::TextButton enableButton { "ON" };

    // Cached APVTS pointers for selected band
    std::atomic<float>* pFreq    { nullptr };
    std::atomic<float>* pGain    { nullptr };
    std::atomic<float>* pQ       { nullptr };
    std::atomic<float>* pType    { nullptr };
    std::atomic<float>* pSlope   { nullptr };
    std::atomic<float>* pEnabled { nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BandControlPanel)
};
