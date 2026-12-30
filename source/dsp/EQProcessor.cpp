#include "EQProcessor.h"
#include "LinearOversampling.h"
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace SuzEQ
{

// Inspect the exact same sign-stripped IEEE words as the scalar paths.
// No FP comparisons under /fp:fast. A suspect group, including NaN/Inf,
// is always rescanned from its first sample by the original scalar loop.
static int verifiedPrefix(const float* l,const float* r,int count,float limit) noexcept
{
    int i=0;
#if defined(__AVX2__)
    const auto mask=_mm256_set1_epi32(0x7fffffff);
    const auto bound=_mm256_set1_epi32(std::bit_cast<int>(limit));
    for(;i<=count-8;i+=8)
    {
        auto bits=_mm256_castps_si256(_mm256_loadu_ps(l+i));
        if(r) bits=_mm256_max_epi32(_mm256_and_si256(bits,mask),
                          _mm256_and_si256(_mm256_castps_si256(_mm256_loadu_ps(r+i)),mask));
        const auto high=_mm256_cmpgt_epi32(_mm256_and_si256(bits,mask),bound);
        if(_mm256_movemask_epi8(high)) break;
    }
#endif
    return i;
}

int OutputProtection::normalPrefix(const float* l,const float* r,int n) noexcept
{
    return verifiedPrefix(l,r,n,1.f);
}

// Check the IEEE exponent directly. Fast floating-point optimisations may
// otherwise assume NaN and infinity never occur. Isolated invalid inputs are
// repaired locally. Absurd finite magnitudes also trigger the stereo stop.
static int clearInvalidInput(juce::AudioBuffer<float>& buffer) noexcept
{
    int first=buffer.getNumSamples();
    static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float) == 4);
    for (int ch = 0; ch < juce::jmin(2, buffer.getNumChannels()); ++ch)
    {
        auto* samples = buffer.getWritePointer(ch);
        const int checked=verifiedPrefix(samples,nullptr,buffer.getNumSamples(),0x1p40f);
        for (int i = checked; i < buffer.getNumSamples(); ++i)
        {
            const auto bits = std::bit_cast<std::uint32_t>(samples[i]);
            if ((bits & 0x7f800000u) == 0x7f800000u)
                samples[i] = 0.0f;
            else if ((bits & 0x7fffffffu) > std::bit_cast<std::uint32_t>(0x1p40f))
            {
                first=std::min(first,i);
                samples[i]=0.f;
            }
        }
    }
    return first;
}

// Keep a wide numerical margin before narrowing to float, FFT or recursive
// downsampling. This is separate from the much lower final output trip level.
static int checkWork(double* left, double* right, int count) noexcept
{
    constexpr auto ceiling=std::bit_cast<std::uint64_t>(0x1p40);
    constexpr auto mask=0x7fffffffffffffffull;
    int i=0;
#if defined(__AVX2__)
    const auto signMask=_mm256_set1_epi64x(mask);
    const auto bound=_mm256_set1_epi64x(ceiling);
    for (;i<=count-4;i+=4)
    {
        const auto l=_mm256_and_si256(_mm256_castpd_si256(_mm256_loadu_pd(left+i)),signMask);
        const auto r=_mm256_and_si256(_mm256_castpd_si256(_mm256_loadu_pd(right+i)),signMask);
        const auto high=_mm256_or_si256(_mm256_cmpgt_epi64(l,bound),_mm256_cmpgt_epi64(r,bound));
        if(_mm256_movemask_epi8(high)) break;
    }
#endif
    for (;i<count;++i)
        if ((std::bit_cast<std::uint64_t>(left[i])&mask)>ceiling ||
            (std::bit_cast<std::uint64_t>(right[i])&mask)>ceiling)
        {
            std::fill(left+i,left+count,0.);
            std::fill(right+i,right+count,0.);
            return i;
        }
    return count;
}

