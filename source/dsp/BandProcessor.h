#pragma once

#include "FilterCoefficients.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cstring>

//==============================================================================
// BandProcessor.h
//
// Per-band DSP engine. Owns:
//   - Biquad state (Direct Form II Transposed, double precision)
//   - First-order state for odd-pole slopes
//   - SmoothedValues for zipper-free parameter changes
//
// Real-time safe: no allocations, no locks in process path.
//==============================================================================

namespace SuzEQ
{

//==============================================================================
// Cached coefficient set for one band.
// Used independently by the audio thread and the graph.
struct BandCoeffCache
{
    // Up to MAX_BIQUAD_SECTIONS second-order sections
    std::array<BiquadCoeffs, MAX_BIQUAD_SECTIONS> biquads;
    int  numBiquads      { 1 };

    // Optional first-order section (needed for odd-pole slopes)
    FirstOrderCoeffs firstOrder;
    bool hasFirstOrder   { false };

    // TiltShelf uses 2 biquad sections internally
    // (already packed into the biquads array, numBiquads = 2)

    void configureCut(const FilterParams& p) noexcept;

    FilterType filterType { FilterType::Bell };
};

//==============================================================================
class BandProcessor
{
public:
    BandProcessor() = default;

    //==========================================================================
    // Called on message thread before playback starts.
    // sampleRampTime controls how long SmoothedValues take to reach target.
    void prepare(double sampleRate, int /*maxBlockSize*/,
                 double smoothingTimeSec = 0.02);

    // Reset internal filter state (clears delay elements).
    // Safe to call at any time — clears only state arrays.
    void reset() noexcept;

    //==========================================================================
    // Set new target parameters on the audio thread.
    // Internally updates SmoothedValue targets; coefficients will be
    // gradually updated over the next samples.
    void setParameters(const FilterParams& p, bool clearDormant = false) noexcept;
    void startSilent(const FilterParams& p, bool clearDormant) noexcept;
    bool matches(const FilterParams& p, bool on) const noexcept;

    //==========================================================================
    // Process one stereo sample pair.
    // - Advances smoothed values by one step
    // - Recomputes coefficients every COEFF_UPDATE_INTERVAL samples if smoothing
    // Returns output samples via out-params.
    void processStereoSample(double inL, double inR,
                             double& outL, double& outR) noexcept;

    // Convenience: process an entire block (pointer-based, double precision)
    void processBlock(double* L, double* R, int numSamples) noexcept;

    //==========================================================================
    bool isEnabled()               const noexcept { return enabled; }
    void setEnabled(bool e)              noexcept { enabled = e; }
    FilterType getFilterType()     const noexcept { return currentParams.type; }

private:
    //==========================================================================
    // Recomputes coefficients from current smoothed parameter values.
    // Called every COEFF_UPDATE_INTERVAL samples during smoothing.
    void recomputeCoefficients() noexcept;

    //==========================================================================
    // Biquad state: [channel][section]
    // DF2-T: y = b0*x + s1; s1 = b1*x - a1*y + s2; s2 = b2*x - a2*y
    struct BiquadState
    {
        double s1 { 0.0 }, s2 { 0.0 };

        inline double process(double x, const BiquadCoeffs& c) noexcept
        {
            double y = c.b0 * x + s1;
            s1 = c.b1 * x - c.a1 * y + s2;
            s2 = c.b2 * x - c.a2 * y;
            // Denormal protection: flush subnormals to zero
            s1 += 1e-30;  s1 -= 1e-30;
            s2 += 1e-30;  s2 -= 1e-30;
            return y;
        }

        void reset() noexcept { s1 = s2 = 0.0; }
    };

    struct FirstOrderState
    {
        double x1 { 0.0 }, y1 { 0.0 };

        inline double process(double x, const FirstOrderCoeffs& c) noexcept
        {
            // Match the phase-3 Release calculation in both channels.
            // /fp:fast can otherwise fuse the two products in different orders.
            const double feed = std::fma(c.b0, x, c.b1 * x1);
            const double y = std::fma(-c.a1, y1, feed);
            x1 = x;
            y1 = y;
            y1 += 1e-30;  y1 -= 1e-30;
            return y;
        }

        void reset() noexcept { x1 = y1 = 0.0; }
    };

    //==========================================================================
    // How often (in samples) to recompute coefficients during smoothing.
    // Every 4 samples gives ~10 kHz update rate — inaudible zipper even at
    // extreme parameter sweeps, while cutting coefficient CPU by 4x.
    static constexpr int COEFF_UPDATE_INTERVAL = 4;

    //==========================================================================
    // State
    std::array<std::array<BiquadState, MAX_BIQUAD_SECTIONS>, 2> biquadState; // [ch][sec]
    std::array<FirstOrderState, 2>                               foState;     // [ch]

    // Live coefficient cache (audio thread only)
    BandCoeffCache liveCoeffs;

    // SmoothedValues for parameter interpolation
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> smoothFreq;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> smoothQ;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear>         smoothGain;

    FilterParams currentParams;
    double       sampleRate   { 44100.0 };
    int          coeffCounter { 0 };
    bool         coefficientsPending { true };
    bool         clearDormantSections {};
    bool         enabled      { false };

    // True when smoothed values are still converging
    bool isSmoothing() const noexcept
    {
        return smoothFreq.isSmoothing() ||
               smoothQ.isSmoothing()   ||
               smoothGain.isSmoothing();
    }
};

// At most two paths per band, including during rapid edits. Outside a
// transition the original block loop runs once, or not at all for bypass.
class SwitchingBand
{
public:
    void prepare(double rate, int blockSize);
    void reset() noexcept;
    void update(const FilterParams&, bool enabled, int revision,
                bool smooth, bool paramsChanged, bool startAtTarget=false) noexcept;
    void setChannel(int channel,bool immediate) noexcept;
    bool active() const noexcept { return fading || paths[from].isEnabled(); }
    void processBlock(double* l, double* r, int count) noexcept;

private:
    void processPair(double*,double*,int) noexcept;
    void processRouted(double*,double*,int) noexcept;
    // Keep L/R histories valid while the selected projection changes.
    double midMix=1,sideMix=1,midTarget=1,sideTarget=1;
    int ramp=0;
    void beginFade() noexcept;
    BandProcessor paths[2];
    FilterParams target;
    bool targetOn {}, clearDormant {}, fading {}, pending {};
    int from {}, position {}, length { 1 };
};

} // namespace SuzEQ
