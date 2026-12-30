#pragma once

// The three reference fades run on two continuously processed streams.
// The actual SAT switch has a separate, single-path ramp in new sounds.
namespace CompareProbe
{
struct Slope
{
    float previous = 0, peak = 0;
    void push(float sample, bool measure)
    {
        if (measure) peak = std::max(peak,std::abs(sample-previous));
        previous = sample;
    }
};

inline void example(const juce::String& name, const std::vector<float>& data)
{
    juce::MemoryOutputStream wav;
    const int count=int(data.size()), bytes=count*2;
    wav.write("RIFF",4); wav.writeInt(36+bytes); wav.write("WAVEfmt ",8);
    wav.writeInt(16); wav.writeShort(1); wav.writeShort(1); wav.writeInt(48000);
    wav.writeInt(96000); wav.writeShort(2); wav.writeShort(16); wav.write("data",4); wav.writeInt(bytes);
    for (int i=0; i<count; ++i)
    {
        const auto factor=juce::jlimit(0.f,1.f,float(juce::jmin(i,count-1-i))/960.f);
        wav.writeShort(short(std::lround(juce::jlimit(-1.f,1.f,data[size_t(i)])*factor*16384.f)));
    }
    const auto dir=juce::File::getCurrentWorkingDirectory().getChildFile("out/reports");
    require(dir.createDirectory().wasOk() && dir.getChildFile(name+".wav").replaceWithData(wav.getData(),wav.getDataSize()),"demo wav");
}

inline void switching(bool listening=false)
{
    constexpr int n = 256;
    const int interval=listening ? 80 : 8, warmup=listening ? 80 : 32;
    constexpr int lengths[] {240,480,960}; // 5, 10 and 20 ms at 48 kHz
    for (int kind=0; kind<3; ++kind)
    {
        if (listening && kind!=1) continue;
        std::vector<float> raw, fade;
        Processor live, a, b;
        auto settings = [kind](Processor& p, bool second)
        {
            set(p,"b11_on",1);
            set(p,"b11_type",float(second && kind==2 ? ParamIDs::LowCut : ParamIDs::Bell));
            set(p,"b11_freq",350);
            set(p,"b11_gain",0);
            set(p,"sat_drive",18);
            set(p,"sat_on",second && kind==1 ? 1.f : 0.f);
        };
        settings(a,false);
        settings(b,true);
        settings(live,true);
        LiveChecks::choose(live,'B');
        settings(live,false);
        for (auto* p : {&live,&a,&b}) p->prepareToPlay(48000,n);
        juce::MidiBuffer midi;
        Buffer x(2,n), y(2,n), z(2,n);
        Slope actual, warmA, warmB, blend[3];
        for (int block=0; block<warmup+8*interval; ++block)
        {
            const bool measure=block>=warmup;
            const bool targetB=((block-warmup)/interval)%2==0;
            if (measure && block%interval==0) LiveChecks::choose(live,targetB ? 'A':'B');
            for (int j=0; j<n; ++j)
            {
                const float v=.2f*float(std::cos(juce::MathConstants<double>::twoPi*j/n));
                for (auto* data : {&x,&y,&z})
                    for (int ch=0; ch<2; ++ch) data->setSample(ch,j,v);
            }
            live.processBlock(x,midi);
            a.processBlock(y,midi);
            b.processBlock(z,midi);
            for (int j=0; j<n; ++j)
            {
                const float first=y.getSample(0,j), second=z.getSample(0,j), sample=x.getSample(0,j);
                require(std::isfinite(sample) && std::isfinite(first) && std::isfinite(second),"invalid switch");
                if (!kind) require(sample==first && second==first,"identical snapshot switch changed samples");
                actual.push(sample,measure);
                warmA.push(first,measure);
                warmB.push(second,measure);
                for (int k=0; k<3; ++k)
                {
                    const double u=std::min(1.,double((block%interval)*n+j)/double(lengths[k]-1));
                    const double w=.5-.5*std::cos(juce::MathConstants<double>::pi*u);
                    const double wet=!measure ? 0. : targetB ? w : 1.-w;
                    blend[k].push(float(first+wet*(second-first)),measure);
                }
                if (listening) { raw.push_back(sample); fade.push_back(blend[1].previous); }
            }
        }
        if (listening) { example("sat-current",raw); example("sat-fade",fade); continue; }
        const float steady=std::max(warmA.peak,warmB.peak);
        if (kind==1) require(actual.peak<=steady*1.05f,"SAT snapshot click regression");
        if (kind==2) require(actual.peak<=steady*1.05f,"filter snapshot click regression");
        std::cout << "PROBE 8 switches " << (kind==0 ? "identical" : kind==1 ? "SAT" : "cut")
                  << " max sample step: steady=" << steady << " current=" << actual.peak
                  << " fade5=" << blend[0].peak << " fade10=" << blend[1].peak
                  << " fade20=" << blend[2].peak << "\n";
    }
}

// Probe the first host event BEFORE the first process call separately from
// automation during playback. A real DAW can supply its events in either order.
inline void transportStart()
{
    LiveChecks::Playing head;
    Processor original,p,copy;
    set(original,"b11_on",1);
    set(original,"b11_freq",750);
    set(original,"b11_gain",3);
    LiveChecks::roundTrip(original,p);
    require(std::abs(LiveChecks::gain(p)-3)<.001f,"initial project gain");
    p.setPlayHead(&head);
    p.prepareToPlay(48000,64);
    set(p,"b11_gain",9);
    LiveChecks::roundTrip(p,copy);
    require(std::abs(LiveChecks::gain(copy)-3)<.001f,"premature autosave of unclassified input");
    juce::MidiBuffer midi;
    Buffer audio(2,64);
    double power=0;
    for (int block=0;block<96;++block)
    {
        for (int j=0;j<64;++j)
            for (int ch=0;ch<2;++ch)
                audio.setSample(ch,j,float(.01*std::sin(juce::MathConstants<double>::twoPi*j/64)));
        p.processBlock(audio,midi);
        if (block>=80) for (int j=0;j<64;++j)
            power+=juce::square(double(audio.getSample(0,j)));
        if (block==0) LiveChecks::roundTrip(p,copy);
    }
    const double measured=10*std::log10(power/(16*64*.00005));
    std::cout << "PROBE project 3 dB, simulated first automation 9 dB before first block, measured "
              << measured << " dB, restored " << LiveChecks::gain(copy) << " dB\n";
    require(std::abs(measured-9)<.01,"first automation did not reach audio");
    require(std::abs(LiveChecks::gain(copy)-3)<.001f,"first automation overwrote project gain");
    LiveChecks::roundTrip(p,copy);
    require(std::abs(LiveChecks::gain(copy)-3)<.001f,"later autosave overwrote project gain");
    p.setPlayHead(nullptr);
}
}
