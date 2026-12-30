#pragma once
namespace checks
{
// Real VST3, no editor, audio device, file render or transport. Run only on
// local builds. Restore and reprepare the *same* instance after the incident.
inline void protection(Host& host)
{
    int count=0;
    for (int rate : {44100,48000,96000,192000})
    for (bool offline : {false,true})
    for (bool legacy : {false,true})
    for (int channel : {0,1})
    for (int offset : {0,127,256})
    {
        Fixture t(host,rate,257);
        t.fx->releaseResources();
        if (legacy) loadOriginal(t,0);
        t.set("Band 12 On",0);
        t.set("Saturation On",0);
        t.fx->setNonRealtime(offline);
        t.prepare();
        MemoryBlock prior;
        t.fx->getStateInformation(prior);
        auto feed=[&](int position,bool stopped)
        {
            process(t,t.block);
            for (int i=0;i<t.block;++i)
            {
                t.buf.setSample(0,i,i%2 ? 12.f : -.125f);
                t.buf.setSample(1,i,i%2 ? -.125f : -4.f);
            }
            if (position>=0) t.buf.setSample(channel,position,channel ? -32.f : 32.f);
            runBlock(t);
            for (int i=0;i<t.block;++i)
            {
                const bool silent=stopped || (position>=0 && i>=position);
                require(t.buf.getSample(0,i)==(silent ? 0.f : i%2 ? 12.f : -.125f) &&
                        t.buf.getSample(1,i)==(silent ? 0.f : i%2 ? -.125f : -4.f),
                        "VST3 changed valid output or missed stereo stop");
            }
        };
        feed(-1,false);
        feed(offset,false);
        feed(-1,true);
        t.fx->releaseResources();
        t.fx->setStateInformation(prior.getData(),int(prior.getSize()));
        t.fx->setNonRealtime(!offline);
        t.prepare();
        feed(-1,true);
        ++count;
    }
    cout<<"PASS "<<count<<" VST3 stops, v1 and new, offline and live, reload and reprepare"<<endl;
}
}
