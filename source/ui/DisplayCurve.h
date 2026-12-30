#pragma once
#include "../dsp/EQProcessor.h"
#include <algorithm>
#include <vector>

namespace SuzEQ
{
// UI only. Keep the parameters, sample positions and displayed values together
// so a moving band can't be sampled using the previous frame's centre.
struct DisplayCurve
{
    std::vector<FilterParams> bands;
    std::vector<float> x;
    std::vector<double> hz, db;

    static DisplayCurve fromSound(const juce::ValueTree& sound,double rate,int lane=0)
    {
        SuzEQ::DisplayCurve response;
        const auto routes=BandChannels::read(sound);
        for (int i=0; i<ParamIDs::NUM_BANDS; ++i)
        {
            const int channel=BandChannels::get(routes,i);
            if(lane && channel && lane!=channel)continue;
            auto value = [&](const char* suffix)
            {
                return float(sound.getChildWithProperty("id", ParamIDs::bandParam(i,suffix))["value"]);
            };
            if (value("on") < .5f) continue;
            SuzEQ::FilterParams p;
            p.sampleRate = rate;
            p.legacyCuts = int(sound["dspRevision"]) < 1;
            p.freqHz = value("freq");
            p.gainDb = value("gain");
            if (int(sound["cleanStart"])==1 && int(sound["dspRevision"])>=3 && std::abs(p.gainDb)<.00001)
                p.gainDb=0;
            p.q = value("q");
            p.type = static_cast<SuzEQ::FilterType>(int(value("type")));
            p.slopeIndex = int(value("slope"));
            response.bands.push_back(p);
        }
        return response;
    }

    static void evaluate(const std::vector<FilterParams>& filters,
                         const double* freq, double* levels, int count)
    {
        std::fill_n(levels,count,0.);
        for (const auto& b:filters)
            EQProcessor::addBandResponse(b,freq,levels,count,juce::MathConstants<double>::twoPi/b.sampleRate);
    }

    void sample(float width, bool miniature=false)
    {
        x.clear();
        const int base=miniature ? 64 : 512;
        for (int i=0;i<base;++i) x.push_back(width*(float(i)/(base-1)));
        auto add=[&](double f)
        {
            if (f>20 && f<20000) x.push_back(float(width*std::log10(f/20.)/3));
        };
        for (const auto& b:bands)
        {
            // The bilinear transform narrows bands towards Nyquist. Sample
            // both flanks symmetrically in the prewarped frequency domain.
            const double scale=juce::MathConstants<double>::pi/b.sampleRate;
            const double centre=std::min(b.sampleRate*.5-1,b.freqHz);
            add(centre);
            const auto u=std::tan(scale*centre);
            const bool notch=b.type==FilterType::Notch;
            const bool cut=b.type==FilterType::LowCut || b.type==FilterType::HighCut;
            const bool shelf=b.type==FilterType::LowShelf || b.type==FilterType::HighShelf
                             || b.type==FilterType::TiltShelf;
            const double q=cut ? 8. : shelf ? 2. : b.q;
            const double start=notch ? .0001 : .006;
            // Band Pass has long flanks even when its centre is extremely
            // narrow. Cover the transition back to the base mesh near Nyquist.
            const auto extent=q>8 && centre>.25*b.sampleRate ? 48. : 6.;
            for (double d=start; d<extent; d*=miniature ? 1.34 : notch && d<.03 ? 1.08 : 1.12)
            {
                const double factor=std::exp(d/q);
                add(std::atan(u*factor)/scale);
                add(std::atan(u/factor)/scale);
            }
            // Resonant shelves turn on either side of the centre. Sample
            // both shoulders, also for the two halves of Tilt.
            if (shelf && b.q>1 && !miniature)
            {
                const auto gain=std::abs(b.gainDb)*(b.type==FilterType::TiltShelf?.5:1.);
                const auto a=std::pow(10.,gain/80.);
                for (double d=-.25;d<=.25;d+=.008)
                {
                    const auto f=u*std::exp(d);
                    add(std::atan(f*a)/scale);
                    add(std::atan(f/a)/scale);
                }
            }
        }
        std::sort(x.begin(),x.end());
        x.erase(std::unique(x.begin(),x.end()),x.end());
        hz.resize(x.size());
        db.resize(x.size());
        // Evaluate at the x that JUCE can actually represent. Rounding just
        // x after evaluation shifts steep notches near the right edge.
        for (size_t i=0;i<x.size();++i)
            hz[i]=20*std::pow(1000.,double(x[i])/width);
        evaluate(bands,hz.data(),db.data(),int(db.size()));
    }
};
}
