#pragma once
#include "ChangeCapture.h"
#include <bit>
#include <array>

namespace SuzEQ
{
// Temporary, never saved. One UI requester. Audio owns history and fades.
class MatchLevel
{
public:
    using Word=std::uint64_t;
    static_assert(std::atomic<Word>::is_always_lock_free);
    enum Mode : unsigned { off, measuring, processed, input };
    ChangeCapture capture;
    unsigned revision() const noexcept { return epoch.load(); }
    void invalidate() noexcept { ++epoch; }
    void stop() noexcept { command.store(0); }
    void select(unsigned token,Mode mode,double correction=0) noexcept
    {
        // Only attenuate. The top two bits of a positive gain <=1 are free.
        auto db=mode==input ? -std::max(correction,0.) : std::min(correction,0.);
        float gain=juce::Decibels::decibelsToGain(float(db));
        command.store((Word(token)<<32) | (Word(mode)<<30) | std::bit_cast<unsigned>(gain));
    }
    void prepare(double rate,int capacity)
    {
        invalidate();
        scratch.setSize(2,capacity);
        scratch.clear();
        tap.setSize(2,capacity);
        tap.clear();
        dry.reset(rate,.012);
        wet.reset(rate,.012);
        reset();
    }
    void reset() noexcept
    {
        wet.setCurrentAndTargetValue(1);
        dry.setCurrentAndTargetValue(0);
        active=writing=false;
        available=cursor=0;
    }
    bool requested() const noexcept { return active || command.load(std::memory_order_relaxed)!=0; }
    void begin(const juce::AudioBuffer<float>& b,double rate,int delay,bool abort,
               const juce::SmoothedValue<float>& output) noexcept
    {
        writing=false;
        const Word code=command.load();
        if (abort || delay<0 || delay>=historySize)
        {
            if (code && unsigned(code>>32)==revision()) invalidate();
            reset();
            return;
        }
        const auto mode=unsigned(code>>32)==revision()?Mode((code>>30)&3):off;
        if (mode==measuring) writing=capture.beginBlock(b,false,rate);
        if (!active && mode!=input && mode!=processed) return;
        const float gain=std::bit_cast<float>(unsigned(code)&0x3fffffffu);
        if (!active) available=cursor=0;
        active=true;
        const int count=b.getNumSamples();
        // Keep the delayed dry path warm throughout preview. Do not mix
        // missing history into the first block, even at block size one.
        for(int i=0;i<count;++i)
        {
            for(int c=0;c<std::min(b.getNumChannels(),2);++c)
            {
                history[c][cursor]=b.getSample(c,i);
                scratch.setSample(c,i,history[c][(cursor+historySize-delay)%historySize]);
            }
            cursor=(cursor+1)%historySize;
        }
        wait=std::max(0,delay-available);
        available=std::min(historySize,available+count);
        // An Output edit cancels preview, but the delayed input is still
        // audible during the return fade. Follow the same ramp as the wet path.
        dryOutput=output;
        dryOutput.skip(std::min(wait,count));
        dry.setTargetValue(mode==input ? gain : 0.f);
        wet.setTargetValue(mode==input ? 0.f : mode==processed ? gain : 1.f);
    }
    // Record before manual Output. Preserve dry scratch during a new take.
    void record(const juce::AudioBuffer<float>& post,int factor) noexcept
    {
        if(writing)capture.endBlock(post,factor,false);
    }
    void record(const double* l,const double* r,int count,int channels) noexcept
    {
        if(!writing)return;
        for(int i=0;i<count;++i)
        {
            tap.setSample(0,i,float(l[i]));
            if(channels>1)tap.setSample(1,i,float(r[i]));
        }
        juce::AudioBuffer<float> view(tap.getArrayOfWritePointers(),std::min(2,channels),count);
        record(view,1);
    }
    void mix(juce::AudioBuffer<float>& b,float stopLevel) noexcept
    {
        if(!active)return;
        for(int i=wait;i<b.getNumSamples();++i)
        {
            const float a=wet.getNextValue(),d=dry.getNextValue()*dryOutput.getNextValue();
            for(int c=0;c<std::min(2,b.getNumChannels());++c)
            {
                // Never hide a numerical fault or an existing trip from
                // the downstream stereo guard, including during dry audition.
                const float x=b.getSample(c,i);
                if ((std::bit_cast<unsigned>(x)&0x7fffffffu)<=std::bit_cast<unsigned>(stopLevel))
                    b.setSample(c,i,a*x+d*scratch.getSample(c,i));
            }
        }
        active=wet.getCurrentValue()!=1.f || dry.getCurrentValue()!=0.f
            || wet.isSmoothing() || dry.isSmoothing();
    }
private:
    std::atomic<unsigned> epoch {1};
    std::atomic<Word> command {0};
    juce::AudioBuffer<float> scratch,tap;
    static constexpr int historySize=128; // Longest linear-phase round trip is 77 samples.
    std::array<std::array<float,historySize>,2> history{};
    juce::SmoothedValue<float> dry,wet,dryOutput;
    int available=0,cursor=0,wait=0;
    bool active=false,writing=false;
};
}
