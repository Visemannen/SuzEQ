#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"
#include "SpectrumDisplay.h"
#include "BandNode.h"
#include "BandTools.h"
#include "DisplayCurve.h"
#include "dsp/EQProcessor.h"
#include "ParameterIDs.h"

#include <array>
#include <memory>
#include <optional>

//==============================================================================
// EQGraphComponent
//
// The central EQ graph. Responsibilities:
//   - Draw frequency/gain grid (log scale X, linear dB Y)
//   - Compute and draw the EQ response with extra points near filter centres
//   - Host and position 24 BandNode components
//   - Handle mouse events: click empty area to create band, drag nodes
//   - Overlay the SpectrumDisplay
//   - Run Timer at 60Hz for real-time animation
//
// Coordinate system:
//   X: log frequency 20Hz – 20kHz (left to right)
//   Y: gain -30dB – +30dB (bottom to top, positive at top)
//==============================================================================

class SuzEQAudioProcessor;

class EQGraphComponent : public juce::Component,
                          private juce::Timer,
                          private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit EQGraphComponent(SuzEQAudioProcessor& processor);
    ~EQGraphComponent() override;

    //==========================================================================
    // juce::Component
    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void setBandDetail(bool enabled);
    bool showsBandDetail() const noexcept { return detailEnabled; }
    juce::Rectangle<int> readoutBounds(std::optional<juce::Point<int>> pointer) const;
    void resized() override;
    void finishDrag();
    void beginReference(int band,bool q);
    void clearReference();
    void previewSlot(char id,const juce::ValueTree& sound);
    void hideSlotPreview();
    void showEditHint(juce::String text);
    void mouseDown       (const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;  // adds a new band
    void mouseMove       (const juce::MouseEvent& e) override;
    void mouseExit       (const juce::MouseEvent& e) override;

    //==========================================================================
    // BandNode callbacks (called from BandNode event handlers)
    int bandAt(juce::Point<int> position) const noexcept;
    void bandNodeClicked(int bandIndex);
    void bandNodeDragged(int bandIndex, std::optional<float> newFreq, std::optional<float> newGain);
    void bandNodeQChanged(int bandIndex, float newQ);
    void bandNodeTypeChanged(int bandIndex, int newType);
    void bandNodeEnabled(int bandIndex, bool enabled);

    // Called by BandNode when a drag starts/ends so the timer skips
    // repositioning that node (prevents flicker fighting the active drag).
    struct DragStart { float freq, gain; };
    DragStart notifyDragStarted(int bandIndex);
    void notifyDragEnded(int bandIndex);
    float dbPerPixel() const noexcept { return 2.f*displayMaxGain/float(juce::jmax(1, getHeight())); }

    //==========================================================================
    // Optional callback: fired whenever the active band changes (node click,
    // graph click, etc.).  PluginEditor wires this to BandControlPanel so the
    // bottom strip always tracks the selected node.
    std::function<void(juce::Component&,int)> showTypes;
    std::function<void(int bandIndex)> onActiveBandChanged;

    //==========================================================================
    // Coordinate conversion (public so BandNode can use them)
    float freqToX(float hz)  const noexcept;
    float gainToY(float dB)  const noexcept;
    float xToFreq(float x)   const noexcept;
    float yToGain(float y)   const noexcept;

    //==========================================================================
    // Active band index (-1 = none)
    void toggleTools(int index);
    bool hideTools();
    int laneFor(int index) const noexcept
    {return index<0?0:SuzEQ::BandChannels::get(shownChannels,index);}
    void visibilityChanged() override {if(!isShowing()) hideTools();}
    void enablementChanged() override {if(!isEnabled()) hideTools();}
    int getActiveBand() const noexcept { return activeBand; }
    void setActiveBand(int idx);

    // Spectrum freeze — pauses FFT updates while frozen
    void setSpectrumFrozen(bool f) noexcept;
    bool isSpectrumFrozen()  const noexcept { return spectrumFrozen; }

    // Gain limit — caps how far the user can drag a node (UI only, no DSP effect)
    void  setGainLimit(float limitDb) noexcept { gainLimitDb = limitDb; }
    float getGainLimit()              const noexcept { return gainLimitDb; }

    // Gain scale — triggers animated zoom (UI only, no DSP effect)
    void setNarrowScale(bool narrow) noexcept;

    // Frequency/gain range
    float getMinFreq() const noexcept { return MIN_FREQ; }
    float getMaxFreq() const noexcept { return MAX_FREQ; }
    float getMinGain() const noexcept { return MIN_GAIN; }
    float getMaxGain() const noexcept { return MAX_GAIN; }

private:
    //==========================================================================
    // Display range constants
    static constexpr float MIN_FREQ = 20.0f;
    static constexpr float MAX_FREQ = 20000.0f;
    static constexpr float MIN_GAIN = -30.0f;
    static constexpr float MAX_GAIN = +30.0f;

    //==========================================================================
    // Timer callback: update spectrum, recompute EQ curve, repaint
    void timerCallback() override;

    // APVTS listener: refresh band node positions when params change externally
    void parameterChanged(const juce::String& parameterID, float newValue) override;

    //==========================================================================
    // Drawing
    void drawBackground(juce::Graphics& g);
    void drawGrid(juce::Graphics& g);
    void drawFrequencyLabels(juce::Graphics& g);
    void drawGainLabels(juce::Graphics& g);
    void drawEQCurve(juce::Graphics& g);
    void drawCursorReadout(juce::Graphics& g); // Hz/dB tooltip that follows the cursor

    void recomputeEQCurve();
    void updateReadout();
    void drawBandReadout(juce::Graphics& g);

    // Updates a BandNode's position and params from APVTS values
    float nodeY(int i, int type, float db, float q) const noexcept;
    bool gainInRange(float db) const noexcept;
    void refreshBandNode(int bandIndex);

    // Writes a float parameter to APVTS (on message thread, safe)
    void setParam(const juce::String& paramID, float value);

    //==========================================================================
    SuzEQAudioProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;

    // Band nodes (24 total; only enabled ones are visible)
    std::array<std::unique_ptr<BandNode>, 24> bandNodes;

    // Spectrum overlay
    SpectrumDisplay spectrumDisplay;

    // EQ curve data (updated on timer callback)
    friend struct Band20Checks;
    SuzEQ::BandTools tools;
    unsigned toolEpoch=0,toolEdit=0;
    int toolBand=-1,soloBand=-1,primaryLane=1;
    float startHz=0,sweepHz=0;
    void positionTools();
    void beginSolo();
    void finishSolo(bool commit);
    void drawChannels(juce::Graphics& g);
    SuzEQ::BandChannels::Bits shownChannels=0;
    juce::Path secondTrace;
    bool split=false;
    SuzEQ::DisplayCurve curve;
    friend struct VisualChecks;
    struct Reference
    {
        juce::Path dashes;
        std::vector<float> x;
        std::vector<double> db;
        unsigned epoch=0;
        int band=-1;
        char slot=0;
        bool q=false;
        double wheelUntil=0;
        float left=0,right=0;
        juce::String caption;
    } reference;
    juce::String editHint;
    void cacheReference(const SuzEQ::DisplayCurve&);
    void markQChange();
    void drawReference(juce::Graphics&);
    bool detailEnabled=false;
    int displayedBand=-1;
    std::array<SuzEQ::FilterParams,24> frameBands {};
    std::array<bool,24> frameEnabled {};
    double centreDb=0, detailLow=0, detailHigh=0;
    static constexpr int detailCount=1025;
    int detailIndex=0;
    std::array<double,detailCount> detailDb {};

    int  activeBand          { -1 };
    bool gainDragAllowed { false };
    juce::RangedAudioParameter* frequencyGesture {};
    juce::RangedAudioParameter* gainGesture {};
    int  draggingBandIndex   { -1 };  // -1 = none; set while BandNode drag is live
    int  spectrumTickCounter {  0 };  // used to halve spectrum repaint rate to 30 Hz
    std::atomic<bool> curveNeedsUpdate { true };
    bool lastLegacyDSP { false };
    double lastDisplayRate { 0.0 };

    // Spectrum freeze
    bool spectrumFrozen      { false };

    // Gain limit applied to UI drag and text input (default ±30 dB = full range)
    float gainLimitDb        { 30.0f };

    // Smooth display zoom, 0 = ±12 dB, 1 = ±30 dB.
    float modeTransitionTarget   { 1.0f  };
    float modeTransitionValue    { 1.0f  };
    float displayMaxGain         { 30.0f };  // animated: 12→30, drives Y-axis zoom

    // Cursor readout (set on mouseMove, cleared on mouseExit)
    bool  showCursorReadout  { false };
    float cursorHz           { 0.0f };
    float cursorDb           { 0.0f };

    // Cached APVTS raw param pointers for quick reads in timerCallback
    struct BandParamCache
    {
        std::atomic<float>* freq    { nullptr };
        std::atomic<float>* gain    { nullptr };
        std::atomic<float>* q       { nullptr };
        std::atomic<float>* type    { nullptr };
        std::atomic<float>* slope   { nullptr };
        std::atomic<float>* enabled { nullptr };
    };
    std::array<BandParamCache, 24> bandParams;

    std::atomic<float>* analyzerPreParam  { nullptr };
    std::atomic<float>* analyzerPostParam { nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EQGraphComponent)
};
