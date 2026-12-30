#pragma once
#include "BandChannels.h"
#include "FilterCoefficients.h"
#include <bit>
#include <vector>

namespace SuzEQ
{
// A temporary, host-rate input monitor. Normal EQ, converters and protection
// keep running so a preview can never contaminate the offline filter history.
class BandSolo
{
public:
    using Command=std::uint64_t;
    void start(int band,float hz) noexcept
    {
        if(band>=0 && band<24)
            command.store((Command(band+1)<<32)|std::bit_cast<unsigned>(hz));
    }
    void stop() noexcept {command.store(0);}
    int selected() const noexcept {return int(command.load()>>32)-1;}
    void prepare(double sr,int n)
    {
        rate=sr;
        samples.resize(size_t(n));
        blend.reset(sr,.005);
        clear();
    }
    void clear() noexcept
    {
        stop();
        resetPath();
    }
    // Audio thread only.
    bool running() const noexcept {return active>=0 || command.load(std::memory_order_relaxed)!=0;}
    template<class Bank,class Gain>
    bool begin(const juce::AudioBuffer<float>& input,const Bank& bank,BandChannels::Bits map,
               int latency,bool unsafe,Gain gain) noexcept
    {
        if(unsafe || latency<0 || latency>=int(history.size())) {clear();return false;}
        const auto cmd=command.load();
        const int index=int(cmd>>32)-1;
        if(index<0 && active<0)return false;
        if(index>=0 && !bank[size_t(index)].enabled){clear();return false;}
        if(index>=0 && index!=active)
        {
            resetPath();
            active=index;
            currentHz=std::bit_cast<float>(unsigned(cmd));
        }
        const auto& b=bank[size_t(active)];
        const double target=index>=0?std::bit_cast<float>(unsigned(cmd)):currentHz;
        const double k=1./juce::jlimit(.25,40.,double(b.q));
        const auto type=static_cast<FilterType>(b.type);
        const bool low=type==FilterType::LowCut || type==FilterType::LowShelf;
        const bool high=type==FilterType::HighCut || type==FilterType::HighShelf;
        const double damping=low||high?std::sqrt(2.):k;
        const int lane=BandChannels::get(map,active);
        const auto* l=input.getReadPointer(0);
        const auto* r=input.getNumChannels()>1?input.getReadPointer(1):l;
        blend.setTargetValue(index>=0?1.f:0.f);
        const int length=input.getNumSamples();
        const double delta=(target-currentHz)/length;
        for(int i=0;i<length;++i)
        {
            if(i==0 || (delta!=0 && i%16==0))
            {
                const double hz=std::clamp(currentHz+delta*std::min(length,i+16),10.,rate*.48);
                g=std::tan(juce::MathConstants<double>::pi*hz/rate);
                norm=1./(1.+g*(g+damping));
            }
            // TPT state-variable filter, unity peak band-pass. Cuts listen
            // to the removed side of the boundary. Monitor M or S in both ears.
            auto filter=[&](State& z,double x)
            {
                const double bp=(z.a+g*(x-z.b))*norm;
                const double lp=z.b+g*bp;
                z.a=2*bp-z.a;
                z.b=2*lp-z.b;
                return low?lp:high?x-damping*bp-lp:damping*bp;
            };
            const double x=l[i],y=r[i];
            const double a=filter(left,lane==1?.5*(x+y):lane==2?.5*(x-y):x);
            const double b2=lane==0?filter(right,y):a;
            history[head]={float(a),float(b2)};
            const auto v=history[(head+history.size()-size_t(latency))%history.size()];
            head=(head+1)%history.size();
            const auto output=gain.getNextValue();
            const auto mix=warm<latency ? (++warm,0.f) : blend.getNextValue();
            samples[size_t(i)]={v[0]*output,v[1]*output,mix};
        }
        currentHz=target;
        if(index<0 && !blend.isSmoothing()) active=-1;
        return true;
    }
    void mix(juce::AudioBuffer<float>& buffer,float stopLevel) const noexcept
    {
        for(int c=0;c<std::min(2,buffer.getNumChannels());++c)
        {
            auto* p=buffer.getWritePointer(c);
            for(int i=0;i<buffer.getNumSamples();++i)
            {
                const auto& v=samples[size_t(i)];
                if(v[2]>0 && (std::bit_cast<unsigned>(p[i])&0x7fffffffu)<=std::bit_cast<unsigned>(stopLevel))
                    p[i]=v[2]==1.f?v[size_t(c)]:p[i]+v[2]*(v[size_t(c)]-p[i]);
            }
        }
    }
private:
    struct State {double a=0,b=0;};
    void resetPath() noexcept
    {
        active=-1;
        left=right={};
        head=0; warm=0;
        blend.setCurrentAndTargetValue(0);
    }
    std::atomic<Command> command{0};
    std::vector<std::array<float,3>> samples;
    std::array<std::array<float,2>,128> history{};
    juce::SmoothedValue<float> blend;
    State left,right;
    int active=-1,warm=0;
    size_t head=0;
    double rate=44100,currentHz=1000,g=0,norm=0;
};
}