//==============================================================================
EQProcessor::EQProcessor(juce::AudioProcessorValueTreeState& apvts_)
    : apvts(apvts_)
{
    // The root travels with DAW state, .suzeq presets and both A/B snapshots.
    // Only fresh instances get this marker. An unmarked tree remains v1 on resave.
    apvts.state.setProperty("dspRevision", currentRevision, nullptr);
    apvts.state.setProperty("directStart", 1, nullptr);
    apvts.state.setProperty("cleanStart", 1, nullptr);
    apvts.state.setProperty("satBlend", 1, nullptr);
    apvts.state.addListener(this);
    cacheParamPointers(); // APVTS parameters live for the lifetime of the processor.

    // Pre-create all 4 oversamplers (2x / 4x / 8x / 16x), minimum-phase IIR.
    linearOS=std::make_unique<LinearOversampling>();
    for (int i = 0; i < 4; ++i)
        oversamplers[i] = std::make_unique<juce::dsp::Oversampling<float>>(
            2,                  // numChannels (stereo)
            (size_t)(i + 1),   // numStages: 1=2x, 2=4x, 3=8x, 4=16x
            juce::dsp::Oversampling<float>::FilterType::filterHalfBandPolyphaseIIR);
}

//==============================================================================
EQProcessor::~EQProcessor()
{
    apvts.state.removeListener(this);
}

void EQProcessor::valueTreeRedirected(juce::ValueTree& state)
{
    setChannels(BandChannels::read(state));
    directStart.store(int(state.getProperty("directStart",0))==1);
    cleanStart.store(int(state.getProperty("cleanStart",0))==1 && int(state.getProperty("dspRevision",0))>=3);
    blendRequested.store(int(state.getProperty("satBlend",0))==1);
    dspRevision.store(static_cast<int>(state.getProperty("dspRevision", 0)));
}

void EQProcessor::prepare(double sr, int maxBlockSize)
{
    sampleRate       = sr;
    protection.prepare(sr);
    maxBlockSize = juce::jmax(1, maxBlockSize);
    maxBlockSizeStore = maxBlockSize;
    match.prepare(sr,maxBlockSize);
    solo.prepare(sr,maxBlockSize);

    // Apply any pending OS order immediately (e.g. after state restore).
    const auto config=pendingOS.load(std::memory_order_acquire);
    currentOSOrder=config & 7;
    currentLinear=currentOSOrder!=0 && (config & linearBit)!=0;
    linearOS->prepare(sr,maxBlockSize);
    currentLatency=currentLinear ? LinearOversampling::latency(sr,currentOSOrder) : getLatencyForOrder(currentOSOrder,false);
    const int factor   = (currentOSOrder == 0) ? 1 : (1 << currentOSOrder);
    effectiveSampleRate = sampleRate * factor;

    // Initialise all 4 oversamplers (one-time allocation — safe here on message thread).
    for (int i = 0; i < 4; ++i)
        oversamplers[i]->initProcessing((size_t)maxBlockSize);

    // Pre-allocate work buffers at maximum possible size (16x OS factor).
    workL.assign(size_t(maxBlockSize * 16), 0.0);
    workR.assign(size_t(maxBlockSize * 16), 0.0);
    transition=std::make_unique<SatTransition>(sr);
    silentStoppedSamples=0;
    blendActive=false;
    neutralStart=true;

    // Prepare all bands at the effective (oversampled) sample rate
    for (auto& band : bands)
        band.prepare(effectiveSampleRate, maxBlockSize * factor);

    // Prepare saturation at the same effective rate (runs inside OS domain)
    saturation.prepare(apvts, effectiveSampleRate, maxBlockSize * factor);

    // Prepare output gain smoothing (~20ms ramp at the HOST sample rate)
    outputGainSmoothed.reset(sr, 0.02);
    outputGainSmoothed.setCurrentAndTargetValue(1.0f);
    preparedGain=outputGainParam->load();
    firstOutput=cleanStart.load();

    // Prepare spectrum analyzer (always at the host sample rate)
    analyzer.prepare(sr);

    // Initialise last snapshot to force full update on first block
    for (auto& snap : lastSnapshot)
    {
        snap.freq    = -1.0f;
        snap.gain    = -9999.0f;
        snap.q       = -1.0f;
        snap.type    = -1;
        snap.slope   = -1;
    }

    // Force initial param push to all bands
    hasAudio = false;
    updateBands(readBands(), dspRevision.load(), cleanStart.load(), true);
}

//==============================================================================
void EQProcessor::reset()
{
    solo.clear();
    if (currentLinear) linearOS->reset();
    if (transition) transition->reset();
    for (auto& band : bands)
        band.reset();
    saturation.reset();
}

