#pragma once
#include "BandChannels.h"
#include "BandSolo.h"

#include "BandProcessor.h"
#include "OutputProtection.h"
#include "MatchLevel.h"
#include "SatQueue.h"
#include "SaturationProcessor.h"
#include "SatTransition.h"
#include "SpectrumAnalyzer.h"
#include "ParameterIDs.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

//==============================================================================
// EQProcessor.h
//
// Aggregate DSP engine that owns all 24 BandProcessors.
// Handles:
//   - Real-time safe parameter reading from APVTS atomic<float>*
//   - Change detection to avoid unnecessary coefficient recomputation
//   - Double-precision processing buffer management
//   - Spectrum analyzer data injection (pre and post EQ)
//   - Frequency response computation for UI rendering
//==============================================================================

namespace SuzEQ
{

class EQProcessor : private juce::ValueTree::Listener
{
public:
    explicit EQProcessor(juce::AudioProcessorValueTreeState& apvts);
    ~EQProcessor() override;
    // Single serialized writer. Audio keeps its previous block settings if
    // a recall overlaps its reads. No waiting, retrying or copying trees.
    void beginRecall() noexcept { ++recallSequence; }
    void endRecall() noexcept { ++recallSequence; }
    BandSolo& bandSolo() noexcept {return solo;}
    BandChannels::Bits channels() const noexcept {return placement.load();}
    void setChannels(BandChannels::Bits bits) noexcept { placement.store(bits); match.invalidate(); solo.stop(); }
    void setMonoInput(bool mono) noexcept { monoInput=mono; }
    bool usesLegacyDSP() const noexcept { return dspRevision.load() < 1; }
    double displayGain(float db) const noexcept
    {
        return cleanStart.load() && std::abs(db)<.00001f ? 0.0 : double(db);
    }

    //==========================================================================
    // Called before playback. Pre-allocates work buffers and prepares all bands.
    // Also calls initProcessing() on all oversamplers (one-time allocation).
    void prepare(double sampleRate, int maxBlockSize);

    // Reset all filter states (e.g. after transport loop)
    void reset();

    //==========================================================================
    // Main processing entry point.
    // Called on audio thread — strictly real-time safe.
    // Input: float buffer (any channel count; only L/R channels 0,1 used)
    // Output: same buffer, modified in-place
    void process(juce::AudioBuffer<float>& buffer, bool offline = false, const SatQueue* sat = nullptr,
                 bool stopped = false);
    OutputProtection& outputProtection() noexcept { return protection; }
    MatchLevel& matchLevel() noexcept { return match; }

    //==========================================================================
    // Display the target rate without touching mutable audio-thread state.
    double getDisplayRate() const noexcept
    {
        return analyzer.getSampleRate() * (1 << pendingOrder());
    }

    // UI thread: reads target values directly from the APVTS
    // atomic parameters.
    // This means the curve INSTANTLY reflects the target parameter values the moment
    // a preset is loaded — there is no smoothing lag, no wait for the next audio block.
    // Nodes and curve always read from the same source → always perfectly aligned.
    // Thread-safe: only reads std::atomic<float> values (relaxed) and local stack.
    void getDisplayFrequencyResponse(const double* frequencies,
                                      double*       magnitudesDb,
                                      int           numPoints) const;

    static void addBandResponse(const FilterParams&, const double*, double*, int, double);
    SpectrumAnalyzer& getSpectrumAnalyzer() noexcept { return analyzer; }

    // Oversampling control
    // Called on the message thread to request an OS order change.
    // The audio thread picks it up at the start of the next processBlock call.
    // order: 0=1x, 1=2x, 2=4x, 3=8x, 4=16x
    void setPendingOversamplingOrder(int order,bool linear) noexcept;
    int pendingLatency() const noexcept
    {
        const auto config=pendingOS.load();
        return getLatencyForOrder(config & 7,(config & linearBit)!=0);
    }
    int pendingOrder() const noexcept { return pendingOS.load() & 7; }
    bool linearPhase() const noexcept { return (pendingOS.load() & linearBit)!=0; }

