#pragma once

// Force the full bank walk in a reference processor by changing a disabled
// band's frequency every block. Keep Output at 0 dB there and apply the
// reference scalar ramp separately, after the reference audio is rendered.
inline void steadyAudio()
{
    using namespace juce;
    MidiBuffer midi;
    Random rng(31415);
    int total=0;
    for (bool clean:{false,true})
    for (int channels:{1,2})
    for (int order=0;order<=4;++order)
    {
        Processor p,ref;
        for (auto* engine:{&p,&ref})
        {
            if(!clean)
            {
                auto state=engine->getAPVTS().copyState();
                state.removeProperty("cleanStart",nullptr);
                engine->getAPVTS().replaceState(state);
            }
            if (channels==1) engine->setPlayConfigDetails(1,1,48000,129);
            engine->setOversamplingOrder(order);
            set(*engine,"b11_gain",3);
            set(*engine,"b0_on",0);
            engine->prepareToPlay(48000,129);
        }
        SmoothedValue<float> gain;
        gain.reset(48000,.02);
        gain.setCurrentAndTargetValue(1.f);
        for (int i=0;i<200;++i)
        {
            constexpr int sizes[]{128,9,1,129,67,16,7,3,259,32};
            int n=sizes[i%10];
            if (i==1 || i==44 || i==50 || i==110)
                set(p,"out_gain",i==1?-5.f:i==44?2.f:i==50?-3.f:0.f);
            const auto db=p.getAPVTS().getRawParameterValue("out_gain")->load();
            gain.setTargetValue(clean && (i==0 || i>=110) ? 1.f : Decibels::decibelsToGain(db));
            for (auto* engine:{&p,&ref})
            {
                if (i==15) set(*engine,"b11_freq",900);
                if (i==25 || i==27) set(*engine,"b11_type",i==25?3.f:0.f);
                if (i==60 || i==85) set(*engine,"b11_on",i==60?0.f:1.f);
                if (i==95) engine->setOversamplingOrder((order+1)%5);
                if (i==146) engine->setOversamplingOrder(order);
            }
            set(ref,"b0_freq",i%2?70.f:80.f);
            Buffer a(channels,n);
            for (int ch=0;ch<channels;++ch)
                for(int j=0;j<n;++j) a.setSample(ch,j,i>172?0.f:.025f*(rng.nextFloat()-.5f));
            Buffer b(a);
            p.processBlock(a,midi);
            ref.processBlock(b,midi);
            for (int j=0;j<n;++j)
            {
                const auto g=gain.getNextValue();
                for(int ch=0;ch<channels;++ch) b.setSample(ch,j,b.getSample(ch,j)*g);
            }
            require(p.getLatencySamples()==ref.getLatencySamples(),"stable gain changed latency");
            for (int ch=0;ch<channels;++ch)
            {
                if(std::memcmp(a.getReadPointer(ch),b.getReadPointer(ch),sizeof(float)*size_t(n)))
                    std::cerr<<"gain mismatch clean="<<clean<<" order="<<order<<" block="<<i<<" db="<<db<<"\n";
                require(!std::memcmp(a.getReadPointer(ch),b.getReadPointer(ch),sizeof(float)*size_t(n)),
                        "stable band or gain differed from scalar reference");
            }
            ++total;
        }
    }
    std::cout<<"PASS "<<total<<" blocks vs full band walk and scalar gain, tails, ramps, OS, mono and stereo\n";
}