//==============================================================================
void EQProcessor::cacheParamPointers()
{
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        paramPtrs[i].freq    = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::FREQ));
        paramPtrs[i].gain    = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::GAIN));
        paramPtrs[i].q       = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::Q));
        paramPtrs[i].type    = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::TYPE));
        paramPtrs[i].slope   = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::SLOPE));
        paramPtrs[i].enabled = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED));
    }

    outputGainParam   = apvts.getRawParameterValue(ParamIDs::OUTPUT_GAIN);
    analyzerPreParam  = apvts.getRawParameterValue(ParamIDs::ANALYZER_PRE);
    analyzerPostParam = apvts.getRawParameterValue(ParamIDs::ANALYZER_POST);
}

//==============================================================================
std::array<EQProcessor::BandValues, 24> EQProcessor::readBands() const noexcept
{
    std::array<BandValues, 24> values;
    for (size_t i = 0; i < values.size(); ++i)
    {
        const auto& p = paramPtrs[i];
        values[i] = {p.freq->load(std::memory_order_relaxed), p.gain->load(std::memory_order_relaxed),
                     p.q->load(std::memory_order_relaxed), int(p.type->load(std::memory_order_relaxed)),
                     int(p.slope->load(std::memory_order_relaxed)), p.enabled->load(std::memory_order_relaxed) >= .5f};
    }
    return values;
}

void EQProcessor::updateBands(const std::array<BandValues, 24>& values, int revision, bool clean, bool preparing)
{
    const bool modeChanged = lastRevision != revision || clean!=appliedClean;
    appliedClean=clean;
    // Still read every parameter under the recall sequence check. An exact
    // match skips only the second walk. All filters, fades and tails run.
    // The first accepted block after prepare or an OS switch must always
    // establish neutralStart, lowCut and the startup smoothing behaviour.
    if (!preparing && bankApplied && !modeChanged &&
        std::memcmp(values.data(),lastSnapshot.data(),values.size()*sizeof(BandValues))==0)
        return;
    bankApplied=!preparing;
    const bool smooth = hasAudio && (revision >= 3 || lastRevision >= 3);
    // A project restore or first automation event can still arrive after
    // prepare(). Only snap values that were ready before the first block.
    const bool direct = !preparing && !hasAudio && revision>=3 && directStart.load();
    lastRevision = revision;
    lowCut=false;
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        auto& snap = lastSnapshot[i];
        const auto& [freq, gain, q, type, slope, on] = values[i];
        const bool enabled=on!=0;
        lowCut |= enabled && type==int(FilterType::LowCut);
        // Only bypass the blend for a continuously flat bank since start.
        // A return to zero may still have filter memory or pending smoothing.
        if (!preparing && enabled && (type!=int(FilterType::Bell) || std::abs(gain)>=.005f))
            neutralStart=false;

        // Change detection — only call setParameters when something actually changed
        const bool changed = modeChanged || (freq != snap.freq)   ||
                             (gain != snap.gain)   ||
                             (q    != snap.q)      ||
                             (type != snap.type)   ||
                             (slope != snap.slope);

        const bool startAtTarget = direct && !changed && enabled && snap.enabled;
        if (changed || on != snap.enabled || startAtTarget)
        {
            FilterParams p;
            p.sampleRate = effectiveSampleRate;
            p.freqHz     = static_cast<double>(freq);
            p.gainDb     = clean && std::abs(gain)<.00001f ? 0.0 : double(gain);
            p.q          = static_cast<double>(q);
            p.type       = static_cast<FilterType>(type);
            p.slopeIndex = slope;
            p.legacyCuts = revision < 1;
            p.exactFlat = clean;

            bands[i].update(p, enabled, revision, smooth, changed || startAtTarget, startAtTarget);
            if (transition->moving())
                transition->other[i].update(p, enabled, revision, smooth, changed || startAtTarget, startAtTarget);

            snap.freq  = freq;
            snap.gain  = gain;
            snap.q     = q;
            snap.type  = type;
            snap.slope = slope;
            snap.enabled = enabled;
        }
    }
}

