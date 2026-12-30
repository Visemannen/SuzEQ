#pragma once
#include "BandProcessor.h"
#include "SaturationProcessor.h"
#include <array>
#include <type_traits>
#include <vector>

namespace SuzEQ
{
// Only the inner EQ/SAT chain forks. One up/downsampler, clock, meter and
// protection stage stay live. The phase advances once per host sample.
class SatTransition
{
public:
    using Bank = std::array<SwitchingBand,24>;

    explicit SatTransition(double rate)
        : length(std::max(1,int(std::round(rate*.002)))),
          weights(size_t(length+1)), left(size_t(length*16)), right(size_t(length*16))
    {
        for (int i=0;i<=length;++i)
            weights[size_t(i)]=.5-.5*std::cos(juce::MathConstants<double>::pi*i/length);
        weights.front()=0;
        weights.back()=1;
    }

    void reset() noexcept { position=-1; }
    int durationSamples() const noexcept { return length; }
    bool moving() const noexcept { return position>0 && position<length; }

    // Mirror edits while both sets of filter histories are live.
    Bank other;
    SaturationProcessor alternate;

    void run(Bank& bands,SaturationProcessor& sat,bool pre,bool lowCut,
             double* l,double* r,int count,int factor) noexcept
    {
        const int target=pre?length:0;
        if (position<0) position=target;
        const int distance=std::abs(target-position);
        if (!distance) return chain(bands,sat,pre,l,r,count*factor);

        if (!moving())
        {
            static_assert(std::is_nothrow_copy_assignable_v<Bank>);
            static_assert(std::is_nothrow_copy_assignable_v<SaturationProcessor>);
            other=bands;
            alternate=sat;
            mainPre=pre;
            // A Low Cut removes input DC before POST. Do not inject the
            // previous PRE correction back downstream of that filter.
            if (!pre && lowCut) sat.clearDC();
        }
        const int fade=std::min(count,distance);
        const int n=fade*factor;
        std::copy_n(l,n,left.data());
        std::copy_n(r,n,right.data());
        chain(bands,sat,mainPre,l,r,n);
        chain(other,alternate,!mainPre,left.data(),right.data(),n);
        for (int i=0;i<fade;++i)
        {
            position+=pre?1:-1;
            const double w=weights[size_t(mainPre?position:length-position)];
            for (int j=i*factor;j<(i+1)*factor;++j)
            {
                if (l[j]!=left[j]) l[j]=w*l[j]+(1-w)*left[j];
                if (r[j]!=right[j]) r[j]=w*r[j]+(1-w)*right[j];
            }
        }
        // A reversal can finish on the outgoing branch.
        if (fade==distance && mainPre!=pre)
        {
            bands=other;
            sat=alternate;
            mainPre=pre;
        }
        if (count>fade) chain(bands,sat,pre,l+n,r+n,(count-fade)*factor);
    }

    static void chain(Bank& bands,SaturationProcessor& sat,bool pre,double* l,double* r,int n) noexcept
    {
        if (pre) sat.processBlock(l,r,n);
        for (auto& band:bands) if (band.active()) band.processBlock(l,r,n);
        if (!pre) sat.processBlock(l,r,n);
    }

private:
    const int length;
    int position=-1;
    bool mainPre=false;
    std::vector<double> weights,left,right;
};
}
