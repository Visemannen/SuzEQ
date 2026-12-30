#include "BandProcessor.h"
#include <cstring>
#if defined(_MSC_VER) && defined(__AVX2__)
#include <immintrin.h>
#endif

namespace SuzEQ
{

//==============================================================================
void BandProcessor::prepare(double sr, int /*maxBlockSize*/, double smoothTimeSec)
{
    sampleRate = sr;
    coeffCounter = 0; // Recompute on the first sample, even after an odd-sized block.

    // Initialise smoothed values
    smoothFreq.reset(sr, smoothTimeSec);
    smoothQ.reset(sr, smoothTimeSec);
    smoothGain.reset(sr, smoothTimeSec);

    // Set current (and target) to safe defaults
    smoothFreq.setCurrentAndTargetValue(1000.0);
    smoothQ.setCurrentAndTargetValue(0.707);
    smoothGain.setCurrentAndTargetValue(0.0);

    currentParams.sampleRate = sr;
    currentParams.type       = FilterType::Bell;
    currentParams.freqHz     = 1000.0;
    currentParams.gainDb     = 0.0;
    currentParams.q          = 0.707;
    currentParams.slopeIndex = 1;

    // Initialise coefficients to pass-through
    for (auto& c : liveCoeffs.biquads)
        c = BiquadCoeffs::identity();
    liveCoeffs.firstOrder  = FirstOrderCoeffs::identity();
    liveCoeffs.numBiquads  = 1;
    liveCoeffs.hasFirstOrder = false;

    coefficientsPending = true;
    reset();
}

//==============================================================================
void BandProcessor::reset() noexcept
{
    for (auto& chStates : biquadState)
        for (auto& s : chStates)
            s.reset();

    for (auto& s : foState)
        s.reset();
}

//==============================================================================
void BandProcessor::setParameters(const FilterParams& p, bool clearDormant) noexcept
{
    clearDormantSections = clearDormant;
    // Update type and slope immediately (no smoothing on discrete params)
    if (currentParams.legacyCuts != p.legacyCuts)
    {
        if (p.type == FilterType::LowCut || p.type == FilterType::HighCut)
            reset();
        coeffCounter = 0;
    }
    // A one-pole cut leaves the entire biquad bank idle. Don't replay
    // old delays when automation brings those sections back into the chain.
    if (!p.legacyCuts && p.slopeIndex == 0
        && (p.type == FilterType::LowCut || p.type == FilterType::HighCut)
        && (currentParams.type != p.type || currentParams.slopeIndex != 0))
        for (auto& channel : biquadState)
            for (auto& section : channel)
                section.reset();
    currentParams.legacyCuts = p.legacyCuts;
    currentParams.type       = p.type;
    currentParams.slopeIndex = p.slopeIndex;
    currentParams.sampleRate = sampleRate;

    coefficientsPending = true;

    // Queue continuous parameters for smoothing
    // Clamp before setting to avoid NaN/Inf in smoothed values
    const double safeFreq = std::clamp(p.freqHz, 20.0, sampleRate * 0.5 - 1.0);
    const double safeQ    = std::clamp(p.q, 0.025, 40.0);
    const double safeGain = std::clamp(p.gainDb, -60.0, 60.0);

    smoothFreq.setTargetValue(safeFreq);
    smoothQ.setTargetValue(safeQ);
    smoothGain.setTargetValue(safeGain);
}

//==============================================================================
// Shared by the audio cascade and the target curve. In v1 both odd slopes
// ran one real pole followed by a two-pole section with Q = 1/sqrt(2).
void BandCoeffCache::configureCut(const FilterParams& p) noexcept
{
    const int poles = slopeIndexToPoles(p.slopeIndex);
    hasFirstOrder = (poles % 2) != 0;
    const int designOrder = p.legacyCuts && hasFirstOrder ? 2 : poles;
    numBiquads = designOrder / 2;
    if (hasFirstOrder)
        firstOrder = computeCutFirstOrder(p);
    for (int k = 0; k < numBiquads; ++k)
        biquads[k] = computeCutBiquadSection(p, k, designOrder);
}

void BandProcessor::recomputeCoefficients() noexcept
{
    FilterParams p = currentParams;
    p.freqHz = smoothFreq.getCurrentValue();
    p.q      = smoothQ.getCurrentValue();
    p.gainDb = smoothGain.getCurrentValue();

    const FilterType ft = p.type;
    const int previousCount = liveCoeffs.numBiquads;
    const bool previousFirstOrder = liveCoeffs.hasFirstOrder;

    if (ft == FilterType::TiltShelf)
    {
        auto [lo, hi] = computeTiltShelf(p);
        liveCoeffs.biquads[0] = lo;
        liveCoeffs.biquads[1] = hi;
        liveCoeffs.numBiquads   = 2;
        liveCoeffs.hasFirstOrder = false;
    }
    else if (ft == FilterType::LowCut || ft == FilterType::HighCut)
    {
        liveCoeffs.configureCut(p);
    }
    else
    {
        liveCoeffs.biquads[0]   = computeSingleSectionBiquad(p);
        liveCoeffs.numBiquads   = 1;
        liveCoeffs.hasFirstOrder = false;
    }

    // A dormant section did not see the intervening audio. Only clear newly
    // activated sections, exactly when the cascade actually changes.
    if (clearDormantSections)
    {
        if (liveCoeffs.hasFirstOrder && !previousFirstOrder)
            for (auto& state : foState)
                state.reset();
        for (int i = previousCount; i < liveCoeffs.numBiquads; ++i)
            for (auto& channel : biquadState)
                channel[i].reset();
    }
    liveCoeffs.filterType = ft;
}

//==============================================================================
void BandProcessor::processStereoSample(double inL, double inR,
                                         double& outL, double& outR) noexcept
{
    // Advance smoothed values by one sample
    const bool doUpdate = (coeffCounter == 0);
    smoothFreq.getNextValue();
    smoothQ.getNextValue();
    smoothGain.getNextValue();

    // Keep the four-sample clock running during idle blocks. Cache only
    // after a scheduled update has seen the final values of all three ramps.
    if (doUpdate && coefficientsPending)
    {
        recomputeCoefficients();
        coefficientsPending = isSmoothing();
    }

    coeffCounter = (coeffCounter + 1) % COEFF_UPDATE_INTERVAL;

    // ── Process through filter cascade ────────────────────────────────────
    double L = inL, R = inR;

    // First-order section (if present, runs first)
    if (liveCoeffs.hasFirstOrder)
    {
        L = foState[0].process(L, liveCoeffs.firstOrder);
        R = foState[1].process(R, liveCoeffs.firstOrder);
    }

    // Biquad cascade
    for (int s = 0; s < liveCoeffs.numBiquads; ++s)
    {
        const BiquadCoeffs& c = liveCoeffs.biquads[s];
        L = biquadState[0][s].process(L, c);
        R = biquadState[1][s].process(R, c);
    }

    outL = L;
    outR = R;
}

//==============================================================================
#if defined(_MSC_VER) && defined(__AVX2__) && defined(_M_FP_FAST)
// Match the separate multiply, subtract and add operations in the MSVC
// Release sample loop. Do not contract them into FMA or reorder the sums.
// Only the two independent channels are packed, never consecutive samples.
#pragma float_control(precise, on, push)
static void settledStereo(double* l, double* r, int n, const BiquadCoeffs& c,
                          double& l1, double& r1, double& l2, double& r2) noexcept
{
    const auto b0=_mm_set1_pd(c.b0), b1=_mm_set1_pd(c.b1), b2=_mm_set1_pd(c.b2);
    const auto a1=_mm_set1_pd(c.a1), a2=_mm_set1_pd(c.a2);
    auto s1=_mm_set_pd(r1,l1), s2=_mm_set_pd(r2,l2);
    for(int i=0;i<n;++i)
    {
        const auto x=_mm_set_pd(r[i],l[i]);
        const auto y=_mm_add_pd(_mm_mul_pd(b0,x),s1);
        s1=_mm_add_pd(_mm_sub_pd(_mm_mul_pd(b1,x),_mm_mul_pd(a1,y)),s2);
        s2=_mm_sub_pd(_mm_mul_pd(b2,x),_mm_mul_pd(a2,y));
        _mm_storel_pd(l+i,y);
        _mm_storeh_pd(r+i,y);
    }
    _mm_storel_pd(&l1,s1);
    _mm_storeh_pd(&r1,s1);
    _mm_storel_pd(&l2,s2);
    _mm_storeh_pd(&r2,s2);
}
#pragma float_control(pop)
#endif

void BandProcessor::processBlock(double* L, double* R, int numSamples) noexcept
{
#if defined(_MSC_VER) && defined(__AVX2__) && defined(_M_FP_FAST)
    // A scheduled coefficient update has already observed all three targets.
    // Keep sample order within each section and advance the same clock, so
    // the next automated change still lands on the original sample.
    if (!coefficientsPending)
    {
        coeffCounter = (coeffCounter + numSamples % COEFF_UPDATE_INTERVAL) % COEFF_UPDATE_INTERVAL;
        if (liveCoeffs.hasFirstOrder)
        {
            auto a=foState[0], b=foState[1];
            const auto c=liveCoeffs.firstOrder;
            for (int i=0;i<numSamples;++i)
            {
                L[i]=a.process(L[i],c);
                R[i]=b.process(R[i],c);
            }
            foState[0]=a;
            foState[1]=b;
        }
        for (int s=0;s<liveCoeffs.numBiquads;++s)
        {
            auto& a=biquadState[0][s];
            auto& b=biquadState[1][s];
            settledStereo(L,R,numSamples,liveCoeffs.biquads[s],a.s1,b.s1,a.s2,b.s2);
        }
        return;
    }
#endif
    for (int i = 0; i < numSamples; ++i)
    {
        double oL, oR;
        processStereoSample(L[i], R[i], oL, oR);
        L[i] = oL;
        R[i] = oR;
    }
}

bool BandProcessor::matches(const FilterParams& p, bool on) const noexcept
{
    if (!on || !enabled) return on == enabled;
    if (p.type != currentParams.type) return false;
    if (p.type != FilterType::LowCut && p.type != FilterType::HighCut) return true;
    return p.slopeIndex == currentParams.slopeIndex && p.legacyCuts == currentParams.legacyCuts;
}

void BandProcessor::startSilent(const FilterParams& p, bool clearDormant) noexcept
{
    // This path has zero weight. Never sweep a new topology through the
    // previous filter's frequency or resonance, or reuse its delay elements.
    reset();
    setParameters(p, clearDormant);
    smoothFreq.setCurrentAndTargetValue(smoothFreq.getTargetValue());
    smoothQ.setCurrentAndTargetValue(smoothQ.getTargetValue());
    smoothGain.setCurrentAndTargetValue(smoothGain.getTargetValue());
    coeffCounter = 0;
    // Omit neutral sections only when the filter history is empty.
    if (p.exactFlat && p.gainDb==0 && (p.type==FilterType::Bell ||
        p.type==FilterType::LowShelf || p.type==FilterType::HighShelf || p.type==FilterType::TiltShelf))
    {
        liveCoeffs.hasFirstOrder=false;
        liveCoeffs.numBiquads=0;
        coefficientsPending=false;
    }
}

void SwitchingBand::prepare(double rate, int blockSize)
{
    for (auto& path : paths) path.prepare(rate, blockSize);
    length = std::max(1, int(std::round(rate * .010)));
    from = position = 0;
    fading = pending = false;
}

void SwitchingBand::reset() noexcept
{
    if (fading)
    {
        paths[from].startSilent(target, clearDormant);
        paths[from].setEnabled(targetOn);
        fading = pending = false;
    }
    for (auto& path : paths) path.reset();
}

void SwitchingBand::beginFade() noexcept
{
    auto& next = paths[1-from];
    next.startSilent(target, clearDormant);
    next.setEnabled(targetOn);
    position = 0;
    fading = true;
    pending = false;
}

void SwitchingBand::update(const FilterParams& p, bool enabled, int revision,
                           bool smooth, bool paramsChanged, bool startAtTarget) noexcept
{
    target = p;
    targetOn = enabled;
    clearDormant = revision >= 2;
    auto& current = paths[from];
    if (fading)
    {
        // Reverse in place, keeping both live histories. For a third type
        // retain only the latest request until a path reaches zero weight.
        if (current.matches(p, enabled))
        {
            from = 1-from;
            position = length-position;
        }
        auto& next = paths[1-from];
        pending = !next.matches(p, enabled);
        if (!pending) next.setParameters(p, clearDormant);
    }
    else if (smooth && !current.matches(p, enabled))
        beginFade();
    else
    {
        // Only a freshly prepared path may skip the ramp from factory values.
        if (paramsChanged && startAtTarget) current.startSilent(p, clearDormant);
        else if (paramsChanged) current.setParameters(p, clearDormant);
        if (clearDormant && enabled && !current.isEnabled()) current.reset();
        current.setEnabled(enabled);
    }
}

void SwitchingBand::setChannel(int channel,bool immediate) noexcept
{
    const double m=channel==2?0.:1., s=channel==1?0.:1.;
    if (!immediate && midTarget==m && sideTarget==s) return;
    midTarget=m;
    sideTarget=s;
    ramp=immediate?0:length;
    if (!ramp) {midMix=m; sideMix=s;}
}

void SwitchingBand::processBlock(double* l,double* r,int count) noexcept
{
    if (!ramp && midTarget==1. && sideTarget==1.)
        return processPair(l,r,count);

    processRouted(l,r,count);
}

void SwitchingBand::processRouted(double* l,double* r,int count) noexcept
{
    // Project the change made by this linear filter onto the selected
    // component. SAT stays outside this operation. No second filter bank.
    constexpr int chunk=128;
    double a[chunk],b[chunk];
    while (count>0)
    {
        const int n=std::min(chunk,count);
        std::copy_n(l,n,a);
        std::copy_n(r,n,b);
        processPair(a,b,n);
        int i=0;
        for (;i<n && ramp;++i)
        {
            midMix+=(midTarget-midMix)/ramp;
            sideMix+=(sideTarget-sideMix)/ramp;
            --ramp;
            const double dl=a[i]-l[i],dr=b[i]-r[i];
            const double m=.5*midMix*(dl+dr),s=.5*sideMix*(dl-dr);
            l[i]+=m+s;
            r[i]+=m-s;
        }
        if (midTarget==1. && sideTarget==1.)
        {
            std::copy(a+i,a+n,l+i);
            std::copy(b+i,b+n,r+i);
        }
        else
        {
            const double sign=midTarget==1.?1.:-1.;
            for (;i<n;++i)
            {
                const double change=.5*((a[i]-l[i])+sign*(b[i]-r[i]));
                l[i]+=change;
                r[i]+=sign*change;
            }
        }
        l+=n; r+=n; count-=n;
    }
}

void SwitchingBand::processPair(double* l, double* r, int count) noexcept
{
    while (fading && count > 0)
    {
        auto& a = paths[from];
        auto& b = paths[1-from];
        const int n = std::min(count, length-position);
        const double scale = 1.0 / length;
        for (int i=0; i<n; ++i)
        {
            double al=l[i], ar=r[i], bl=al, br=ar;
            if (a.isEnabled()) a.processStereoSample(al, ar, al, ar);
            if (b.isEnabled()) b.processStereoSample(bl, br, bl, br);
            const double u = (++position)*scale;
            const double w = u*u*(3.0-2.0*u);
            l[i] = al + w*(bl-al);
            r[i] = ar + w*(br-ar);
        }
        l += n;
        r += n;
        count -= n;
        if (position == length)
        {
            from = 1-from;
            fading = false;
            if (pending) beginFade();
        }
    }
    if (count && paths[from].isEnabled())
        paths[from].processBlock(l, r, count);
}

} // namespace SuzEQ