//==============================================================================
void EQProcessor::process(juce::AudioBuffer<float>& buffer, bool offline, const SatQueue* queue, bool stopped)
{
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    if (numSamples == 0 || numChannels == 0)
        return;

    // ── 0. Safe runtime OS order switch ─────────────────────────────────────
    {
        const auto config=pendingOS.load(std::memory_order_acquire);
        const int pending=config & 7;
        const bool linear=pending!=0 && (config & linearBit)!=0;
        if (pending!=currentOSOrder || linear!=currentLinear)
        {
            if (linear) linearOS->reset();
            else if (pending>0) oversamplers[pending-1]->reset();
            currentOSOrder=pending;
            currentLinear=linear;
            // The requester invalidates the old preview. A fresh request
            // made before this block already uses the new reported delay.
            match.reset();
            solo.clear();
            currentLatency=getLatencyForOrder(pending,linear);
            bankApplied=false;
            transition->reset();
            neutralStart=true;
            hasAudio = false;
            const int factor    = (pending == 0) ? 1 : (1 << pending);
            effectiveSampleRate = sampleRate * factor;

            // Reset + re-prepare all band processors at the new effective SR.
            // BandProcessor::prepare() only resets SmoothedValues — no allocation.
            for (auto& band : bands)
                band.reset();
            for (auto& band : bands)
                band.prepare(effectiveSampleRate, maxBlockSizeStore);

            // Re-prepare saturation at the new effective rate
            saturation.setEffectiveRate(effectiveSampleRate);

            // Force full parameter recompute on next update
            for (auto& snap : lastSnapshot)
                snap.freq = -1.0f;
        }
    }

    if (queue && queue->count>0 && match.requested()) match.invalidate();
    const SatQueue* timing=nullptr;
    const auto sequence = recallSequence.load(std::memory_order_acquire);
    if ((sequence & 1u) == 0)
    {
        const auto settings = readBands();
        const auto routes=monoInput || numChannels<2 ? BandChannels::Bits{} : channels();
        const auto sat = saturation.readSettings();
        const auto revision = dspRevision.load();
        const auto clean=cleanStart.load(std::memory_order_relaxed);
        const bool blend = revision>=3 && blendRequested.load();
        const auto gainDb = outputGainParam->load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (sequence == recallSequence.load(std::memory_order_relaxed))
        {
            if (blend!=blendActive) transition->reset();
            blendActive=blend;
            if (!bankApplied || routes!=appliedChannels)
            {
                for(int i=0;i<24;++i)
                {
                    const auto channel=BandChannels::get(routes,i);
                    const bool immediate=!hasAudio || !bands[i].active();
                    bands[i].setChannel(channel,immediate);
                    if (transition->moving()) transition->other[i].setChannel(channel,immediate);
                }
                appliedChannels=routes;
            }
            updateBands(settings, revision,clean);
            saturation.applySettings(sat, revision < 1, revision >= 2,clean);
            if (transition->moving())
                transition->alternate.applySettings(sat,revision<1,revision>=2,clean);
            else if (!sat.on || neutralStart)
                transition->reset();
            if (sat.on) timing=queue;
            const auto target=clean && std::abs(gainDb)<.00001f ? 1.f : juce::Decibels::decibelsToGain(gainDb);
            if (firstOutput && appliedClean && preparedGain==gainDb)
                outputGainSmoothed.setCurrentAndTargetValue(target);
            else
                outputGainSmoothed.setTargetValue(target);
        }
    }

    firstOutput=false;
    // Some hosts run silent callbacks at the old cursor before Play. Don't
    // crossfade from that idle route into the first actual automation point.
    // Never reset EQ, DC or converter histories, or interrupt live monitoring.
    const int span=transition->durationSamples();
    if (!stopped && silentStoppedSamples>=span && blendActive && !transition->moving())
        transition->reset();
    const bool checkSilence=stopped && blendActive && saturation.isOn() &&
                            buffer.getMagnitude(0,numSamples)==0.f;
    if (!checkSilence) silentStoppedSamples=0;
    // Keep the original route during SAT disengagement or snapshot recall.
    SatCursor cursor(timing,saturation.isPre());
    hasAudio = true;
    if (numSamples <= maxBlockSizeStore)
        processChunk(buffer, cursor, offline);

    // Non-owning mono/stereo views use JUCE's inline channel-pointer storage.
    else for (int offset = 0; offset < numSamples;)
    {
        const int length = juce::jmin(maxBlockSizeStore, numSamples - offset);
        juce::AudioBuffer<float> chunk(buffer.getArrayOfWritePointers(),
                                        juce::jmin(2, numChannels), offset, length);
        processChunk(chunk, cursor, offline);
        offset += length;
    }
    if (checkSilence)
        silentStoppedSamples=buffer.getMagnitude(0,numSamples)==0.f && !protection.status().muted()
            ? std::min(span,silentStoppedSamples+std::min(numSamples,span)) : 0;
}

