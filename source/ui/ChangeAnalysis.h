#pragma once
#include "dsp/ChangeCapture.h"
#include <juce_dsp/juce_dsp.h>
#include <bit>
#include <optional>

namespace SuzEQ
{
struct ChangeReport
{
    struct Level { double rms=0, peak=0; };
    Level input, output;
    std::array<std::optional<double>,6> changes {};
    int strongest=-1;
    enum Status { valid, quiet, noInput, noOutput, tooShort, interrupted } status=interrupted;
};

// Message thread only. Match tests/inspect_data.py: periodic Hann, full windows,
// 50% overlap, positive bins including DC and Nyquist, channel powers summed.
class ChangeAnalysis
{
    static constexpr int order=13, size=1<<order;
    struct Side
    {
        double power=0, peak=0, total=0;
        std::array<double,6> bands {};
    };
    std::unique_ptr<ChangeCapture::Take> take;
    juce::dsp::FFT fft {order};
    std::array<float,size> window;
    std::array<float,2*size> scratch;
    std::array<int,7> edges;
    Side input, output;
    int position=0;
    bool bad=false;

    void accumulate(Side& side,int channel,int count)
    {
        const auto* src=take->audio.getReadPointer(channel,position);
        const bool full=position+size<=take->frames;
        for (int i=0;i<(full ? size : count);++i)
        {
            // Reject invalid input even in the fast floating-point Release build.
            if ((std::bit_cast<uint32_t>(src[i])&0x7fffffffu)>=0x7f800000u || std::abs(src[i])>0x1p40f)
            {
                bad=true;
                return;
            }
            if (i<count)
            {
                const double x=src[i];
                side.power+=x*x;
                side.peak=std::max(side.peak,std::abs(x));
            }
            if (full) scratch[size_t(i)]=src[i]*window[size_t(i)];
        }
        if (!full) return;
        std::fill(scratch.begin()+size,scratch.end(),0.f);
        fft.performRealOnlyForwardTransform(scratch.data(),true);
        size_t band=0;
        for (int k=0;k<=size/2;++k)
        {
            const double re=scratch[size_t(2*k)], im=scratch[size_t(2*k+1)];
            const double power=re*re+im*im;
            side.total+=power;
            while (band<6 && k>=edges[band+1]) ++band;
            if (k>=edges[0] && band<6) side.bands[band]+=power;
        }
    }

public:
    explicit ChangeAnalysis(std::unique_ptr<ChangeCapture::Take> audio) : take(std::move(audio))
    {
        for (size_t i=0;i<window.size();++i)
            window[i]=float(.5-.5*std::cos(juce::MathConstants<double>::twoPi*double(i)/size));
        constexpr int hz[]={20,60,180,500,2000,6000,18000};
        for (size_t i=0;i<edges.size();++i)
            edges[i]=int(std::ceil(hz[i]*size/take->rate));
    }

    bool step()
    {
        if (take->interrupted || bad || position==take->frames) return true;
        const int count=std::min(size/2,take->frames-position);
        for (int c=0;c<4 && !bad;++c) accumulate(c<2 ? input : output,c,count);
        position+=count;
        return position==take->frames || bad;
    }

    ChangeReport report() const
    {
        ChangeReport r;
        if (bad || take->interrupted || position!=take->frames) return r;
        const double samples=2.*take->frames;
        const bool dry=input.power>samples*1.e-9, wet=output.power>samples*1.e-9;
        if (!dry || !wet)
        {
            r.status=dry ? ChangeReport::noOutput : wet ? ChangeReport::noInput : ChangeReport::quiet;
            return r;
        }
        auto level=[&](const Side& s)
        {
            return ChangeReport::Level{10*std::log10(s.power/samples),20*std::log10(s.peak)};
        };
        r.input=level(input);
        r.output=level(output);
        r.status=ChangeReport::tooShort;
        if (input.total<=0 || output.total<=0) return r;
        double largest=0;
        for (size_t i=0;i<6;++i)
        {
            const double a=input.bands[i]/input.total, b=output.bands[i]/output.total;
            if (std::min(a,b)<3.16227766016838e-5 || edges[i+1]>size/2) continue;
            const double delta=10*std::log10(b/a);
            r.changes[i]=delta;
            r.status=ChangeReport::valid;
            if (std::abs(delta)>largest) { largest=std::abs(delta); r.strongest=int(i); }
        }
        if (largest<.05) r.strongest=-1;
        return r;
    }
};
}
