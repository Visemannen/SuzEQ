#pragma once
#include <bit>
#include <cstdint>
#include <limits>

// In-memory only. Never route these buffers to an output device or a file.
namespace SignalIntegrity
{
constexpr int block = 240;

void tone(Buffer& x)
{
    for (int i=0;i<block;++i)
    {
        const auto v=float(.125*std::sin(juce::MathConstants<double>::twoPi*i/48.));
        x.setSample(0,i,v);
        x.setSample(1,i,-v);
    }
}

void headroom()
{
    for (int count : {1,2})
    {
        Processor p;
        p.setOversamplingOrder(0);
        set(p,"sat_on",0);
        for (int i=0;i<24;++i)
        {
            const auto prefix="b"+std::to_string(i)+"_";
            set(p,(prefix+"on").c_str(),float(i<count));
            if (i>=count) continue;
            set(p,(prefix+"freq").c_str(),1000);
            set(p,(prefix+"type").c_str(),0);
            set(p,(prefix+"gain").c_str(),12);
            set(p,(prefix+"q").c_str(),1);
        }
        p.prepareToPlay(48000,block);
        Buffer x(2,block);
        juce::MidiBuffer midi;
        for (int k=0;k<200;++k) { tone(x); p.processBlock(x,midi); }
        const double peak=x.getMagnitude(0,0,block);
        const double actual=20*std::log10(peak/.125);
        require(std::abs(actual-12*count)<.01,"unexpected change in linear gain");
        std::cout<<count<<" x Bell +12 dB at 1 kHz, peak in -18.06 dBFS, out "
                 <<20*std::log10(peak)<<" dBFS (sample peak)\n";
    }
}

void flatInput()
{
    for (bool mono : {false,true})
    {
        Processor p;
        if (mono)
        {
            auto layout=p.getBusesLayout();
            layout.inputBuses.set(0,juce::AudioChannelSet::mono());
            require(p.setBusesLayout(layout),"mono input declined");
        }
        p.setOversamplingOrder(0);
        set(p,"sat_on",0);
        for (int i=0;i<24;++i) set(p,("b"+std::to_string(i)+"_on").c_str(),0);
        p.prepareToPlay(48000,8);
        juce::MidiBuffer midi;
        for (int size : {1,7,8,9,17,257})
        {
            Buffer x(2,size), expected(2,size);
            for (int i=0;i<size;++i)
            for (int c=0;c<2;++c)
            {
                const bool damaged=(i==0 || i==size-1 || (i+c)%5==0);
                const auto v=(c ? -1.f : 1.f)*(i%2 ? 8.f : -.125f);
                const auto bits=std::uint32_t(c ? 0xffc00042u : 0x7f800001u);
                x.setSample(c,i,damaged ? std::bit_cast<float>(bits) : v);
                expected.setSample(c,i,damaged ? 0.f : v);
            }
            p.processBlock(x,midi);
            for (int i=0;i<size;++i)
            for (int c=0;c<2;++c)
                require(x.getSample(c,i)==expected.getSample(mono?0:c,i),"changed flat input or leaked NaN");
        }
    }
    std::cout<<"PASS 12 mono and stereo blocks with repeated faults and finite inputs up to +/-8\n";
}

// Separate destructive-range simulation. Only numerical summaries leave RAM.
int stacked()
{
    int total=0, failed=0, recoveryFailed=0;
    for (int type : {0,6,3})
    for (int os=0;os<=4;++os)
    {
        Processor p;
        p.setOversamplingOrder(os);
        set(p,"sat_on",0);
        set(p,"out_gain",24);
        for (int i=0;i<24;++i)
        {
            const auto prefix="b"+std::to_string(i)+"_";
            set(p,(prefix+"on").c_str(),1);
            set(p,(prefix+"freq").c_str(),type==3 ? 2371.f : 1000.f);
            set(p,(prefix+"type").c_str(),float(type));
            set(p,(prefix+"gain").c_str(),30);
            set(p,(prefix+"q").c_str(),40);
        }
        p.prepareToPlay(48000,block);
        Buffer x(2,block);
        juce::MidiBuffer midi;
        int first=-1;
        double peak=0;
        bool badRecovery=false;
        auto& guard=p.getEQProcessor().outputProtection();
        using Phase=SuzEQ::OutputProtection::Phase;
        for (int k=0;k<400;++k)
        {
            if (k==200)
            {
                require(guard.status().muted(),"extreme stack did not stop");
                for (int i=0;i<24;++i) set(p,("b"+std::to_string(i)+"_on").c_str(),0);
                set(p,"out_gain",0);
            }
            if (k==320)
            {
                require(guard.status().phase()==Phase::ready,"no verified recovery under mute");
                guard.requestResume(guard.status());
            }
            tone(x);
            p.processBlock(x,midi);
            for (int c=0;c<2;++c)
            for (int i=0;i<block;++i)
            {
                const double value=x.getSample(c,i);
                require(std::abs(value)<=SuzEQ::OutputProtection::stopLevel,"unsafe sample escaped");
                if (k>=200 && k<320) require(value==0,"stack resumed without approval");
                if (!std::isfinite(value))
                {
                    if (first<0) first=k;
                    if (k>=390) badRecovery=true;
                }
                else if (k<200) peak=std::max(peak,std::abs(value));
                else if (k>=390 && std::abs(value)>.13) badRecovery=true;
            }
            if (k==399 && x.getMagnitude(0,0,block)<.1f) badRecovery=true;
        }
        require(guard.status().phase()==Phase::active,"stack remained muted after Resume");
        ++total;
        failed+=first>=0;
        recoveryFailed+=badRecovery;
        std::cout<<"type="<<type<<" os="<<(1<<os)<<" peak finite dBFS="<<20*std::log10(peak)
                 <<" first invalid block="<<first<<" recovery failed="<<badRecovery<<"\n";
    }
    std::cout<<total<<" extreme stacks, invalid output "<<failed<<", recovery failed "<<recoveryFailed<<"\n";
    return (failed || recoveryFailed) ? 2 : 0;
}

int run()
{
    headroom();
    flatInput();
    int total=0, leaked=0, persistent=0, neighbour=0, different=0;
    for (int os=0;os<=4;++os)
    for (int sat : {-1,0,1})
    for (int ch : {0,1})
    for (float fault : {std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),
                        -std::numeric_limits<float>::infinity()})
    {
        Processor p, reference;
        for (auto* engine : {&p,&reference})
        {
            engine->setOversamplingOrder(os);
            set(*engine,"b11_on",1);
            set(*engine,"b11_type",0);
            set(*engine,"b11_gain",6);
            set(*engine,"sat_on",float(sat>=0));
            set(*engine,"sat_pos",float(sat==1));
            set(*engine,"sat_char",.75f);
            set(*engine,"sat_mix",.5f);
            engine->prepareToPlay(48000,127); // split the block, fault at the boundary
        }
        juce::MidiBuffer midi;
        Buffer x(2,block), clean(2,block);
        bool bad=false, stuck=false, other=false, mismatch=false;
        for (int k=-12;k<=200;++k)
        {
            tone(x);
            tone(clean);
            if (k==0)
            {
                x.setSample(ch,127,fault);
                clean.setSample(ch,127,0.f);
            }
            p.processBlock(x,midi);
            reference.processBlock(clean,midi);
            for (int c=0;c<2;++c)
            for (int i=0;i<block;++i)
            {
                const auto expected=clean.getSample(c,i), value=x.getSample(c,i);
                require(std::isfinite(expected),"invalid reference signal");
                if (!std::isfinite(value))
                {
                    bad=true;
                    if (k==200) stuck=true;
                }
                if (value!=expected)
                {
                    mismatch=true;
                    if (c!=ch) other=true;
                }
            }
        }
        ++total;
        leaked+=bad;
        persistent+=stuck;
        neighbour+=other;
        different+=mismatch;
    }
    std::cout<<total<<" single invalid inputs: non-finite output "<<leaked
             <<", still invalid after 1 s "<<persistent<<", opposite channel changed "<<neighbour
             <<", differ from zero replacement "<<different<<"\n";
    return (leaked || different) ? 2 : 0;
}
}