    // Returns the latency in samples (at the original host sample rate) for
    // the given OS order. Valid before and after prepareToPlay.
    int  getLatencyForOrder(int order,bool linear) const noexcept;

    // Returns the current oversampling factor (1, 2, 4, 8, or 16).
    int  getCurrentOversamplingFactor() const noexcept;

private:
    //==========================================================================
    // Cached raw APVTS parameter pointers (accessed on audio thread, zero cost)
    struct BandParamPtrs
    {
        std::atomic<float>* freq    { nullptr };
        std::atomic<float>* gain    { nullptr };
        std::atomic<float>* q       { nullptr };
        std::atomic<float>* type    { nullptr };
        std::atomic<float>* slope   { nullptr };
        std::atomic<float>* enabled { nullptr };
    };

    // Same padding-free representation for the incoming and last applied bank.
    struct BandValues
    {
        float freq, gain, q;
        int type, slope, enabled;
    };
    static_assert(sizeof(BandValues)==3*sizeof(float)+3*sizeof(int));

    void processChunk(juce::AudioBuffer<float>& buffer, SatCursor& cursor, bool offline);
    void processChain(SatCursor& cursor,int samples,int factor);
    std::atomic<BandChannels::Bits> placement {0};
    BandChannels::Bits appliedChannels=0;
    bool monoInput=false;
    BandSolo solo;
    OutputProtection protection;
    MatchLevel match;
    int currentLatency=0;
    void cacheParamPointers();
    std::atomic<unsigned> recallSequence { 0 };
    void updateBands(const std::array<BandValues, 24>&, int revision, bool clean, bool preparing=false);
    std::array<BandValues, 24> readBands() const noexcept;
    void valueTreeRedirected(juce::ValueTree&) override;
    // Unmarked = original, 1 = corrected cuts/DC, 2 = clean reactivation and SAT ramp.
    // 3 = smooth discrete filter changes, including bypass.
    static constexpr int currentRevision = 3;
    bool hasAudio {};
    std::atomic<int> dspRevision { currentRevision };
    std::atomic<bool> directStart { true };
    std::atomic<bool> cleanStart { true };
    bool appliedClean=false, firstOutput=false;
    float preparedGain=0;
    std::atomic<bool> blendRequested { true };
    std::unique_ptr<SatTransition> transition;
    bool blendActive {}, lowCut {}, neutralStart { true };
    int silentStoppedSamples=0;
    int lastRevision { -1 };

    //==========================================================================
    juce::AudioProcessorValueTreeState& apvts;

    std::array<SwitchingBand,   24> bands;
    SaturationProcessor             saturation;
    std::array<BandParamPtrs,   24> paramPtrs;
    std::array<BandValues, 24> lastSnapshot {};
    bool bankApplied = false;

    std::atomic<float>* outputGainParam   { nullptr };
    std::atomic<float>* analyzerPreParam  { nullptr };
    std::atomic<float>* analyzerPostParam { nullptr };

    // SmoothedValue for output gain (on audio thread)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputGainSmoothed;

    // Pre-allocated double-precision working buffers (stereo).
    // Sized to maxBlockSize * 16 to accommodate the maximum 16x OS factor.
    std::vector<double> workL, workR;

    SpectrumAnalyzer analyzer;
    double sampleRate        { 44100.0 };  // host sample rate (used by UI / display)
    double effectiveSampleRate { 44100.0 }; // sampleRate * oversamplingFactor (used by bands)
    int    maxBlockSizeStore { 512 };       // stored for runtime OS switches

    //==========================================================================
    // Oversampling
    // 4 oversamplers: indices 0-3 = 2x / 4x / 8x / 16x (minimum-phase IIR).
    // Index 0 in this array = order 1 (2x), index 1 = order 2 (4x), etc.
    std::unique_ptr<class LinearOversampling> linearOS;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversamplers[4];

    // Publish depth and filter in one word. Consume once per audio block.
    static constexpr int linearBit=8;
    std::atomic<int> pendingOS { 0 };
    bool currentLinear=false;
    int              currentOSOrder { 0 };
};

} // namespace SuzEQ