void EQProcessor::processChain(SatCursor& cursor,int samples,int factor)
{
    // Split only the EQ/SAT work. Oversampling, meters, output protection
    // and gain smoothing retain their original block boundaries.
    cursor.run(samples,[&](int start,int count,bool pre)
    {
        auto* l=workL.data()+start*factor;
        auto* r=workR.data()+start*factor;
        if (blendActive && !neutralStart && (saturation.isOn() || transition->moving()))
            transition->run(bands,saturation,pre,lowCut,l,r,count,factor);
        else
            SatTransition::chain(bands,saturation,pre,l,r,count*factor);
    });
}

void EQProcessor::processChunk(juce::AudioBuffer<float>& buffer, SatCursor& cursor, bool offline)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    int firstFault = clearInvalidInput(buffer);
    const bool audition=match.requested();
    const bool listen=solo.running() && solo.begin(buffer,lastSnapshot,appliedChannels,currentLatency,
        offline || audition || firstFault<numSamples || protection.status().muted(),outputGainSmoothed);
    if (audition) [[unlikely]]
        match.begin(buffer,sampleRate,currentLatency,offline || firstFault<numSamples ||
                    protection.status().muted(),outputGainSmoothed);

    // ── 3. Pre-EQ analyzer (always from the original-rate buffer) ───────────
    const float* chL = buffer.getReadPointer(0);
    const float* chR = (numChannels > 1) ? buffer.getReadPointer(1) : buffer.getReadPointer(0);

    if (analyzerPreParam && analyzerPreParam->load(std::memory_order_relaxed) >= 0.5f)
        analyzer.pushPre(chL, chR, numSamples);

    // ── 4. EQ processing ─────────────────────────────────────────────────────
    if (currentOSOrder == 0)
    {
        // ── No oversampling path (unchanged from original) ───────────────────

        for (int n = 0; n < numSamples; ++n)
        {
            workL[size_t(n)] = static_cast<double>(chL[n]);
            workR[size_t(n)] = static_cast<double>(chR[n]);
        }

        processChain(cursor,numSamples,1);

        firstFault = std::min(firstFault,checkWork(workL.data(),workR.data(),numSamples));
        if(audition) [[unlikely]] match.record(workL.data(),workR.data(),numSamples,numChannels);
        // Post-EQ analyzer
        if (analyzerPostParam && analyzerPostParam->load(std::memory_order_relaxed) >= 0.5f)
            analyzer.pushPost(workL.data(), workR.data(), numSamples);

        // Apply output gain + convert back to float
        float* outL = buffer.getWritePointer(0);
        float* outR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

        // Keep the scalar ramp sample-exact. At a fixed gain, narrow each
        // channel to float *before* multiplying, as in the original loop.
        int n=0;
#if defined(__AVX2__)
        if (!outputGainSmoothed.isSmoothing())
        {
            const auto gain=_mm_set1_ps(outputGainSmoothed.getTargetValue());
            for (;n<=numSamples-4;n+=4)
            {
                _mm_storeu_ps(outL+n,_mm_mul_ps(_mm256_cvtpd_ps(_mm256_loadu_pd(workL.data()+n)),gain));
                if (outR)
                    _mm_storeu_ps(outR+n,_mm_mul_ps(_mm256_cvtpd_ps(_mm256_loadu_pd(workR.data()+n)),gain));
            }
        }
#endif
        for (; n < numSamples; ++n)
        {
            const float g = outputGainSmoothed.getNextValue();
            outL[n] = static_cast<float>(workL[size_t(n)]) * g;
            if (outR)
                outR[n] = static_cast<float>(workR[size_t(n)]) * g;
        }
    }
    else
    {
        // ── Oversampling path ────────────────────────────────────────────────
        auto& os = *oversamplers[currentOSOrder - 1];

        // Build input block from the buffer (channels 0 and 1 only)
        const int numProcChannels = juce::jmin(2, numChannels);
        juce::dsp::AudioBlock<float> inputBlock (
            buffer.getArrayOfWritePointers(),
            (size_t)numProcChannels,
            (size_t)numSamples);

        // Upsample: osBlock refers to the oversampler's internal float buffer
        auto osBlock = currentLinear ? linearOS->up(inputBlock,currentOSOrder) : os.processSamplesUp(inputBlock);
        const int osN = (int)osBlock.getNumSamples();

        // Copy oversampled float → double work buffers for biquad processing
        const float* osL = osBlock.getChannelPointer(0);
        const float* osR = (osBlock.getNumChannels() > 1)
                               ? osBlock.getChannelPointer(1) : osL;

        int up=0;
#if defined(__AVX2__)
        for (;up<=osN-4;up+=4)
        {
            _mm256_storeu_pd(workL.data()+up,_mm256_cvtps_pd(_mm_loadu_ps(osL+up)));
            _mm256_storeu_pd(workR.data()+up,_mm256_cvtps_pd(_mm_loadu_ps(osR+up)));
        }
#endif
        for (int n = up; n < osN; ++n)
        {
            workL[size_t(n)] = static_cast<double>(osL[n]);
            workR[size_t(n)] = static_cast<double>(osR[n]);
        }

        processChain(cursor,numSamples,1<<currentOSOrder);

        const auto bad = checkWork(workL.data(),workR.data(),osN);
        firstFault = std::min(firstFault,bad >> currentOSOrder);
        // Copy processed double → float back into the oversampler's internal buffer
        float* osLw = osBlock.getChannelPointer(0);
        float* osRw = (osBlock.getNumChannels() > 1)
                          ? osBlock.getChannelPointer(1) : nullptr;

        int down=0;
#if defined(__AVX2__)
        for (;down<=osN-4;down+=4)
        {
            _mm_storeu_ps(osLw+down,_mm256_cvtpd_ps(_mm256_loadu_pd(workL.data()+down)));
            if(osRw)_mm_storeu_ps(osRw+down,_mm256_cvtpd_ps(_mm256_loadu_pd(workR.data()+down)));
        }
#endif
        for (int n = down; n < osN; ++n)
        {
            osLw[n] = static_cast<float>(workL[size_t(n)]);
            if (osRw)
                osRw[n] = static_cast<float>(workR[size_t(n)]);
        }

        // Downsample back to the original rate → writes into buffer
        juce::dsp::AudioBlock<float> outputBlock (
            buffer.getArrayOfWritePointers(),
            (size_t)numProcChannels,
            (size_t)numSamples);
        if (currentLinear) linearOS->down(outputBlock,currentOSOrder);
        else os.processSamplesDown(outputBlock);
        if(audition) [[unlikely]] match.record(buffer,1<<currentOSOrder);

        // Post-EQ analyzer (from the downsampled output, before output gain)
        const float* postL = buffer.getReadPointer(0);
        const float* postR = (numChannels > 1) ? buffer.getReadPointer(1) : postL;

        if (analyzerPostParam && analyzerPostParam->load(std::memory_order_relaxed) >= 0.5f)
            analyzer.pushPost(postL, postR, numSamples);

        // Apply output gain in-place on the float buffer
        float* outL = buffer.getWritePointer(0);
        float* outR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

        int n=0;
#if defined(__AVX2__)
        if (!outputGainSmoothed.isSmoothing())
        {
            const auto gain=_mm256_set1_ps(outputGainSmoothed.getTargetValue());
            for (;n<=numSamples-8;n+=8)
            {
                _mm256_storeu_ps(outL+n,_mm256_mul_ps(_mm256_loadu_ps(outL+n),gain));
                if (outR) _mm256_storeu_ps(outR+n,_mm256_mul_ps(_mm256_loadu_ps(outR+n),gain));
            }
        }
#endif
        for (; n < numSamples; ++n)
        {
            const float g = outputGainSmoothed.getNextValue();
            outL[n] *= g;
            if (outR)
                outR[n] *= g;
        }
    }

    if(audition) [[unlikely]]
        match.mix(buffer,OutputProtection::stopLevel);
    if(listen) solo.mix(buffer,OutputProtection::stopLevel);
    protection.process(buffer.getWritePointer(0),
                       numChannels>1 ? buffer.getWritePointer(1) : nullptr,
                       numSamples,firstFault,offline);
    if (audition && (firstFault<numSamples || protection.status().muted()))
    {
        match.invalidate();
        match.reset();
    }
    if (firstFault<numSamples)
    {
        reset();
        if (currentOSOrder>0 && !currentLinear) oversamplers[currentOSOrder-1]->reset();
    }
}

