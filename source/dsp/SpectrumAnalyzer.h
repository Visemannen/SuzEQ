#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <vector>

//==============================================================================
// SpectrumAnalyzer.h
//
// Real-time FFT spectrum analyzer with pre/post EQ capability.
//
// Architecture:
//   Audio thread  → pushPre() / pushPost()  → SPSC ring buffers
//   UI Timer      → processFFTOnUIThread()                  → SpectrumBins
//   UI paint      → reads SpectrumBins                      → draws spectrum
//
// Lock-free: AbstractFifo for SPSC between audio and UI threads.
// No allocations at runtime: all buffers pre-allocated in prepare().
//==============================================================================

namespace SuzEQ
{

//==============================================================================
// FFT configuration
static constexpr int FFT_ORDER    = 12;               // 2^12 = 4096 point FFT
static constexpr int FFT_SIZE     = 1 << FFT_ORDER;   // 4096
static constexpr int SPECTRUM_SIZE = FFT_SIZE / 2 + 1; // 2049 magnitude bins

//==============================================================================
// SpectrumBins: output data structure written by processFFTOnUIThread()
// and consumed by SpectrumDisplay::paint().
// Accessed only on the UI thread — no synchronisation needed between
// processFFTOnUIThread() and paint() if both run on the message thread.
struct SpectrumBins
{
    // Current smoothed magnitude (linear, not dB) per bin
    std::array<float, SPECTRUM_SIZE> preEQ;
    std::array<float, SPECTRUM_SIZE> postEQ;

    // Peak hold values
    std::array<float, SPECTRUM_SIZE> peakPreEQ;
    std::array<float, SPECTRUM_SIZE> peakPostEQ;

    // Remaining hold frames before decay begins, per bin
    std::array<float, SPECTRUM_SIZE> holdPreEQ;
    std::array<float, SPECTRUM_SIZE> holdPostEQ;

    SpectrumBins()
    {
        preEQ.fill(0.0f);
        postEQ.fill(0.0f);
        peakPreEQ.fill(0.0f);
        peakPostEQ.fill(0.0f);
        holdPreEQ.fill(0.0f);
        holdPostEQ.fill(0.0f);
    }
};

//==============================================================================
// Lock-free single-producer / single-consumer ring buffer for audio samples.
// Audio thread writes; UI timer reads.
class SpectrumFifo
{
public:
    // Publish stereo channels in one operation. Only the producer writes.
    template<typename Sample>
    void push(const Sample* l, const Sample* r, int count) noexcept
    {
        int a, n, b, m;
        fifo.prepareToWrite(count, a, n, b, m);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* src = ch == 0 ? l : r;
            auto* dst = buffer.getWritePointer(ch);
            for (int i = 0; i < n; ++i) dst[a+i] = static_cast<float>(src[i]);
            for (int i = 0; i < m; ++i) dst[b+i] = static_cast<float>(src[n+i]);
        }
        fifo.finishedWrite(n+m);
    }

    // Consumer keeps an overlapping window, discarding any backlog.
    void discard() noexcept { fifo.finishedRead(fifo.getNumReady()); }
    void copyLatest(float* dest, int channel, int ready) noexcept;
    void advance(int ready) noexcept { fifo.finishedRead(ready - FFT_SIZE + 1); }

    // UI thread: how many samples are currently available to read
    int getNumReady() const noexcept { return fifo.getNumReady(); }

private:
    static constexpr int FIFO_SIZE = FFT_SIZE * 4;  // enough for ~4 FFT windows
    juce::AbstractFifo   fifo { FIFO_SIZE };
    juce::AudioBuffer<float> buffer { 2, FIFO_SIZE };
};

//==============================================================================
class SpectrumAnalyzer
{
public:
    SpectrumAnalyzer() = default;

    // Called once before playback (message thread or prepare-to-play thread)
    void prepare(double sampleRate);

    //==========================================================================
    // Called on the UI thread when opening, closing or freezing the graph.
    void setActive(bool active) noexcept;
    void clearHistory() noexcept;
    void pushPre(const float* l, const float* r, int n) noexcept
    {
        if (listening.load(std::memory_order_relaxed)) preEQFifo.push(l, r, n);
    }
    template<typename Sample>
    void pushPost(const Sample* l, const Sample* r, int n) noexcept
    {
        if (listening.load(std::memory_order_relaxed)) postEQFifo.push(l, r, n);
    }

    // UI thread: pull data from FIFOs, run FFT, update SpectrumBins.
    // Call this from a juce::Timer at ~30Hz.
    //
    // decayRate:  fraction of magnitude to keep per frame (e.g. 0.88 at 30Hz)
    // holdFrames: number of frames to hold peak before decaying
    bool processFFTOnUIThread(SpectrumBins& bins,
                              float decayRate  = 0.88f,
                              int   holdFrames = 20);

    double getSampleRate() const noexcept { return sampleRate; }

    // Returns the Hz value at a given bin index
    float binToHz(int bin) const noexcept;

private:
    // Runs FFT on the given FIFO, writes magnitudes into dest[0..SPECTRUM_SIZE-1]
    // Returns true if enough data was available.
    bool runFFT(SpectrumFifo& fifo, float* dest) noexcept;

    juce::dsp::FFT fft { FFT_ORDER };

    juce::dsp::WindowingFunction<float> window {
        size_t(FFT_SIZE),
        juce::dsp::WindowingFunction<float>::blackmanHarris,
        true    // normalise
    };

    SpectrumFifo preEQFifo;
    SpectrumFifo postEQFifo;

    // FFT scratch buffer (UI thread only — allocated once in constructor)
    std::array<float, FFT_SIZE * 2> fftScratch;

    std::atomic<bool> listening { false }, rateChanged { false };
    std::atomic<double> sampleRate { 44100.0 };
};

} // namespace SuzEQ
