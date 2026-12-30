#include "SaturationProcessor.h"
#include <cmath>
#include <array>
#include <limits>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace SuzEQ
{
#if defined(__AVX2__)
namespace
{
// tanh(a+b) = (tanh(a)+tanh(b))/(1+tanh(a)*tanh(b)). Choose the nearest
// 1/16 grid point. A ninth-degree Taylor polynomial is evaluated only on
// [-1/32,1/32]. Build outside processing; no lazy initialisation in processBlock.
const std::array<double,321> grid=[] {
    std::array<double,321> table{};
    for(int i=0;i<321;++i)table[i]=std::tanh(i/16.);
    return table;
}();

#if defined(_MSC_VER)
#pragma float_control(precise,on,push)
#endif
inline __m256d shape4(__m256d x,__m256d pos,__m256d neg) noexcept
{
    const auto sign=_mm256_castsi256_pd(_mm256_set1_epi64x(INT64_MIN));
    const auto k=_mm256_blendv_pd(pos,neg,x);
    const auto ax=_mm256_andnot_pd(sign,x);
    const auto z=_mm256_min_pd(_mm256_mul_pd(ax,k),_mm256_set1_pd(20.));
    const auto nearest=_mm256_cvttpd_epi32(_mm256_add_pd(_mm256_mul_pd(z,_mm256_set1_pd(16.)),_mm256_set1_pd(.5)));
    // Bound the gather even if conversion returns INT_MIN for an invalid input.
    const auto idx=_mm_min_epu32(nearest,_mm_set1_epi32(320));
    const auto a=_mm256_i32gather_pd(grid.data(),idx,8);
    const auto t=_mm256_sub_pd(z,_mm256_mul_pd(_mm256_cvtepi32_pd(idx),_mm256_set1_pd(1./16)));
    const auto u=_mm256_mul_pd(t,t);
    auto p=_mm256_fmadd_pd(u,_mm256_set1_pd(62./2835),_mm256_set1_pd(-17./315));
    p=_mm256_fmadd_pd(u,p,_mm256_set1_pd(2./15));
    p=_mm256_fmadd_pd(u,p,_mm256_set1_pd(-1./3));
    const auto b=_mm256_fmadd_pd(_mm256_mul_pd(t,u),p,t);
    const auto ratio=_mm256_div_pd(_mm256_add_pd(a,b),_mm256_fmadd_pd(a,b,_mm256_set1_pd(1.)));
    const auto y=_mm256_div_pd(_mm256_or_pd(_mm256_and_pd(x,sign),ratio),k);
    // Keep invalid inputs visible to the existing numerical protection.
    return _mm256_blendv_pd(x,y,_mm256_cmp_pd(ax,_mm256_set1_pd(std::numeric_limits<double>::max()),_CMP_LE_OQ));
}

// Use the same rounding for full vectors and tails. In particular, do not
// let /fp:fast reassociate the DC recurrence differently in an unrolled loop.
void steady(double* L,double* R,int numSamples,double drive,double chr,double out,double mix,
            bool blockDC,double dcGain,double& dcLeft,double& dcRight) noexcept
{
    auto pos=_mm256_set1_pd(drive*(1.+chr*.5)),neg=_mm256_set1_pd(drive);
    // Only the memoryless shaper is parallel in time. Keep the two
    // recursive DC histories sample-ordered, including release to zero.
    auto process=[&](double* data,double& dc)
    {
        auto group=[&](__m256d x,int count)
        {
            auto y=shape4(x,pos,neg);
            if (blockDC && (chr>0 || dc!=0))
            {
                double v[4];
                _mm256_storeu_pd(v,y);
                for(int j=0;j<count;++j)
                {
                    auto& wet=v[j];
                    const double delta=dcGain*((chr>0 ? wet : 0.)-dc);
                    wet-=dc+delta;
                    dc+=2*delta;
                }
                y=_mm256_loadu_pd(v);
            }
            const auto scaled=_mm256_mul_pd(y,_mm256_set1_pd(out));
            return _mm256_fmadd_pd(x,_mm256_set1_pd(1.-mix),_mm256_mul_pd(scaled,_mm256_set1_pd(mix)));
        };
        int i=0;
        for(;i<=numSamples-4;i+=4)
            _mm256_storeu_pd(data+i,group(_mm256_loadu_pd(data+i),4));
        if(i<numSamples)
        {
            const auto mask=_mm256_cmpgt_epi64(_mm256_set1_epi64x(numSamples-i),_mm256_setr_epi64x(0,1,2,3));
            const auto x=_mm256_maskload_pd(data+i,mask);
            _mm256_maskstore_pd(data+i,mask,group(x,numSamples-i));
        }
    };
    process(L,dcLeft);
    process(R,dcRight);
}
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
}
#endif

//==============================================================================
void SaturationProcessor::prepare(juce::AudioProcessorValueTreeState& apvts,
                                   double sr,
                                   int /*maxBlockSize*/)
{
    // Cache atomic pointers once (safe on message thread, read-only on audio thread)
    pOn    = apvts.getRawParameterValue(ParamIDs::Saturation::ON);
    pDrive = apvts.getRawParameterValue(ParamIDs::Saturation::DRIVE);
    pMix   = apvts.getRawParameterValue(ParamIDs::Saturation::MIX);
    pOut   = apvts.getRawParameterValue(ParamIDs::Saturation::OUT);
    pChar  = apvts.getRawParameterValue(ParamIDs::Saturation::CHAR);
    pPos   = apvts.getRawParameterValue(ParamIDs::Saturation::POS);

    setEffectiveRate(sr);
    enabled = pOn->load() >= .5f;
    preEQ = pPos->load() >= .5f;
}

void SaturationProcessor::setEffectiveRate(double sr) noexcept
{
    sampleRate = sr;
    constexpr double cornerHz = 2.0;
    const double g = std::tan(juce::MathConstants<double>::pi * cornerHz / sr);
    dcGain = g / (1.0 + g);
    dcLeft = dcRight = 0.0;
    // ~10 ms ramp at the effective sample rate (host SR * OS factor)
    const double rampSec = 0.01;
    smoothDrive.reset(sr, rampSec);
    smoothMix  .reset(sr, rampSec);
    smoothOut  .reset(sr, rampSec);
    smoothChar .reset(sr, rampSec);
    engagement.reset(sr, rampSec);
    firstBlock = true;

    // Snap to current values so the very first block has no ramp artefact
    if (pDrive)
        smoothDrive.setCurrentAndTargetValue(
            juce::Decibels::decibelsToGain(
                static_cast<double>(pDrive->load(std::memory_order_relaxed))));
    if (pMix)
        smoothMix.setCurrentAndTargetValue(
            static_cast<double>(pMix->load(std::memory_order_relaxed)));
    if (pOut)
        smoothOut.setCurrentAndTargetValue(
            juce::Decibels::decibelsToGain(
                static_cast<double>(pOut->load(std::memory_order_relaxed))));
    if (pChar)
        smoothChar.setCurrentAndTargetValue(
            static_cast<double>(pChar->load(std::memory_order_relaxed)));
}

//==============================================================================
void SaturationProcessor::reset() noexcept
{
    // Skip smoothers to their current target so post-reset has no ramp.
    dcLeft = dcRight = 0.0;
    const int bigN = static_cast<int>(sampleRate);
    smoothDrive.skip(bigN);
    smoothMix  .skip(bigN);
    smoothOut  .skip(bigN);
    smoothChar .skip(bigN);
    firstBlock = true;
    engagement.skip(bigN);
}

//==============================================================================
SaturationProcessor::Settings SaturationProcessor::readSettings() const noexcept
{
    return {pDrive->load(std::memory_order_relaxed), pMix->load(std::memory_order_relaxed),
            pOut->load(std::memory_order_relaxed), pChar->load(std::memory_order_relaxed),
            pOn->load(std::memory_order_relaxed) >= .5f, pPos->load(std::memory_order_relaxed) >= .5f};
}

void SaturationProcessor::applySettings(const Settings& values, bool legacy, bool smoothSwitch, bool accelerated) noexcept
{
    fast=accelerated;
    enabled = values.on;
    const double target = enabled ? 1.0 : 0.0;
    if (firstBlock || !smoothSwitch || !softSwitch)
        engagement.setCurrentAndTargetValue(target);
    else
        engagement.setTargetValue(target);
    softSwitch = smoothSwitch;
    firstBlock = false;
    // Fade out in the original position even if a snapshot also changes PRE.
    if (enabled || !engagement.isSmoothing())
        preEQ = values.pre;
    blockDC = !legacy;
    if (legacy) dcLeft = dcRight = 0.0;
    smoothDrive.setTargetValue(juce::Decibels::decibelsToGain(double(values.drive)));
    smoothMix.setTargetValue(values.mix);
    smoothOut.setTargetValue(juce::Decibels::decibelsToGain(double(values.out)));
    smoothChar.setTargetValue(values.character);
}

bool SaturationProcessor::isOn() const noexcept { return enabled; }
bool SaturationProcessor::isPre() const noexcept { return preEQ; }

//==============================================================================
inline double SaturationProcessor::processSample(double x,
                                                   double driveLinear,
                                                   double character,
                                                   double outLinear,
                                                   double mix,
                                                   double& dc) const noexcept
{
    // Asymmetric tanh waveshaper.
    //
    // Positive half: scaled by (1 + character*0.5) → extra harmonic drive on
    //   the upward swing. Dividing by the same factor preserves small-signal
    //   gain = 1.0 (d/dx[tanh(k*x)/k] at x=0 = 1).
    //
    // Negative half: standard tanh, same unity small-signal gain guarantee.
    //
    // This asymmetry introduces even harmonics (2nd, 4th …) — the signature
    // of tube and transformer saturation — and can shift the signal's mean.
    double shaped;
    if (x >= 0.0)
    {
        const double k = driveLinear * (1.0 + character * 0.5);
        shaped = std::tanh(x * k) / k;
    }
    else
    {
        shaped = std::tanh(x * driveLinear) / driveLinear;
    }

    // Subtract a one-pole trapezoidal low-pass from the wet signal only.
    // With Char at zero, release any previous correction smoothly to silence.
    // Never filter the symmetric shaper in steady state or any v1 state.
    if (blockDC)
    {
        const double input = character > 0.0 ? shaped : 0.0;
        const double delta = dcGain * (input - dc);
        shaped -= dc + delta;
        dc += 2.0 * delta;
    }

    // Output trim + parallel dry/wet blend
    return x * (1.0 - mix) + (shaped * outLinear) * mix;
}

//==============================================================================
void SaturationProcessor::processBlock(double* L, double* R, int numSamples) noexcept
{
    if (!enabled && !engagement.isSmoothing())
    {
        dcLeft = dcRight = 0.0;
        return;
    }

#if defined(__AVX2__)
    if (fast && enabled)
    {
        // Switch kernels at the same sample, independent of host splits.
        while (engagement.isSmoothing() || smoothDrive.isSmoothing() || smoothMix.isSmoothing()
               || smoothOut.isSmoothing() || smoothChar.isSmoothing())
        {
            if (!numSamples) return;
            const double drive=smoothDrive.getNextValue(),chr=smoothChar.getNextValue();
            const double out=smoothOut.getNextValue();
            double mix=smoothMix.getNextValue();
            if (engagement.isSmoothing())
            {
                const double u=engagement.getNextValue();
                mix*=u*u*(3.-2.*u);
            }
            *L=processSample(*L,drive,chr,out,mix,dcLeft);
            *R=processSample(*R,drive,chr,out,mix,dcRight);
            ++L; ++R; --numSamples;
        }
        const double drive=smoothDrive.getTargetValue(),chr=smoothChar.getTargetValue();
        const double out=smoothOut.getTargetValue(),mix=smoothMix.getTargetValue();
        steady(L,R,numSamples,drive,chr,out,mix,blockDC,dcGain,dcLeft,dcRight);
        return;
    }
#endif
    for (int n = 0; n < numSamples; ++n)
    {
        if (!enabled && !engagement.isSmoothing())
            break;
        const double drive = smoothDrive.getNextValue();
        double mix = smoothMix.getNextValue();
        if (engagement.isSmoothing())
        {
            const double u = engagement.getNextValue();
            mix *= u * u * (3.0 - 2.0 * u);
        }
        const double out   = smoothOut  .getNextValue();
        const double chr   = smoothChar .getNextValue();

        L[n] = processSample(L[n], drive, chr, out, mix, dcLeft);
        R[n] = processSample(R[n], drive, chr, out, mix, dcRight);
    }
    if (!enabled && !engagement.isSmoothing())
        dcLeft = dcRight = 0.0;
}

} // namespace SuzEQ
