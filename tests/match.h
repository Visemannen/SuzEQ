#pragma once
struct MatchChecks
{
    using Editor=SuzEQAudioProcessorEditor;
    using Engine=SuzEQ::MatchLevel;
    // On a neutral path an edit invalidates preview. During the return
    // crossfade BOTH sides must follow the same sample-by-sample Output ramp.
    static void outputEdit()
    {
        juce::MidiBuffer midi;
        double worst=0;
        for(int size:{1,64,127,512,1024}) for(float db:{-18.f,12.f})
        {
            Processor p,ref;
            for(auto* q:{&p,&ref}) q->prepareToPlay(48000,size);
            auto& m=p.getEQProcessor().matchLevel();
            m.select(m.revision(),Engine::input);
            for(int j=0;j<2;++j)
            {
                if(j) for(auto* q:{&p,&ref}) set(*q,"out_gain",db);
                Buffer a(2,1200);
                for(int c=0;c<2;++c) std::fill_n(a.getWritePointer(c),1200,c?-.075f:.1f);
                Buffer b(a);
                p.processBlock(a,midi);
                ref.processBlock(b,midi);
                for(int c=0;c<2;++c) for(int i=0;i<1200;++i)
                    worst=std::max(worst,std::abs(double(a.getSample(c,i))-b.getSample(c,i)));
            }
            std::cout<<"Match Output "<<size<<" "<<db<<" cumulative max "<<worst<<"\n";
        }
        require(worst<2.e-6,"Output jump leaving Match input");
    }
    static void peer(Editor& e)
    {
        e.setVisible(true);
        e.showMatch(true);
        auto& pane=e.match;
        auto& processor=e.audioProcessor;
        require(pane.isShowing(),"native Match level");
        pane.start();
        juce::MidiBuffer midi;
        auto signal=SignalLab::stimulus(512,48000);
        for(int j=0;j<288;++j)
        {
            Buffer b(signal);
            processor.processBlock(b,midi);
        }
        for(int i=0;i<1000 && !pane.ready;++i)pane.timerCallback();
        require(pane.ready,"no native match result");
        pane.preview.onClick();pane.compare.onClick();
        pane.timerCallback();
        require(pane.listening && pane.reference,"no native input audition");
        e.setVisible(false);
        pane.timerCallback();
        require(!pane.listening && !pane.isTimerRunning() && !pane.engine.requested(),"hidden Match preview");
        std::cout<<"PASS native Match level, result, input and hide\n";
    }

    static void signal(bool linear=false)
    {
        juce::MidiBuffer midi;
        for(int channels:{1,2})for(int order=0;order<=4;++order)
        {
            Processor p,q;
            for(auto* a:{&p,&q})
            {
                if(channels==1)a->setPlayConfigDetails(1,1,48000,64);
                a->setOversampling(order,linear,a->getRestoreEpoch());
                set(*a,"out_gain",-6);
                set(*a,"b11_gain",6);
                set(*a,"b11_freq",1000);
                a->prepareToPlay(48000,64);
            }
            auto& m=p.getEQProcessor().matchLevel();
            const auto token=m.revision();
            const int delay=p.getLatencySamples();
            require(delay==q.getLatencySamples() && m.capture.start(48000,delay,1<<order),"match request");
            m.select(token,Engine::measuring);
            int pos=0;
            auto sample=[](int i,int c){return float((c?-.1:.1)*std::sin(SignalLab::tau*i/48));};
            auto run=[&](int size,int mode)
            {
                Buffer x(channels,size);
                for(int c=0;c<channels;++c)for(int i=0;i<size;++i)x.setSample(c,i,sample(pos+i,c));
                Buffer y(x);
                p.processBlock(x,midi);
                q.processBlock(y,midi);
                for(int c=0;c<channels;++c)for(int i=0;i<size;++i)
                {
                    if(mode==0)require(x.getSample(c,i)==y.getSample(c,i),"match capture changed audio");
                    if(mode==1)require(std::abs(x.getSample(c,i)-sample(pos+i-delay,c)*std::pow(10.,-.6))<1.e-6,"match dry delay or gain");
                    if(mode==2)require(std::abs(x.getSample(c,i)-y.getSample(c,i)*std::pow(10.,-.3))<1.e-6,"processed trim");
                }
                pos+=size;
            };
            for(int j=0;j<562;++j)run(257,0);
            auto take=m.capture.collect();
            require(take && !take->interrupted && take->mono==(channels==1),"incomplete take");
            SuzEQ::MatchAnalysis a(std::move(take));
            while(!a.advance()){}
            require(a.valid && std::abs(a.input+(channels==1?23.01:20.))<.06 &&
                    std::abs(a.processed-a.input-6)<.02,"K weighting or manual gain in tap");
            m.select(token,Engine::processed,-6);
            run(800,-1);run(1000,2);
            m.select(token,Engine::input,6);
            run(800,-1);
            for(int size:{1,3,7,128,513})run(size,1);
            p.setNonRealtime(true);
            run(512,0);
            p.setNonRealtime(false);
            run(512,0);
            require(m.revision()!=token,"offline preview survived");
            m.select(m.revision(),Engine::input,3);
            run(900,-1);m.stop();run(800,-1);run(1024,0);
            require(!m.requested(),"match fade never ended");
        }
        {
            Processor p;
            p.prepareToPlay(48000,64);
            auto& m=p.getEQProcessor().matchLevel();
            m.select(m.revision(),Engine::processed,-24);
            Buffer b(2,1024);b.clear();
            b.setSample(0,1000,18.f);
            p.processBlock(b,midi);
            require(p.getEQProcessor().outputProtection().status().muted(),"preview masked protection");
        }
        for(int rate:{44100,48000,88200,96000,192000})
        {
            auto take=std::make_unique<SuzEQ::ChangeCapture::Take>(rate,0,1,0);
            for(int i=0;i<take->frames;++i)
            {
                double x=.1*std::sin(SignalLab::tau*1000*i/rate);
                for(int c=0;c<2;++c)
                {
                    take->audio.setSample(c,i,float(x));
                    take->audio.setSample(c+2,i,float(.5*x+(rate>48000?.25*std::sin(SignalLab::tau*30000*i/rate):0)));
                }
            }
            SuzEQ::MatchAnalysis a(std::move(take));
            while(!a.advance()){}
            require(a.valid && std::abs(a.input+20)<.07 && std::abs(a.processed-a.input+6.0206)<.02,"rate calibration");
        }
        SuzEQ::MatchAnalysis quiet(std::make_unique<SuzEQ::ChangeCapture::Take>(48000,0,1,0));
        while(!quiet.advance()){}
        require(!quiet.valid,"silence matched");
        std::cout<<"PASS Match level, capture, input delay, manual Output, fades, export, silence, five rates and factors\n";
    }

