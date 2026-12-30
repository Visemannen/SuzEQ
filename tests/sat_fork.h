#pragma once

// Test-only prototype, also used as an independent reversal reference.
// Fixed controls, except for PRE/POST. Share both OS filters. Keep the
// outgoing chain in a temporary copy only while moving between endpoints.
namespace SuzEQ
{
struct SatFork
{
    using Bank = std::array<SwitchingBand,24>;
    Bank other;
    SaturationProcessor alt;
    std::vector<double> left,right,weight;
    int pos=0, end;
    bool mainPre=false;
    bool neutral=false;
    int copied=0, mixed=0;

    SatFork(int rate,int block,int factor,bool pre)
        : left(block*factor),right(block*factor),weight((rate+250)/500+1),
          end(int(weight.size())-1),mainPre(pre)
    {
        pos=pre?end:0;
        for (int i=0;i<=end;++i)
            weight[i]=.5-.5*std::cos(juce::MathConstants<double>::pi*i/end);
    }

    static void chain(Bank& eq,SaturationProcessor& sat,bool pre,double* l,double* r,int n) noexcept
    {
        if (pre) sat.processBlock(l,r,n);
        for (auto& b:eq) if (b.active()) b.processBlock(l,r,n);
        if (!pre) sat.processBlock(l,r,n);
    }

    void run(Bank& eq,SaturationProcessor& sat,bool pre,double* l,double* r,int count,int factor) noexcept
    {
        const int distance=pre?end-pos:pos;
        if (!distance) return chain(eq,sat,pre,l,r,count*factor);
        // A fixed bank of zero-dB Bells needs no parallel processing.
        // Keep the normal routing, even with APVTS rounding residues.
        if (neutral)
        {
            pos+=(pre?1:-1)*std::min(count,distance);
            return chain(eq,sat,pre,l,r,count*factor);
        }
        if (pos==0 || pos==end)
        {
            // Fixed-size state only, no oversampler or analyzer copies.
            static_assert(std::is_nothrow_copy_assignable_v<Bank>);
            static_assert(std::is_nothrow_copy_assignable_v<SaturationProcessor>);
            other=eq;
            alt=sat;
            mainPre=pre;
            ++copied;
        }
        const int fade=std::min(count,distance);
        const int n=fade*factor;
        mixed+=fade;
        std::copy_n(l,n,left.data());
        std::copy_n(r,n,right.data());
        chain(eq,sat,mainPre,l,r,n);
        chain(other,alt,!mainPre,left.data(),right.data(),n);
        for (int i=0;i<fade;++i)
        {
            pos+=pre?1:-1;
            const double w=weight[mainPre?pos:end-pos];
            for (int j=i*factor;j<(i+1)*factor;++j)
            {
                if (l[j]!=left[j]) l[j]=w*l[j]+(1-w)*left[j];
                if (r[j]!=right[j]) r[j]=w*r[j]+(1-w)*right[j];
            }
        }
        if (fade==distance && mainPre!=pre)
        {
            eq=other;
            sat=alt;
            mainPre=pre;
        }
        if (count>fade) chain(eq,sat,pre,l+n,r+n,(count-fade)*factor);
    }
};
}
