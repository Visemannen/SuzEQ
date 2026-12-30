#include "SpectrumAnalyzer.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <bit>
#include <cstdint>

namespace SuzEQ
{

//==============================================================================
// SpectrumFifo

void SpectrumFifo::copyLatest(float* dest, int channel, int ready) noexcept
{
    int a, n, b, m;
    fifo.prepareToRead(ready, a, n, b, m);
    const int tail = std::min(m, FFT_SIZE);
    const auto* src = buffer.getReadPointer(channel);
    std::copy_n(src + a + n - (FFT_SIZE - tail), FFT_SIZE - tail, dest);
    std::copy_n(src + b + m - tail, tail, dest + FFT_SIZE - tail);
}

void SpectrumAnalyzer::prepare(double sr)
{
    sampleRate = sr;
    rateChanged = true;
}

void SpectrumAnalyzer::clearHistory() noexcept
{
    preEQFifo.discard();
    postEQFifo.discard();
}

void SpectrumAnalyzer::setActive(bool active) noexcept
{
    listening = false;
    clearHistory();
    rateChanged = false;
    listening = active;
}

bool SpectrumAnalyzer::runFFT(SpectrumFifo& fifo, float* dest) noexcept
{
    const int ready = fifo.getNumReady();
    if (ready < FFT_SIZE) return false;

    // Sum channel power so even opposite-polarity stereo remains visible.
    bool hasSignal = false;
    for (int ch = 0; ch < 2; ++ch)
    {
        fifo.copyLatest(fftScratch.data(), ch, ready);
        // Check the *whole overlapping window*, not just the latest block.
        // Only signed zeros can skip the FFT. Preserve FIFO, decay and hold.
        if (std::all_of(fftScratch.begin(),fftScratch.begin()+FFT_SIZE,[](float x)
            { return (std::bit_cast<std::uint32_t>(x) & 0x7fffffffu)==0; }))
            continue;
        hasSignal = true;
        window.multiplyWithWindowingTable(fftScratch.data(), FFT_SIZE);
        std::fill(fftScratch.begin() + FFT_SIZE, fftScratch.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform(fftScratch.data(), true);
        for (int k = 0; k < SPECTRUM_SIZE; ++k)
        {
            const float m = fftScratch[size_t(k)];
            dest[k] += m*m;
        }
    }
    fifo.advance(ready);
    if (!hasSignal) return true; // dest is already zero, frame was consumed
    for (int k = 0; k < SPECTRUM_SIZE; ++k)
    {
        const float scale = (k == 0 || k == FFT_SIZE/2) ? 1.f : 2.f;
        dest[k] = std::sqrt(dest[k]*.5f) * (scale/FFT_SIZE);
    }
    return true;
}

bool SpectrumAnalyzer::processFFTOnUIThread(SpectrumBins& bins,
                                              float decayRate,
                                              int   holdFrames)
{
    if (rateChanged.exchange(false))
    {
        clearHistory();
        bins = {};
        return true;
    }
    // Temporary magnitude arrays
    std::array<float, SPECTRUM_SIZE> preMag, postMag;
    preMag.fill(0.0f);
    postMag.fill(0.0f);

    const bool gotPre  = runFFT(preEQFifo,  preMag.data());
    const bool gotPost = runFFT(postEQFifo, postMag.data());

    if (!gotPre && !gotPost) return false;

    for (int k = 0; k < SPECTRUM_SIZE; ++k)
    {
        // ── Pre-EQ ─────────────────────────────────────────────────────
        if (gotPre)
        {
            const float newMag = preMag[k];

            // Smooth towards new value with asymmetric attack/decay
            // Fast attack, slow decay
            if (newMag > bins.preEQ[k])
                bins.preEQ[k] = newMag;                         // instant attack
            else
                bins.preEQ[k] = bins.preEQ[k] * decayRate + newMag * (1.0f - decayRate); // smooth decay

            // Peak hold
            if (bins.preEQ[k] >= bins.peakPreEQ[k])
            {
                bins.peakPreEQ[k] = bins.preEQ[k];
                bins.holdPreEQ[k] = float(holdFrames);
            }
            else if (bins.holdPreEQ[k] > 0.0f)
            {
                bins.holdPreEQ[k] -= 1.0f;
            }
            else
            {
                bins.peakPreEQ[k] *= decayRate * 0.5f;  // faster peak decay
            }
        }

        // ── Post-EQ ────────────────────────────────────────────────────
        if (gotPost)
        {
            const float newMag = postMag[k];

            if (newMag > bins.postEQ[k])
                bins.postEQ[k] = newMag;
            else
                bins.postEQ[k] = bins.postEQ[k] * decayRate + newMag * (1.0f - decayRate);

            if (bins.postEQ[k] >= bins.peakPostEQ[k])
            {
                bins.peakPostEQ[k] = bins.postEQ[k];
                bins.holdPostEQ[k] = float(holdFrames);
            }
            else if (bins.holdPostEQ[k] > 0.0f)
            {
                bins.holdPostEQ[k] -= 1.0f;
            }
            else
            {
                bins.peakPostEQ[k] *= decayRate * 0.5f;
            }
        }
    }
    return true;
}

//==============================================================================
float SpectrumAnalyzer::binToHz(int bin) const noexcept
{
    return static_cast<float>(bin) * static_cast<float>(sampleRate) / float(FFT_SIZE);
}

} // namespace SuzEQ