//==============================================================================
void EQProcessor::getDisplayFrequencyResponse(const double* frequencies,
                                               double*       magnitudesDb,
                                               int           numPoints) const
{
    for (int k = 0; k < numPoints; ++k)
        magnitudesDb[k] = 0.0;

    const double displayRate = getDisplayRate();
    if (displayRate <= 0.0)
        return;

    const bool legacy = usesLegacyDSP();
    const double twoPiOverFs = juce::MathConstants<double>::twoPi / displayRate;

    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        const auto& ptrs = paramPtrs[i];
        if (!ptrs.enabled) continue;
        if (ptrs.enabled->load(std::memory_order_relaxed) < 0.5f) continue;

        // Read the TARGET parameter values directly from APVTS atomics.
        // These are always current — no waiting for smoothing to converge.
        FilterParams p;
        p.sampleRate = displayRate;
        p.legacyCuts = legacy;
        p.freqHz     = ptrs.freq  ? static_cast<double>(ptrs.freq->load(std::memory_order_relaxed))  : 1000.0;
        p.gainDb     = ptrs.gain  ? displayGain(ptrs.gain->load(std::memory_order_relaxed))  : 0.0;
        p.q          = ptrs.q     ? static_cast<double>(ptrs.q->load(std::memory_order_relaxed))     : 0.707;
        p.type       = ptrs.type  ? static_cast<FilterType>(static_cast<int>(ptrs.type->load(std::memory_order_relaxed)))  : FilterType::Bell;
        p.slopeIndex = ptrs.slope ? static_cast<int>(ptrs.slope->load(std::memory_order_relaxed)) : 1;

        addBandResponse(p, frequencies, magnitudesDb, numPoints, twoPiOverFs);
    }
}

