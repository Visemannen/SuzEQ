#pragma once

#include "ParameterIDs.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <cmath>

namespace SuzEQ
{

//==============================================================================
// SaturationProcessor
//
// Asymmetric tanh waveshaper with parallel dry/wet blend.
// Runs inside EQProcessor::process() on the double-precision workL[]/workR[]
// buffers — always in the oversampled domain when OS is active.
//
// Thread safety:
//   prepare()        — called from message thread (EQProcessor::prepare)
//   updateFromParams() / processBlock() / isOn() / isPre()
//                    — called exclusively on the audio thread
//==============================================================================

class SaturationProcessor
{
public:
    SaturationProcessor() = default;

    //==========================================================================
    // Call once from EQProcessor::prepare().
    // sr should be the EFFECTIVE (oversampled) sample rate.
    void prepare(juce::AudioProcessorValueTreeState& apvts,
                 double sr,
                 int    maxBlockSize);

    void setEffectiveRate(double sr) noexcept;

    // Reset SmoothedValues so there is no ramp artefact after a transport loop
    // or OS order switch.
    void reset() noexcept;
    void clearDC() noexcept { dcLeft=dcRight=0.0; }

    //==========================================================================
    // Audio thread — read APVTS atomics and update SmoothedValue targets.
    // Call once per processBlock, before processBlock().
    struct Settings { float drive, mix, out, character; bool on, pre; };
    Settings readSettings() const noexcept;
    void applySettings(const Settings&, bool legacy, bool smoothSwitch = false, bool accelerated=false) noexcept;
    void updateFromParams(bool legacy) noexcept { applySettings(readSettings(), legacy); }

    //==========================================================================
    // Audio thread — process numSamples of double-precision stereo in-place.
    // Bypassed after the optional fade-out completes.
    void processBlock(double* L, double* R, int numSamples) noexcept;

    //==========================================================================
    bool isOn()  const noexcept;   // true when saturation is enabled
    bool isPre() const noexcept;   // true = PRE-EQ position, false = POST

private:
    //==========================================================================
    // Per-sample waveshaper kernel.
    // driveLinear : linear gain from driveDb (1.0 = 0 dB, ~15.8 = 24 dB)
    // character   : 0–1, controls positive-half asymmetry
    // outLinear   : linear output trim
    // mix         : 0–1 wet fraction
    inline double processSample(double x,
                                double driveLinear,
                                double character,
                                double outLinear,
                                double mix,
                                double& dc) const noexcept;

    //==========================================================================
    // Cached APVTS atomic pointers (set once in prepare, read on audio thread)
    std::atomic<float>* pOn    { nullptr };
    std::atomic<float>* pDrive { nullptr };
    std::atomic<float>* pMix   { nullptr };
    std::atomic<float>* pOut   { nullptr };
    std::atomic<float>* pChar  { nullptr };
    std::atomic<float>* pPos   { nullptr };

    //==========================================================================
    // SmoothedValues prevent zipper noise when parameters change.
    // All smoothed at ~10 ms ramp at the effective (oversampled) sample rate.
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothDrive;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothMix;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothOut;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> smoothChar;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> engagement;
    bool firstBlock { true }, softSwitch {};
    bool fast=false;

    // Independent integrators for the two wet channels, at the internal rate.
    double dcLeft {}, dcRight {}, dcGain {};
    bool blockDC { true }, enabled {}, preEQ {};
    double sampleRate { 44100.0 };
};

} // namespace SuzEQ
