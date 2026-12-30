#pragma once
// The full existing Match suite at 48 kHz, then exercise a longer dry delay
// than the original 32-sample history, including one-sample input blocks.
inline void phaseMatch(bool linear=false)
{
    MatchChecks::signal(linear);
    using Engine=SuzEQ::MatchLevel;
    constexpr int delays[][5]={{0,68,74,76,77},{0,40,46,48,49},{0,16,20,22,23}};
    constexpr int rates[]={44100,48000,96000,192000,48000,44100};
    for(int order=0;order<=4;++order)
    {
        Processor p;
        set(p,"b11_on",0);
        p.setOversampling(order,linear,p.getRestoreEpoch());
        for(int rate:rates)
        {
            p.prepareToPlay(rate,128);
            auto& m=p.getEQProcessor().matchLevel();
            const int delay=delays[rate==44100?0:rate==48000?1:2][order];
            require(p.getLatencySamples()==delay,"host delay after rate change");
            juce::MidiBuffer midi;
            Buffer zero(2,128);
            zero.clear();
            p.processBlock(zero,midi);
            const auto token=m.revision();
            m.select(token,Engine::input);
            auto sample=[](int t,int c) { return float(.1*std::sin((c+1)*.067*t)+.06*std::cos(.011*t)); };
            int t=0;
            while(t<rate/40)
            {
                const int size=t<96?1:(t%121)+1;
                Buffer b(2,size);
                for(int c=0;c<2;++c)for(int i=0;i<size;++i)b.setSample(c,i,sample(t+i,c));
                p.processBlock(b,midi);
                require(token==m.revision(),"preview invalidated unexpectedly");
                for(int c=0;c<2;++c)for(int i=0;i<size;++i)
                {
                    const float v=b.getSample(c,i);
                    require(std::isfinite(v),"non-finite sample");
                    if(t+i>rate/60+delay)
                        require(std::abs(v-sample(t+i-delay,c))<1.e-6f,"wrong delayed reference");
                }
                t+=size;
            }
            m.stop();
            p.releaseResources();
        }
    }
    std::cout<<"PASS 30 preparations, rate changes, host delay and Match level input at 1x to 16x\n";
}