void EQProcessor::addBandResponse(const FilterParams& p, const double* frequencies,
                                  double* magnitudesDb, int numPoints, double twoPiOverFs)
{
    // Compute coefficients fresh — mirrors BandProcessor::recomputeCoefficients()
    // but uses target values instead of SmoothedValue::getCurrentValue().
    BandCoeffCache display;

    if (p.type == FilterType::TiltShelf)
    {
        auto [lo, hi] = computeTiltShelf(p);
        display.biquads[0]    = lo;
        display.biquads[1]    = hi;
        display.numBiquads    = 2;
        display.hasFirstOrder = false;
    }
    else if (p.type == FilterType::LowCut || p.type == FilterType::HighCut)
    {
        display.configureCut(p);
    }
    else
    {
        display.biquads[0]    = computeSingleSectionBiquad(p);
        display.numBiquads    = 1;
        display.hasFirstOrder = false;
    }

    // Accumulate this band's response into the output array
    for (int k = 0; k < numPoints; ++k)
    {
        const double w = frequencies[k] * twoPiOverFs;

        double mag = 1.0;
        if (display.hasFirstOrder)
            mag *= display.firstOrder.magnitudeAt(w);
        for (int s = 0; s < display.numBiquads; ++s)
            mag *= display.biquads[s].magnitudeAt(w);

        magnitudesDb[k] += juce::Decibels::gainToDecibels(mag, -200.0);
    }
}

//==============================================================================
void EQProcessor::setPendingOversamplingOrder(int order,bool linear) noexcept
{
    pendingOS.store(juce::jlimit(0,4,order) | (linear ? linearBit : 0), std::memory_order_release);
}

int EQProcessor::getLatencyForOrder(int order,bool linear) const noexcept
{
    if (order <= 0 || order > 4) return 0;
    if (linear) return LinearOversampling::latency(analyzer.getSampleRate(),order);
    // getLatencySamples() returns the latency at the ORIGINAL sample rate —
    // this is what hosts need for delay compensation.
    return (int)std::round(oversamplers[order - 1]->getLatencyInSamples());
}

int EQProcessor::getCurrentOversamplingFactor() const noexcept
{
    return (currentOSOrder == 0) ? 1 : (1 << currentOSOrder);
}

} // namespace SuzEQ
