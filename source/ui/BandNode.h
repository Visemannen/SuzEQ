#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"

//==============================================================================
// BandNode
//
// Represents a single EQ band as a draggable node on the EQ graph.
//
// Visual: coloured neon circle with glow ring.
// Interaction:
//   - Drag horizontal = frequency
//   - Drag vertical   = gain
//   - Scroll wheel    = Q
//   - Right-click     = filter type popup menu
//   - Double-click    = reset gain to 0 dB
//
// The node does NOT own APVTS attachments — instead it calls back to
// EQGraphComponent which owns the parameter pointers and does the actual
// APVTS writes. This keeps the node lightweight and the parameter logic
// centralised.
//==============================================================================

// Forward declaration
class EQGraphComponent;

class BandNode : public juce::Component, public juce::TooltipClient
{
public:
    //==========================================================================
    struct Params
    {
        float freq    { 1000.0f };
        float gain    { 0.0f   };
        float q       { 0.707f };
        int   type    { 0 };         // ParamIDs::FilterTypeIndex
        int   slope   { 1 };         // ParamIDs::SlopeIndex
        bool  enabled { false };
    };

    //==========================================================================
    // bandIndex: 0-based band number (determines colour)
    BandNode(int bandIndex, EQGraphComponent* graph);
    ~BandNode() override = default;

    //==========================================================================
    // Update display without triggering APVTS write (called from EQGraphComponent
    // when APVTS values change externally, e.g. automation playback)
    void setParamsFromAPVTS(const Params& p);
    void placeAt(float x, float y);
    void cancelDrag() { dragging = false; }

    // Returns current visual params
    const Params& getParams() const noexcept { return params; }

    //==========================================================================
    // Visual state
    void setActive(bool active);    // true when selected
    bool isActive() const noexcept { return active; }

    int getBandIndex() const noexcept { return bandIndex; }

    // Node centre in parent (EQGraphComponent) coordinates
    juce::Point<float> getCentreInGraph() const;

    //==========================================================================
    void paint(juce::Graphics& g) override;
    juce::String getTooltip() override { return tooltipText(); }
    bool hitTest(int x, int y) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void resized() override {}

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e,
                        const juce::MouseWheelDetails& wheel) override;

    // Node diameter in pixels
    static constexpr float NODE_RADIUS = 9.0f;
    static constexpr float NODE_DIAMETER = NODE_RADIUS * 2.0f;

private:
    void showTypeMenu();
    juce::String tooltipText() const;

    //==========================================================================
    int              bandIndex;
    EQGraphComponent* graph;
    Params           params;

    bool active    { false };
    bool dragging  { false };
    juce::Point<int> dragStart;
    juce::Point<int> lastDelta;
    juce::Point<float> anchor;
    float freqAtDragStart { 1000.0f };
    float gainAtDragStart { 0.0f   };

    // Hover animation alpha (0=normal, 1=hovered)
    float hoverAlpha { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BandNode)
};
