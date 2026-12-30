#pragma once
namespace ProtectionChecks
{
using Guard=SuzEQ::OutputProtection;
using Phase=Guard::Phase;
inline void flat(Processor& p,int rate=48000,int block=127)
{
    p.setOversamplingOrder(0);
    set(p,"sat_on",0);
    for (int i=0;i<24;++i) set(p,("b"+std::to_string(i)+"_on").c_str(),0);
    p.prepareToPlay(rate,block);
}

inline void fill(Buffer& x, float value)
{
    for (int i=0;i<x.getNumSamples();++i)
    {
        x.setSample(0,i,value);
        x.setSample(1,i,-value);
    }
}

inline void bursts()
{
    int trials=0;
    for (int size : {1,17,64,127,128,257,512,1024})
    for (int offset : {0,size-1,size,size+1,2*size-1})
    for (int channel : {0,1})
    for (float fault : {100.f,-100.f,std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()})
    {
        Processor p;
        flat(p,48000,size);
        juce::MidiBuffer midi;
        Buffer x(2,2*size+1);
        fill(x,.125f);
        x.setSample(channel,offset,fault);
        p.processBlock(x,midi);
        auto state=p.getEQProcessor().outputProtection().status();
        require(state.muted() && state.event()==1 && state.numerical()==(std::abs(fault)>100),
                "fault missing or misidentified");
        for (int i=0;i<x.getNumSamples();++i)
        for (int c=0;c<2;++c)
            require(x.getSample(c,i)==(i>=offset ? 0.f : c==0 ? .125f : -.125f),"wrong stop position");
        ++trials;
    }
    std::cout<<"PASS "<<trials<<" stereo stops, split buffers, exact first sample, both polarities\n";
}

inline void levels()
{
    Processor p;
    flat(p);
    auto& guard=p.getEQProcessor().outputProtection();
    juce::MidiBuffer midi;
    for (float v : {0.f,1.f,std::nextafter(1.f,2.f),8.f,std::nextafter(Guard::stopLevel,0.f),
                    Guard::stopLevel,std::nextafter(Guard::stopLevel,20.f)})
    {
        Buffer x(2,65);
        fill(x,v);
        auto count=guard.warnings();
        p.processBlock(x,midi);
        const bool trip=v>Guard::stopLevel;
        require(guard.status().muted()==trip && (guard.warnings()!=count)==(v>1.f && !trip),
                "warning or stop boundary");
        for (int i=0;i<65;++i)
            require(x.getSample(0,i)==(trip?0.f:v) && x.getSample(1,i)==(trip?0.f:-v),"level coloured");
    }
    // Output trim must be included in the decision, even with no editor.
    for (float trim : {-24.f,24.f})
    {
        Processor q;
        flat(q);
        set(q,"out_gain",trim);
        Buffer x(2,2000);
        x.clear();
        q.processBlock(x,midi);
        fill(x,trim>0?2.f:32.f);
        q.processBlock(x,midi);
        auto& control=q.getEQProcessor().outputProtection();
        require(control.status().muted()==(trim>0),"stop not measured after output gain");
        if (trim<0) require(control.warnings() && std::abs(x.getSample(0,0)-2.01906f)<.001f,
                           "safe attenuated output changed");
    }
    std::cout<<"PASS exact 0 and +24 dB boundaries, warning only, final gain placement\n";
}

inline void recovery()
{
    for (int rate : {44100,48000,96000,192000})
    for (int size : {1,127,1024})
    {
        Processor p;
        flat(p,rate,size);
        auto& guard=p.getEQProcessor().outputProtection();
        juce::MidiBuffer midi;
        auto feed=[&](int n,float value,bool silent=true)
        {
            Buffer x(2,n);
            fill(x,value);
            p.processBlock(x,midi);
            if (silent)
                for (int ch=0;ch<2;++ch) for (int i=0;i<n;++i)
                    require(x.getSample(ch,i)==0,"unapproved restart");
            return x;
        };
        p.setNonRealtime(true);
        feed(1,32);
        p.setNonRealtime(false);
        require(guard.status().offline(),"missed offline mute");
        p.releaseResources();
        p.prepareToPlay(rate,size);
        feed(rate,0);
        require(guard.status().phase()==Phase::waiting,"silence armed reset");
        guard.requestResume(guard.status());
        feed(rate/4-1,.125f);
        require(guard.status().phase()==Phase::checking,"short proof");
        feed(1,.125f);
        auto stale=guard.status();
        require(stale.phase()==Phase::ready,"valid recovery rejected");
        feed(1,1.01f);
        feed(rate/4,.125f);
        guard.requestResume(stale);
        feed(20,.125f);
        require(guard.status().phase()==Phase::ready,"stale request used");
        guard.requestResume(guard.status());
        feed(1,32);
        feed(rate/4,.125f);
        guard.requestResume(guard.status());
        feed(1,.125f);
        require(guard.status().phase()==Phase::fading,"missing fade");
        feed(1,2.f);
        require(guard.status().muted(),"level jump during fade");
        feed(rate/4,.125f);
        guard.requestResume(guard.status());
        auto x=feed(rate/20+1,.125f,false);
        for (int i=0;i<x.getNumSamples();++i)
        {
            const double t=std::min(1.,double(i)/(rate/20-1));
            require(std::abs(x.getSample(0,i)-.125*t*t*(3-2*t))<.0000001 &&
                    x.getSample(1,i)==-x.getSample(0,i),"stereo fade mismatch");
        }
        require(guard.status().phase()==Phase::active && guard.status().offline(),"lost event after resume");
    }
    std::cout<<"PASS 12 recovery sequences, silence, reprepare, offline history, stale Resume and 50 ms fade\n";
}

inline void sparseAudio()
{
    Processor p;
    flat(p);
    auto& guard=p.getEQProcessor().outputProtection();
    juce::MidiBuffer midi;
    auto muted=[&](int n,float value)
    {
        Buffer x(2,n);
        fill(x,value);
        p.processBlock(x,midi);
        for (int ch=0;ch<2;++ch) for (int i=0;i<n;++i)
            require(x.getSample(ch,i)==0,"unwanted output during sparse recovery");
        return guard.status();
    };
    muted(1,20.f);
    muted(1,.125f);
    require(muted(12000,0).phase()!=Phase::ready,"one sample armed restart");
    muted(48000,0);
    muted(480,.125f);
    auto ready=muted(23520,0);
    require(ready.phase()==Phase::ready,"percussion cannot resume");
    guard.requestResume(ready);
    require(muted(512,0).phase()==Phase::armed,"fade was spent in silence");
    require(muted(48000,0).phase()==Phase::waiting,"stale silent restart remained armed");
    muted(480,.125f);
    ready=muted(23520,0);
    guard.requestResume(ready);
    muted(512,0);
    muted(1,2.f);
    require(guard.status().phase()==Phase::high,"loud returning hit after silence");
    muted(480,.125f);
    ready=muted(23520,0);
    guard.requestResume(ready);
    muted(512,0);
    muted(1,.125f);
    require(guard.status().phase()==Phase::fading,"no fade on returning drum hit");
    std::cout<<"PASS sparse hits, timeout, renewed overload and fade on return\n";
}

inline void changesWhileMuted()
{
    using namespace LiveChecks;
    Playing head;
    Processor p;
    flat(p);
    auto& guard=p.getEQProcessor().outputProtection();
    juce::MidiBuffer midi;
    Buffer x(2,257);
    fill(x,32);
    p.processBlock(x,midi);
    require(edit(p,[](Bank& b){return b.lock('A',true);}),"lock for protection");
    p.setPlayHead(&head);
    for (int k=0;k<200;++k)
    {
        if (k%20==0)
        {
            choose(p,(k/20)%2 ? 'A':'B');
            p.setOversamplingOrder(k/40);
        }
        set(p,"b11_gain",float((k%19)-9));
        set(p,"sat_on",float((k/10)%2));
        set(p,"sat_pos",float((k/5)%2));
        fill(x,.04f);
        p.processBlock(x,midi);
        require(guard.status().muted(),"automation or snapshot cleared stop");
        for (int ch=0;ch<2;++ch) for (int i=0;i<257;++i)
            require(x.getSample(ch,i)==0,"muted automation leaked");
    }
    p.setPlayHead(nullptr);
    require(p.snapshotView().locked('A'),"snapshot lock lost");
    std::cout<<"PASS 200 muted blocks with automation, locked snapshot, 1x-16x and SAT changes\n";
}

inline void editor()
{
    using namespace juce;
    Processor p,copy;
    flat(p);
    auto& guard=p.getEQProcessor().outputProtection();
    MidiBuffer midi;
    Buffer x(2,512);
    auto pump=[]
    {
        // The first synchronous dispatch also starts JUCE's timer service.
        for (int i=0;i<10;++i) { Timer::callPendingTimersSynchronously(); Thread::sleep(20); }
    };
    auto open=[&]
    {
        std::unique_ptr<AudioProcessorEditor> ui(p.createEditor());
        ui->setVisible(true);
        ui->setSize(912,380);
        return ui;
    };
    auto ui=open();
    auto& label=child<Label>(*ui,"outputStatus");
    const auto bounds=child<EQGraphComponent>(*ui).getBounds();
    fill(x,2);
    p.processBlock(x,midi);
    pump();
    LayoutAudit::render(*ui,"Protection-warning");
    require(label.getText()=="OUT > 0 dB" && !child<OutputNotice>(*ui).isVisible(),"missing output warning");
    ui.reset();
    MemoryBlock before,after;
    p.getStateInformation(before);
    p.setNonRealtime(true);
    fill(x,50);
    p.processBlock(x,midi);
    p.setNonRealtime(false);
    LiveChecks::roundTrip(p,copy);
    require(guard.status().muted() && !copy.getEQProcessor().outputProtection().status().muted(),
            "protection saved into project");
    ui=open();
    auto& notice=child<OutputNotice>(*ui);
    auto& action=child<TextButton>(notice,"resumeOutput");
    require(notice.isVisible() && !action.isEnabled() && notice.getTitle().contains("Check export"),
            "hidden editor lost mute");
    require(child<EQGraphComponent>(*ui).getBounds()==bounds,"stop shifted graph");
    LayoutAudit::render(*ui,"Protection-compact");
    GestureCounter events;
    for (auto* param:p.getParameters()) param->addListener(&events);
    auto& menu=child<ComboBox>(*ui,"skin");
    int checks=0;
    for (int id=1;id<=6;++id)
    {
        menu.setSelectedId(id,sendNotificationSync);
        for (int w : {912,940,1600})
        for (bool panel : {false,true})
        {
            ui->setSize(w,w==912 ? 380 : w==940 ? 520 : 900);
            if (child<SnapshotPanel>(*ui).isVisible()!=panel) click(*ui,"Snapshots");
            auto graph=child<EQGraphComponent>(*ui).getBounds();
            for (float scale : {1.f,1.25f,1.5f,1.75f,2.f,3.f})
            {
                ui->setScaleFactor(scale);
                for (int step=0;step<4;++step)
                {
                    if (step==1 || step==3) click(notice,"Move");
                    if (step==2) click(notice,"Details");
                    require(graph.contains(notice.getBounds()) && child<EQGraphComponent>(*ui).getBounds()==graph,
                            "notice overflow or layout shift");
                    for (auto* b:notice.getChildren())
                    {
                        const auto pt=ui->getLocalPoint(b,b->getLocalBounds().getCentre());
                        require(notice.getLocalBounds().contains(b->getBounds()) &&
                                ui->getComponentAt(pt)==b,"notice target hidden");
                        ++checks;
                    }
                    if (scale==1 && step==3 && panel && w==912)
                        LayoutAudit::render(*ui,"Protection-"+menu.getText());
                }
                click(notice,"Less");
            }
        }
    }
    ui->setScaleFactor(1);
    for (int k=0;k<32;++k) { fill(x,.1f); p.processBlock(x,midi); }
    pump();
    require(action.isEnabled() && action.getButtonText()=="Resume","resume not offered");
    click(notice,"Resume");
    for (int k=0;k<8;++k) { fill(x,.1f); p.processBlock(x,midi); }
    pump();
    require(!guard.status().muted() && action.getButtonText()=="Close","resume action");
    click(notice,"Close");
    require(!notice.isVisible(),"notice not dismissed");
    for (auto* param:p.getParameters()) param->removeListener(&events);
    p.getStateInformation(after);
    require(before==after && !events.changes && !events.starts && !events.ends,"notice wrote state or automation");
    ui.reset();
    ui=open();
    require(!child<OutputNotice>(*ui).isVisible(),"dismissed notice returned");
    fill(x,50);
    p.processBlock(x,midi);
    pump();
    require(child<OutputNotice>(*ui).isVisible(),"new fault after dismissal hidden");
    std::cout<<"PASS "<<checks<<" notice button centres, 6 skins, compact and details, move, warning, offline, reopen, resume, unchanged session\n";
}

inline void run()
{
    levels();
    bursts();
    recovery();
    sparseAudio();
    changesWhileMuted();
    require(SignalIntegrity::stacked()==0,"extreme stack failed");
    editor();
}
}
