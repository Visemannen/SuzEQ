#pragma once
#include "dsp/ChangeCapture.h"
#include <bit>

namespace SuzEQ
{
// UI only. Fixed short-term K-weighted difference, no loudness gate.
// An integer decimation with a symmetric low-pass removes ultrasonic energy
// above 48 kHz. Keep both paths time aligned; never filter playback here.
class MatchAnalysis
{
    struct Section
    {
        double b0=1,b1=0,b2=0,a1=0,a2=0,s=0,t=0;
        double tick(double x)
        {
            double y=b0*x+s;
            s=t+b1*x-a1*y;
            t=b2*x-a2*y;
            return y;
        }
    };
    struct Weight
    {
        Section shelf,high;
        void init(double fs)
        {
            constexpr double pi=juce::MathConstants<double>::pi;
            double k=std::tan(pi*1681.974450955533/fs),q=.7071752369554196;
            const auto v=std::pow(10.,3.999843853973347/20.),m=std::pow(v,.4996667741545416);
            double a=1+k/q+k*k;
            shelf={(v+m*k/q+k*k)/a,2*(k*k-v)/a,(v-m*k/q+k*k)/a,2*(k*k-1)/a,(1-k/q+k*k)/a};
            k=std::tan(pi*38.13547087602444/fs);
            q=.5003270373238773;
            a=1+k/q+k*k;
            high={1,-2,1,2*(k*k-1)/a,(1-k/q+k*k)/a};
        }
    };
    std::unique_ptr<ChangeCapture::Take> take;
    Weight filters[4];
    double energy[2]{};
    int pos=0,stepSize=1,half=0;
    std::vector<double> kernel;

public:
    double input=0,processed=0;
    bool valid=false;
    explicit MatchAnalysis(std::unique_ptr<ChangeCapture::Take> data):take(std::move(data))
    {
        const double fs=take->rate;
        while(fs/stepSize>48000 && fs/(stepSize*2)>=44100)stepSize*=2;
        for(auto& f:filters)f.init(fs/stepSize);
        if(fs<=48000)return;
        half=int(std::ceil(fs/1200));
        kernel.resize(size_t(half*2+1));
        constexpr double pi=juce::MathConstants<double>::pi;
        double sum=0;
        for(int i=-half;i<=half;++i)
        {
            const double w=pi*i/half;
            const double x=2*pi*22000*i/fs;
            sum+=kernel[size_t(half+i)]=(i?std::sin(x)/x:1.)*(.42+.5*std::cos(w)+.08*std::cos(2*w));
        }
        for(auto& h:kernel)h/=sum;
    }
    bool advance()
    {
        if(take->interrupted)return true;
        const int stop=std::min(take->frames,pos+256*stepSize);
        for(;pos<stop;pos+=stepSize)
            for(int c=0;c<4;++c)
            {
                if(take->mono && c%2)continue;
                auto* data=take->audio.getReadPointer(c);
                double x=0;
                if(!half)x=data[pos];
                else for(int i=std::max(-half,-pos);i<=std::min(half,take->frames-1-pos);++i)
                    x+=data[pos+i]*kernel[size_t(i+half)];
                auto& f=filters[c];
                const auto y=f.high.tick(f.shelf.tick(x));
                energy[c/2]+=y*y;
            }
        if(pos<take->frames)return false;
        for(double power:energy)
            if(!(power>0) || (std::bit_cast<std::uint64_t>(power)>>52)>=0x7ff)return true;
        auto level=[&](double power){return -.691+10*std::log10(power*stepSize/pos);};
        input=level(energy[0]);
        processed=level(energy[1]);
        valid=input>-70 && processed>-70 && std::abs(input-processed)<=24;
        return true;
    }
};
}
