#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"
#include "dsp/SpectrumAnalyzer.h"

//==============================================================================
// SpectrumDisplay
//
// Non-interactive Component that renders the FFT spectrum overlay.
// Reads from SpectrumBins (UI thread only — no synchronisation needed).
//
// Rendering:
//   - Pre-EQ spectrum: filled gradient (dark teal)
//   - Post-EQ spectrum: filled gradient (bright cyan)
//   - Peak hold lines: 1px white per bin
//
// Coordinate mapping matches EQGraphComponent exactly so the spectrum
// overlays perfectly on the EQ grid.
//==============================================================================

class SpectrumDisplay : public juce::Component
{
public:
    SpectrumDisplay();

    //==========================================================================
    // Called once per frame (from EQGraphComponent::timerCallback) to update
    // the analyzer and refresh the spectrum image.
    void clear() { previousTop = 0; bins = {}; flatLastFrame = false; repaint(); }
    // True only when this update requests a repaint.
    bool updateSpectrum(SuzEQ::SpectrumAnalyzer& analyzer,
                        bool showPre, bool showPost);

    //==========================================================================
    // Set frequency range (must match EQGraphComponent)
    void setFrequencyRange(float minHz, float maxHz);

    // Set gain range (dB, must match EQGraphComponent)
    void setGainRange(float minDb, float maxDb);

    // Spectrum floor in dB below which bins are not drawn
    void setFloorDb(float db)  { floorDb = db; }

    // Opacity: 0=invisible, 1=fully opaque
    void setOpacity(float op)  { opacity = op; }

    //==========================================================================
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    // Both peak overlays use the same logarithmic bin lookup.
    std::array<int,512> peakBins{};
    int mappedCount = 0;
    float mappedRate = 0;
    void mapPeaks(int count, float rate);

    // Maps a magnitude (linear) to a normalised y position [0, 1]
    // 0 = bottom, 1 = top
    float magToNorm(float linearMag) const noexcept;

    // Renders one spectrum path (pre or post)
    juce::Path buildSpectrumPath(const std::array<float, SuzEQ::SPECTRUM_SIZE>& bins,
                                  float sampleRate) const;
    bool belowDisplayFloor() const noexcept;

    //==========================================================================
    SuzEQ::SpectrumBins bins;

    float minFreq { 20.0f };
    float maxFreq { 20000.0f };
    float minDb   { -90.0f };
    float maxDb   { 6.0f };
    float floorDb { -80.0f };
    float opacity { 1.0f };

    bool  showPreEQ  { true };   // mirrors the PRE  toggle button
    bool  showPostEQ { true };   // mirrors the POST toggle button

    double sampleRate { 44100.0 };

    juce::Image spectrumImage;
    // Only skip a redraw once the previous image was already at the floor.
    int previousTop = 0;
    bool flatLastFrame = false;
};