    static void editor(bool images)
    {
        using namespace juce;
        Processor p;
        set(p,"b11_freq",1000);set(p,"b11_gain",6);
        p.prepareToPlay(48000,128);
        auto e=std::make_unique<Editor>(p);
        e->setVisible(true);
        auto& pane=e->match;
        auto& m=p.getEQProcessor().matchLevel();
        auto folder=File::getCurrentWorkingDirectory().getChildFile("out/reports/match");
        if(images)require(folder.createDirectory().wasOk(),"match images");
        MemoryBlock before,after;
        p.getStateInformation(before);
        auto initial=e->eqGraph.getBounds();
        e->matchButton.onClick();
        require(pane.isVisible() && !m.requested(),"match idle");
        pane.measure.onClick();
        MidiBuffer midi;
        for(int j=0;j<1125;++j)
        {
            Buffer b(2,128);
            for(int c=0;c<2;++c)for(int i=0;i<128;++i)
                b.setSample(c,i,float(.1*std::sin(SignalLab::tau*(128*j+i)/48)));
            p.processBlock(b,midi);
        }
        for(int i=0;i<1000 && !pane.ready;++i)pane.advance();
        require(pane.ready && !pane.listening && !m.requested(),"match report");
        for(int id=1;id<=6;++id)
        {
            e->skinMenu.setSelectedId(id,sendNotificationSync);
            for(int w:{912,940,947,948,1000,1200,1600})
            {
                e->setSize(w,w==912?380:520);
                require(!e->matchButton.getBounds().intersects(e->slotMenu.getBounds()) &&
                        e->matchButton.getRight()<e->freezeButton.getX() && e->eqGraph.getWidth()>=600 &&
                        pane.getHeight()>=209 && pane.getBounds().getX()>=e->eqGraph.getRight(),"match layout");
                for(auto* ctl:{&pane.measure,&pane.preview,&pane.compare})
                    require(pane.getLocalBounds().contains(ctl->getBounds()) && ctl->isVisible(),"match control bounds");
                if(images && (w==912 || w==1200))
                {
                    CurveAudit::tick();
                    auto image=e->createComponentSnapshot(e->getLocalBounds());
                    MemoryOutputStream data;
                    require(PNGImageFormat().writeImageToStream(image,data)
                         && folder.getChildFile(e->skinMenu.getText()+"-"+String(w)+".png")
                             .replaceWithData(data.getData(),data.getDataSize()),"match screenshot");
                }
            }
        }
        pane.preview.onClick();pane.compare.onClick();
        require(pane.listening && pane.reference && m.requested(),"audition");
        e->showChanges(true);
        require(!pane.isVisible() && !m.requested(),"overlap with Changes");
        e->showChanges(false);
        e->setSize(initial.getWidth()+20,initial.getHeight()+171);
        require(e->eqGraph.getBounds()==initial,"match graph width");
        p.getStateInformation(after);
        require(before==after,"audition changed project");
        e->showMatch(true);pane.start();
        set(p,"sat_drive",12);
        pane.advance();
        require(!pane.running && !m.requested(),"stale match");
        pane.start();
        e->showSaturation(true);
        require(!pane.isVisible() && !m.requested(),"match under SAT");
        e->showMatch(true);pane.start();
        p.setOversamplingOrder(2);
        pane.advance();
        require(!pane.running && !m.requested(),"stale sample rate");
        pane.start();e->showSnapshots(true);
        require(!pane.isVisible() && !m.requested(),"match under snapshots");
        e->showMatch(true);
        pane.start();e.reset();
        require(!m.requested() && !m.capture.requested(),"close while measuring");
        std::cout<<"PASS Match level in six styles, seven sizes, switching, invalidation and saved state\n";
    }
};
