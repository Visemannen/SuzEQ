#pragma once
#include <thread>

namespace checks
{
// Exercise the compiled VST3, including JUCE's controller and process queue.
inline void transport(Host& host)
{
    struct Head final : AudioPlayHead
    {
        PositionInfo info;
        Optional<PositionInfo> getPosition() const override { return info; }
    } head;
    Fixture seed(host,48000,64);
    seed.band(0,750,3,.707);
    MemoryBlock original;
    seed.fx->getStateInformation(original);
    for (bool controller : {false,true})
    for (bool restart : {false,true})
    {
        Fixture t(host,48000,64);
        t.fx->setStateInformation(original.getData(),int(original.getSize()));
        auto& param=t.param("Band 12 Gain");
        require(abs(param.getValue()-.55f)<.0001f,"stopped controller edit lost");
        t.fx->setPlayHead(&head);
        head.info.setTimeInSamples(0);
        head.info.setIsPlaying(false);
        if (restart) { process(t,64); runBlock(t); }
        head.info.setIsPlaying(true);
        if (controller) t.set("Band 12 Gain",.65f);
        else std::thread([&]{ param.setValueNotifyingHost(.65f); }).join();
        double energy=0;
        MemoryBlock saved;
        for (int b=0;b<96;++b)
        {
            head.info.setTimeInSamples(64*b);
            for (int j=0;j<64;++j)
                for (int ch=0;ch<2;++ch) t.buf.setSample(ch,j,float(.01*sin(tau*j/64)));
            runBlock(t);
            if (b==0) t.fx->getStateInformation(saved);
            if (b>=80) for (int j=0;j<64;++j) energy+=square(double(t.buf.getSample(0,j)));
        }
        Fixture copy(host,48000,64);
        copy.fx->setStateInformation(saved.getData(),int(saved.getSize()));
        const auto db=10*log10(energy/(16*64*.00005));
        const auto restored=60*copy.param("Band 12 Gain").getValue()-30;
        cout<<"VST3 controller="<<controller<<" restart="<<restart<<" measured="<<db<<" restored="<<restored<<endl;
        require(abs(db-9)<.01 && abs(restored-3)<.001,"VST3 transport mismatch");
        t.fx->setPlayHead(nullptr);
    }
}
}
