#pragma once
namespace SignalLab
{
constexpr double tau=juce::MathConstants<double>::twoPi;

inline double error(const Buffer& a,const Buffer& b,int offset=0,double mul=1)
{
    double worst=0;
    for(int c=0;c<2;++c)
        for(int i=0;i<a.getNumSamples()-offset;++i)
        {
            double e=a.getSample(c,i)*mul-b.getSample(c,i+offset);
            require(std::isfinite(e),"invalid difference");
            worst=std::max(std::abs(e),worst);
        }
    return worst;
}
inline Buffer stimulus(int length,int rate)
{
    Buffer b(2,length);
    for(int c=0;c<2;++c)for(int i=0;i<length;++i)
        b.setSample(c,i,float(.22*std::sin(tau*(1000+57*c)*i/rate)+.16*std::cos(tau*12479*i/rate)));
    return b;
}
}
