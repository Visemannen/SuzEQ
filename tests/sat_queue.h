#pragma once

namespace SatTiming
{
struct Points
{
    std::vector<std::pair<int,double>> events;
    int getPointCount() const { return int(events.size()); }
    int getPoint(int i,int& offset,double& value) const
    {
        offset=events.at(i).first;
        value=events.at(i).second;
        return value<0 ? 1 : 0;
    }
};

auto xml(Processor& p)
{
    juce::MemoryBlock data;
    p.getStateInformation(data);
    return Processor::getXmlFromBinary(data.getData(),int(data.getSize()));
}

void restore(Processor& p,juce::XmlElement& state,bool valid)
{
    juce::MemoryBlock data;
    Processor::copyXmlToBinary(state,data);
    const auto epoch=p.getRestoreEpoch();
    p.setStateInformation(data.getData(),int(data.getSize()));
    require((p.getRestoreEpoch()!=epoch)==valid,"unexpected SAT state acceptance");
}

void audio(int order,int block,bool offline,bool dense)
{
    constexpr int n=513;
    LiveChecks::Playing head;
    head.running=!offline;
    Processor p,ref,legacy,oldRef;
    for (auto* engine : {&p,&ref,&legacy,&oldRef})
    {
        SatPosition::init(*engine,order,false,1000,block);
        engine->setNonRealtime(offline);
        engine->setPlayHead(&head);
    }
    auto state=xml(p);
    require(state->getStringAttribute("satTiming")=="1","missing new SAT mode");
    // Keep the full exact, direct-switch oracle for pre-blend 1.1 projects.
    require(state->getStringAttribute("satBlend")=="1","missing SAT blend on new sound");
    state->removeAttribute("satBlend");
    restore(p,*state,true);
    restore(ref,*state,true);
    state->removeAttribute("satTiming");
    restore(legacy,*state,true);
    restore(oldRef,*state,true);
    Points points;
    if (dense)
    {
        for (int i=0;i<n;++i) points.events.emplace_back(i,(i+1)%2);
    }
    else points.events={{31,0},{32,1},{160,0},{287,0},{288,1},{416,0},{511,0}};

    Buffer x(2,n);
    SatPosition::tone(x,1000);
    Buffer y(x),z(x),w(x);
    juce::MidiBuffer midi;
    SuzEQ::SatQueue queue;
    queue.bind(&points,false);
    for (auto* engine : {&p,&legacy,&oldRef})
        SatPosition::automate(*engine,dense);
    {
        SuzEQ::SatQueue::Scope scope(queue);
        p.processBlock(x,midi);
        legacy.processBlock(z,midi);
    }
    oldRef.processBlock(w,midi);
    // Independent reference: one call per interval at the working rate.
    // Preserve outer IIR block boundaries (JUCE snaps tiny states to zero
    // after each up/down call, including at the first sample of a cold start).
    const int factor=1<<order;
    ref.setOversamplingOrder(0);
    ref.prepareToPlay(48000.0*factor,n*factor);
    using OS=juce::dsp::Oversampling<float>;
    OS os(2,size_t(order),OS::filterHalfBandPolyphaseIIR);
    os.initProcessing(size_t(block));
    bool pre=false;
    for (int base=0;base<n;base+=block)
    {
        int length=std::min(block,n-base);
        Buffer view(y.getArrayOfWritePointers(),2,base,length);
        juce::dsp::AudioBlock<float> input(view);
        auto up=os.processSamplesUp(input);
        float* channels[]={up.getChannelPointer(0),up.getChannelPointer(1)};
        int start=base;
        auto render=[&](int end)
        {
            if (end==start) return;
            SatPosition::automate(ref,pre);
            Buffer part(channels,2,(start-base)*factor,(end-start)*factor);
            ref.processBlock(part,midi);
            start=end;
        };
        for (auto [at,v] : points.events)
            if (at>=base && at<base+length)
            {
                render(at);
                pre=v!=0;
            }
        render(base+length);
        os.processSamplesDown(input);
    }
    float change=0;
    for (int c=0;c<2;++c)
    for (int i=0;i<n;++i)
    {
        if (x.getSample(c,i)!=y.getSample(c,i))
            std::cerr<<"SAT failure order "<<order<<" block "<<block<<" offline "<<offline
                     <<" dense "<<dense<<" frame "<<i<<" actual "<<x.getSample(c,i)
                     <<" expected "<<y.getSample(c,i)<<" delta "<<x.getSample(c,i)-y.getSample(c,i)<<'\n';
        require(x.getSample(c,i)==y.getSample(c,i),"sample timing differs from separate calls");
        require(z.getSample(c,i)==w.getSample(c,i),"old project timing changed");
        change=std::max(change,std::abs(x.getSample(c,i)-z.getSample(c,i)));
    }
    require(change>.001f,"in-block SAT changes inaudible");
    LiveChecks::roundTrip(p,ref);
    LiveChecks::roundTrip(legacy,oldRef);
    require(xml(ref)->getStringAttribute("satTiming")=="1" && !xml(oldRef)->hasAttribute("satTiming"),
            "SAT timing mode changed after save");
    require(!xml(ref)->hasAttribute("satBlend") && !xml(oldRef)->hasAttribute("satBlend"),
            "old sound silently upgraded to SAT blend");
    for (auto* engine : {&ref,&oldRef})
        require(engine->getAPVTS().getRawParameterValue("sat_pos")->load()==0,"SAT base overwritten");
}

void start()
{
    // Some hosts prepare the fresh insert before handing over the old song.
    // New initialisation must not leave new coefficients in the old ramp.
    for (bool original : {false,true})
    {
        Processor seed,early,late;
        set(seed,"b11_on",1);
        set(seed,"b11_freq",187);
        set(seed,"b11_gain",9);
        auto state=xml(seed);
        state->removeAttribute("directStart");
        if (original)
        {
            state->removeAttribute("dspRevision");
            state->removeAttribute("satTiming");
            state->deleteAllChildElementsWithTagName("Snapshots");
        }
        restore(early,*state,true);
        early.prepareToPlay(48000,512);
        late.prepareToPlay(48000,512);
        restore(late,*state,true);
        Buffer a(2,512);
        SatPosition::tone(a,187);
        Buffer b(a);
        juce::MidiBuffer midi;
        early.processBlock(a,midi);
        late.processBlock(b,midi);
        for (int c=0;c<2;++c)
        for (int i=0;i<512;++i)
            require(a.getSample(c,i)==b.getSample(c,i),"prepare leaked into previous EQ start");
    }
    for (int order=0;order<=4;++order)
    for (bool pre : {false,true})
    {
        Processor cold,warm,previous;
        SatPosition::init(cold,order,pre,187,512);
        LiveChecks::roundTrip(cold,warm);
        auto state=xml(cold);
        require(state->getIntAttribute("directStart")==1,"missing direct EQ start");
        state->removeAttribute("directStart");
        restore(previous,*state,true);
        require(!xml(previous)->hasAttribute("directStart"),"previous sound silently upgraded");
        warm.prepareToPlay(48000,512);
        previous.prepareToPlay(48000,512);
        juce::MidiBuffer midi;
        Buffer silence(2,512);
        for (int i=0;i<6;++i)
        {
            silence.clear();
            warm.processBlock(silence,midi);
        }
        Buffer x(2,512);
        SatPosition::tone(x,187);
        Buffer y(x),z(x);
        cold.processBlock(x,midi);
        warm.processBlock(y,midi);
        previous.processBlock(z,midi);
        float delta=0;
        for (int c=0;c<2;++c)
        for (int i=0;i<512;++i)
        {
            require(x.getSample(c,i)==y.getSample(c,i),"first EQ block differs after silence");
            delta=std::max(delta,std::abs(x.getSample(c,i)-z.getSample(c,i)));
        }
        require(delta>.001f,"did not exercise previous start");
    }
    std::cout<<"PASS 10 direct EQ starts, identical cold and warmed, preserved previous ramp\n";
}

void run()
{
    start();
    Points points{{{-1,1},{0,1},{1,-1},{2,2},{3,NAN},{4,0},{4,1},{5,0},{8,1}}};
    SuzEQ::SatQueue queue,empty;
    queue.bind(&points,false);
    {
        SuzEQ::SatQueue::Scope scope(queue);
        { SuzEQ::SatQueue::Scope nested(empty); require(!SuzEQ::SatQueue::active,"leaked outer queue"); }
        require(SuzEQ::SatQueue::active==&queue,"lost outer queue");
    }
    require(!SuzEQ::SatQueue::active,"leaked queue");
    SuzEQ::SatCursor cursor(&queue,false);
    std::string modes;
    for (int n : {4,1,3})
        cursor.run(n,[&](int,int count,bool pre){ modes.append(count,pre?'1':'0'); });
    require(modes=="11111000","invalid queue handling");
    Processor p;
    auto state=xml(p);
    state->setAttribute("satTiming","2");
    restore(p,*state,false);
    for (int order=0;order<=4;++order)
    for (int block : {127,513})
    for (bool offline : {false,true})
    for (bool dense : {false,true})
        audio(order,block,offline,dense);
    std::cout<<"PASS 40 SAT queue renders, 1x-16x, 513 events, split blocks, legacy timing and saved bases\n";
}
}
