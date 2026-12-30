#pragma once
#include <juce_dsp/juce_dsp.h>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace SuzEQ
{
// One cascade per instance. The factor selects its depth, so there is no
// allocation or filter design at a block boundary. Each stage delays the
// round trip by 2*k of its input samples. All k are even for paired FMAs.
class LinearOversampling
{
    using Block=juce::dsp::AudioBlock<float>;
    struct Stage
    {
        int k=0;
        std::vector<float> taps;
        struct History { std::vector<float> in,even,odd; };
        History h[2];
        juce::AudioBuffer<float> high;
        static double bessel(double x)
        {
            double s=1,t=1;
            for(int i=1;i<=32;++i){t*=x*x/(4.*i*i);s+=t;}
            return s;
        }
        void prepare(int half,int block)
        {
            k=half;
            high.setSize(2,2*block);
            taps.resize(k);
            double total=0;
            for(int i=0;i<k;++i)
            {
                double u=(i+.5)/k;
                double v=bessel(9.9*std::sqrt(1-u*u))*(i%2?-1:1)/(i+.5);
                taps[i]=float(v);
                total+=2*v;
            }
            for(auto& c:taps)c=float(c/total);
            for(auto& a:h)
                for(auto* b:{&a.in,&a.even,&a.odd})b->resize(2*k+block);
        }
        void reset()
        {
            for(auto& a:h)
                for(auto* b:{&a.in,&a.even,&a.odd})std::fill_n(b->begin(),2*k,0.f);
        }
        static void shift(std::vector<float>& a,int n,int k)
        {
            std::memmove(a.data(),a.data()+n,2*k*sizeof(float));
        }
        // p[0] and p[1] are the two samples around the interpolation point.
#if defined(__AVX2__)
        __m256 interp(const float* p) const
        {
            auto a=_mm256_setzero_ps(),b=a;
            for(int i=0;i<k;i+=2)
            {
                a=_mm256_fmadd_ps(_mm256_set1_ps(taps[i]),_mm256_add_ps(_mm256_loadu_ps(p-i),_mm256_loadu_ps(p+i+1)),a);
                b=_mm256_fmadd_ps(_mm256_set1_ps(taps[i+1]),_mm256_add_ps(_mm256_loadu_ps(p-i-1),_mm256_loadu_ps(p+i+2)),b);
            }
            return _mm256_add_ps(a,b);
        }
#endif
        float tail(const float* p) const
        {
            float a=0,b=0;
            for(int i=0;i<k;i+=2)
            {
                a=std::fma(taps[i],p[-i]+p[i+1],a);
                b=std::fma(taps[i+1],p[-i-1]+p[i+2],b);
            }
            return a+b;
        }
        Block up(Block src)
        {
            int n=int(src.getNumSamples());
            for(size_t c=0;c<src.getNumChannels();++c)
            {
                auto& in=h[c].in;
                const auto* p=in.data()+k;
                std::copy_n(src.getChannelPointer(c),n,in.data()+2*k);
                auto* out=high.getWritePointer(int(c));
                int i=0;
#if defined(__AVX2__)
                for(;i<=n-8;i+=8)
                {
                    auto a=_mm256_loadu_ps(p+i),b=interp(p+i);
                    auto lo=_mm256_unpacklo_ps(a,b),hi=_mm256_unpackhi_ps(a,b);
                    _mm256_storeu_ps(out+2*i,_mm256_permute2f128_ps(lo,hi,0x20));
                    _mm256_storeu_ps(out+2*i+8,_mm256_permute2f128_ps(lo,hi,0x31));
                }
#endif
                for(;i<n;++i){out[2*i]=p[i];out[2*i+1]=tail(p+i);}
                shift(in,n,k);
            }
            return {high.getArrayOfWritePointers(),src.getNumChannels(),size_t(n*2)};
        }
        void down(Block dst)
        {
            int n=int(dst.getNumSamples());
            for(size_t c=0;c<dst.getNumChannels();++c)
            {
                auto& a=h[c];
                auto* even=a.even.data()+2*k;
                auto* odd=a.odd.data()+2*k;
                auto* src=high.getReadPointer(int(c));
                auto* out=dst.getChannelPointer(c);
                int i=0;
#if defined(__AVX2__)
                for(;i<=n-8;i+=8)
                {
                    auto x=_mm256_loadu_ps(src+2*i),y=_mm256_loadu_ps(src+2*i+8);
                    _mm256_storeu_ps(even+i,reorder(_mm256_shuffle_ps(x,y,0x88)));
                    _mm256_storeu_ps(odd+i,reorder(_mm256_shuffle_ps(x,y,0xdd)));
                }
#endif
                for(;i<n;++i){even[i]=src[2*i];odd[i]=src[2*i+1];}
                i=0;
#if defined(__AVX2__)
                for(;i<=n-8;i+=8)
                    _mm256_storeu_ps(out+i,_mm256_mul_ps(_mm256_set1_ps(.5f),
                        _mm256_add_ps(_mm256_loadu_ps(even+i-k),interp(odd+i-k-1))));
#endif
                for(;i<n;++i)out[i]=.5f*(even[i-k]+tail(odd+i-k-1));
                shift(a.even,n,k);shift(a.odd,n,k);
            }
        }
#if defined(__AVX2__)
        static __m256 reorder(__m256 p)
        {
            return _mm256_castpd_ps(_mm256_permute4x64_pd(_mm256_castps_pd(p),0xd8));
        }
#endif
    };
    Stage stages[4];
    // Choose the next narrower transition for in-between host rates.
    // The low-rate profile preserves the same fraction of Nyquist below 44.1 kHz.
    static int profile(double rate) noexcept { return rate>=96000 ? 2 : rate>=48000 ? 1 : 0; }
    static constexpr int pairs[3][4]={{34,6,4,4},{20,6,4,4},{8,4,4,4}};
public:
    static int latency(double rate,int order) noexcept
    {
        int delay=0;
        for(int i=0;i<order;++i)delay+=(2*pairs[profile(rate)][i])>>i;
        return delay;
    }
    void prepare(double rate,int block)
    {
        const int row=profile(rate);
        // Minimax upper stages, normalized for unity DC. Reproduce with
        // tests/phase_design.py taps(k,max(.12,20000/(rate * 2**stage))).
        static constexpr float second[3][6]={
            {0.617448270709f,-0.160648240815f,0.0576774750746f,-0.018086454479f,0.00411294697113f,-0.000503997460755f},
            {0.616425086162f,-0.158253976601f,0.0552870321257f,-0.0166134655729f,0.00355624101888f,-0.000400917131936f},
            {0.601150527481f,-0.125167203741f,0.0271535912467f,-0.00313691498718f}
        };
        static constexpr float upper[]={0.601150527481f,-0.125167203741f,0.0271535912467f,-0.00313691498718f};
        for(int i=0;i<4;++i)
        {
            auto& stage=stages[i];
            stage.prepare(pairs[row][i],block<<i);
            if(i!=0)std::copy_n(i==1?second[row]:upper,stage.k,stage.taps.begin());
        }
        reset();
    }
    void reset() noexcept { for(auto& stage:stages)stage.reset(); }
    Block up(Block b,int order) noexcept
    {
        for(int i=0;i<order;++i)b=stages[i].up(b);
        return b;
    }
    void down(Block b,int order) noexcept
    {
        for(int i=order-1;i>0;--i)
            stages[i].down({stages[i-1].high.getArrayOfWritePointers(),b.getNumChannels(),b.getNumSamples()<<i});
        stages[0].down(b);
    }
};
}
