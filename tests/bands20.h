#pragma once
struct Band20Checks
{
    using Map=SuzEQ::BandChannels;
    static constexpr int n=257;
    static void configure(Processor& p,int lane,int order=0,bool linear=false,int type=0)
    {
        set(p,"b11_on",1);set(p,"b11_freq",1500);set(p,"b11_gain",6);
        set(p,"b11_q",2);set(p,"b11_type",float(type));
        require(p.setBandChannel(11,lane,p.getRestoreEpoch()),"channel selection");
        p.setOversampling(order,linear,p.getRestoreEpoch());
        p.prepareToPlay(48000,64);
    }
    static void signal(Buffer& buf,int k,int parity=0)
    {
        for(int i=0;i<buf.getNumSamples();++i)
        {
            const double t=juce::MathConstants<double>::twoPi*(k*buf.getNumSamples()+i)/48000.;
            const float m=float(.03*std::sin(1500*t)),s=float(.02*std::sin(750*t));
            buf.setSample(0,i,parity?m:m+s);
            buf.setSample(1,i,parity?m*parity:m-s);
        }
    }
    static void audio()
    {
        juce::MidiBuffer midi;
        Buffer a(2,n),b(2,n),c(2,n);
        double error=0;
        int cases=0;
        for(int mode=0;mode<9;++mode)for(int lane:{1,2})
        {
            Processor placed,full,flat;
            const auto os=mode>4?mode-4:mode;
            configure(placed,lane,os,mode>4);
            configure(full,0,os,mode>4);
            flat.setOversampling(os,mode>4,flat.getRestoreEpoch());flat.prepareToPlay(48000,64);
            const int delay=full.getLatencySamples();
            require(placed.getLatencySamples()==delay,"M/S latency");
            for(int k=0;k<12;++k)
            {
                signal(a,k);b.makeCopyOf(a);c.makeCopyOf(a);
                placed.processBlock(a,midi);full.processBlock(b,midi);flat.processBlock(c,midi);
                for(int i=0;i<n;++i)for(int sign:{1,-1})
                {
                    const auto component=[&](auto& buf){return buf.getSample(0,i)+sign*buf.getSample(1,i);};
                    const double expected=component(lane==(sign==1?1:2)?b:c);
                    error=std::max(error,std::abs(component(a)-expected));
                }
            }
            require(error<2.e-5,"unexpected M/S response or leakage");
            // Listen to the component absent from this input. The dry path
            // should return to exactly the same state on offline render.
            Processor twin;
            configure(twin,lane,os,mode>4);
            for(int k=0;k<12;++k){signal(b,k);twin.processBlock(b,midi);}
            auto& listen=placed.getEQProcessor().bandSolo();
            listen.start(11,1500);
            for(int k=0;k<6;++k)
            {
                signal(a,k,lane==1?-1:1);b.makeCopyOf(a);
                placed.processBlock(a,midi);twin.processBlock(b,midi);
            }
            require(a.getMagnitude(0,n)<.00001f && placed.getLatencySamples()==delay,"solo rejected component");
            placed.setNonRealtime(true);twin.setNonRealtime(true);
            signal(a,7);b.makeCopyOf(a);
            placed.processBlock(a,midi);twin.processBlock(b,midi);
            for(int ch=0;ch<2;++ch)
                require(!std::memcmp(a.getReadPointer(ch),b.getReadPointer(ch),sizeof(float)*n),"solo reached offline output");
            require(listen.selected()<0,"offline solo not stopped");
            placed.setNonRealtime(false);
            listen.start(11,1500);
            for(int k=0;k<8;++k){signal(a,k,lane==1?1:-1);placed.processBlock(a,midi);}
            require(a.getRMSLevel(0,0,n)>.019f && a.getRMSLevel(0,0,n)<.023f &&
                    !std::memcmp(a.getReadPointer(0),a.getReadPointer(1),sizeof(float)*n),"solo missing or not centred");
            placed.processBlockBypassed(a,midi);
            require(listen.selected()<0,"bypassed solo");
            ++cases;
        }
        for(int type=0;type<8;++type)
        {
            Processor p;configure(p,2,0,false,type);
            auto& listen=p.getEQProcessor().bandSolo();
            listen.start(11,1500);
            for(int k=0;k<12;++k)
            {
                listen.start(11,k%2?20000.f:20.f);
                signal(a,k);p.processBlock(a,midi);
                require(std::isfinite(a.getMagnitude(0,n)) && a.getMagnitude(0,n)<.6f,"unstable solo sweep");
            }
            listen.stop();
            for(int k=0;k<4;++k){signal(a,k);p.processBlock(a,midi);}
            require(!listen.running(),"solo still running after fade");
        }
        std::cout<<"PASS "<<cases<<" M/S and Solo routes, 8 filter sweeps, max projection error "<<error<<"\n";
    }

    // Independent references use only stereo filters. Each reference omits
    // bands assigned to the opposite channel, including after a state load.
    static void mixedBank()
    {
        juce::MidiBuffer midi;
        double error=0;
        int cases=0;
        for (int type=0;type<8;++type)
        for (int order:{0,2,4})
        {
            Processor stored,mid,side,loaded;
            for (int i=0;i<24;++i)
            {
                const auto prefix="b"+std::to_string(i)+"_";
                const int lane=i%3;
                for (auto* p:{&stored,&mid,&side})
                {
                    bool omit=(p==&mid && lane==2) || (p==&side && lane==1);
                    set(*p,(prefix+"on").c_str(),omit?0.f:1.f);
                    set(*p,(prefix+"freq").c_str(),float(100+150*i));
                    set(*p,(prefix+"gain").c_str(),i%2?1.f:-1.f);
                    set(*p,(prefix+"type").c_str(),i==7 || i==11?float(type):0.f);
                }
                require(stored.setBandChannel(i,lane,stored.getRestoreEpoch()),"mixed band route");
            }
            LiveChecks::roundTrip(stored,loaded);
            require(stored.getEQProcessor().channels()==loaded.getEQProcessor().channels(),"24 routes lost");
            for (auto* p:{&loaded,&mid,&side})
            {
                p->setOversampling(order,order==2,p->getRestoreEpoch());
                p->prepareToPlay(order==4?96000.:44100.,64);
            }
            unsigned seed=765;
            Buffer a(2,n),b(2,n),c(2,n);
            for (int k=0;k<12;++k)
            {
                for (int ch=0;ch<2;++ch)
                    for (int i=0;i<n;++i)
                    {
                        seed=1664525u*seed+1013904223u;
                        a.setSample(ch,i,(int(seed>>16)-32768)*1.e-6f);
                    }
                b.makeCopyOf(a);c.makeCopyOf(a);
                loaded.processBlock(a,midi);mid.processBlock(b,midi);side.processBlock(c,midi);
                for (int i=0;i<n;++i)
                {
                    const double m=.5*(b.getSample(0,i)+b.getSample(1,i));
                    const double s=.5*(c.getSample(0,i)-c.getSample(1,i));
                    for (int ch=0;ch<2;++ch)
                    {
                        const double diff=a.getSample(ch,i)-(ch?m-s:m+s);
                        require(std::isfinite(diff) && std::abs(diff)<2.e-5,"mixed bank response");
                        error=std::max(error,std::abs(diff));
                    }
                }
            }
            ++cases;
        }
        std::cout<<"PASS "<<cases<<" recalled 24-band banks, independent Mid and Side references, max error "<<error<<"\n";
    }

    static void stateAndEditor(bool images)
    {
        using namespace juce;
        Processor p;configure(p,0);
        const auto lane=[&]{return Map::get(p.getEQProcessor().channels(),11);};
        auto edit=[&](auto action){return p.editSnapshots(action,p.getRestoreEpoch());};
        require(p.setBandChannel(11,2,p.getRestoreEpoch())&&lane()==2,"save side");
        require(edit([](auto& bank){return bank.undo();})&&lane()==0,"undo routing");
        require(edit([](auto& bank){return bank.redo();})&&lane()==2,"redo routing");
        Processor other;LiveChecks::roundTrip(p,other);
        require(Map::get(other.getEQProcessor().channels(),11)==2,"project channel");
        auto state=p.snapshotView().sound('A');
        auto xml=state.createXml();
        require(xml && SuzEQ::validPresetState(*xml,p.getAPVTS()),"channel preset");
        xml->setAttribute("bandChannels","MXS");
        require(!SuzEQ::validPresetState(*xml,p.getAPVTS()),"bad channels accepted");
        require(edit([](auto& bank){return bank.select('B');})&&lane()==0,"older snapshot channel");
        require(edit([](auto& bank){return bank.select('A');})&&lane()==2,"side recall");
        require(edit([](auto& bank){return bank.lock('A',true);})&&!p.setBandChannel(11,1,p.getRestoreEpoch()),"locked channel");
        require(edit([](auto& bank){return bank.lock('A',false);}),"unlock");
        set(p,"b7_on",1);set(p,"b7_freq",490);set(p,"b7_gain",-4);
        require(p.setBandChannel(7,1,p.getRestoreEpoch()),"mid selection");
        auto e=std::make_unique<SuzEQAudioProcessorEditor>(p);
        e->setVisible(true);
        auto& g=child<EQGraphComponent>(*e);
        GestureCounter events;
        for(auto* param:p.getParameters())param->addListener(&events);
        for(int skin=1;skin<=6;++skin)
        for(int w:{912,940,1600})
        {
            child<ComboBox>(*e,"skin").setSelectedId(skin,sendNotificationSync);
            e->setSize(w,w==912?380:w==940?520:900);
            g.setActiveBand(11);
            for(int k=0;k<24;++k)g.timerCallback();
            auto& node=*g.bandNodes[11];
            auto pt=node.getLocalBounds().toFloat().getCentre();
            const auto click=MouseEvent(Desktop::getInstance().getMainMouseSource(),pt,ModifierKeys::leftButtonModifier,1,0,0,0,0,&node,&node,Time::getCurrentTime(),pt,{},1,false);
            node.mouseDown(click);node.mouseUp(click);
            g.timerCallback();
            require(g.split && !g.secondTrace.isEmpty() && g.tools.isVisible() &&
                g.getLocalBounds().contains(g.tools.getBounds()) &&
                !g.tools.getBounds().intersects(g.bandNodes[11]->getBounds()),"channel tool placement");
            auto shot=[&](String suffix)
            {
                if(!images || (skin!=4 && skin!=1))return;
                MemoryOutputStream data;
                auto file=File::getCurrentWorkingDirectory().getChildFile("out/history-checks/band20-"+String(skin)+"-"+String(w)+suffix+".png");
                require(PNGImageFormat().writeImageToStream(e->createComponentSnapshot(e->getLocalBounds()),data)
                    && file.replaceWithData(data.getData(),data.getDataSize()),"channel image");
            };
            shot("");
            auto& listen=g.tools.solo;
            const auto from=Point<float>(47,12);
            const auto at=[&](int dx){return MouseEvent(Desktop::getInstance().getMainMouseSource(),
                from.translated(float(dx),0),ModifierKeys::leftButtonModifier,1,0,0,0,0,
                &listen,&listen,Time::getCurrentTime(),from,{},1,dx!=0);};
            listen.mouseDown(at(0));
            require(g.soloBand==11,"solo press");
            listen.mouseDrag(at(950));
            require(g.sweepHz==g.startHz,"unrelated cursor jump changed monitor");
            listen.mouseUp(at(1));
            require(g.soloBand<0,"stationary hold stayed active");
            listen.mouseDown(at(0));
            listen.mouseDrag(at(-10));
            require(g.sweepHz<g.startHz,"deliberate sweep did not start");
            listen.mouseDrag(at(-200));
            require(g.sweepHz<g.startHz*.5f,"sweep stopped outside button");
            listen.mouseDrag(at(-40));
            shot("-solo");
            require(e->keyPressed(KeyPress(KeyPress::escapeKey)) && g.soloBand<0 &&
                p.getEQProcessor().bandSolo().selected()<0,"Escape during sweep");
            g.toggleTools(11);
            g.tools.solo.start();g.tools.solo.finish(true);
            g.hideTools();
        }
        g.toggleTools(11);
        g.tools.lanes[1].onClick();g.timerCallback();
        require(lane()==1 && g.primaryLane==1 && g.tools.lanes[1].getToggleState(),"Mid button");
        g.tools.lanes[2].onClick();g.timerCallback();
        require(lane()==2 && g.primaryLane==2 && g.tools.lanes[2].getToggleState(),"Side button");
        g.hideTools();
        require(events.starts==0 && events.ends==0 && events.changes==0,"preview wrote automation");
        g.toggleTools(11);g.tools.solo.start();g.tools.solo.move(40);g.tools.solo.finish(true);
        require(events.starts==1 && events.ends==1 && events.changes==1,"sweep gesture count");
        g.tools.solo.start();e.reset();
        require(p.getEQProcessor().bandSolo().selected()<0,"solo after close");
        for(auto* param:p.getParameters())param->removeListener(&events);
        std::cout<<"PASS 18 band tool layouts, project and snapshot recall, history, lock and preview gestures\n";
    }
    static void stress()
    {
        LiveChecks::Playing transport;
        Processor p;configure(p,2);
        auto& listen=p.getEQProcessor().bandSolo();
        juce::MidiBuffer midi;
        Buffer a(2,257);
        p.setPlayHead(&transport);
        transport.recording=true;
        listen.start(11,1500); signal(a,0);p.processBlock(a,midi);
        require(listen.selected()<0 && !p.canSolo(),"recording leaked solo");
        p.setPlayHead(nullptr);
        Processor mono,stereo;
        for(auto* q:{&mono,&stereo})
        {
            auto layout=q->getBusesLayout();
            layout.inputBuses.set(0,juce::AudioChannelSet::mono());
            layout.outputBuses.set(0,juce::AudioChannelSet::mono());
            require(q->setBusesLayout(layout),"mono layout");
        }
        LiveChecks::roundTrip(p,mono);
        require(p.setBandChannel(11,0,p.getRestoreEpoch()),"base for mono");
        LiveChecks::roundTrip(p,stereo);
        for(auto* q:{&mono,&stereo})q->prepareToPlay(48000,64);
        Buffer b(1,257),c(1,257);
        signal(a,1);b.copyFrom(0,0,a,0,0,257);c.makeCopyOf(b);
        mono.processBlock(b,midi);stereo.processBlock(c,midi);
        require(!std::memcmp(b.getReadPointer(0),c.getReadPointer(0),257*sizeof(float)) &&
            Map::get(mono.getEQProcessor().channels(),11)==2 && !mono.setBandChannel(11,1,mono.getRestoreEpoch()),"mono route");
        for(int k=0;k<120;++k)
        {
            require(p.setBandChannel(11,k%3,p.getRestoreEpoch()),"repeated channel edit");
            set(p,"sat_on",1);set(p,"sat_pos",float(k%2));set(p,"sat_drive",18.f);
            set(p,"b11_type",float(k%8));
            signal(a,k);
            p.processBlock(a,midi);
            require(std::isfinite(a.getMagnitude(0,257)) && a.getMagnitude(0,257)<.5f,"route change peak");
        }
        std::cout<<"PASS recording cancellation, mono recall and 120 channel/SAT switches\n";
    }

    static void timing(int trial)
    {
        using namespace juce;
        for(int count:{1,8,24})for(int order:{0,2,4})
        for(int step=0;step<3;++step)
        {
            int mode=((trial<3?step:2-step)+trial)%3;
            Processor p;
            for(int i=0;i<count;++i)
            {
                auto k="b"+std::to_string(i)+"_";
                set(p,(k+"on").c_str(),1);set(p,(k+"gain").c_str(),i%2?-1.f:1.f);
                set(p,(k+"freq").c_str(),float(100+i*551));
                if(mode)require(p.setBandChannel(i,1+i%2,p.getRestoreEpoch()),"timing routes");
            }
            p.setOversamplingOrder(order);
            p.prepareToPlay(48000,64);
            MidiBuffer midi;Buffer data(2,64);
            if(mode==2)p.getEQProcessor().bandSolo().start(0,100);
            std::array<double,1024> times{};
            for(int i=-64;i<int(times.size());++i)
            {
                signal(data,i);
                const auto started=Time::getMillisecondCounterHiRes();
                p.processBlock(data,midi);
                const auto elapsed=1000*(Time::getMillisecondCounterHiRes()-started);
                if(i>=0)times[size_t(i)]=elapsed;
            }
            std::sort(times.begin(),times.end());
            std::cout<<"COST "<<count<<" "<<(1<<order)<<" "<<mode<<" "<<p.getLatencySamples()<<" "<<times[512]<<" "<<times[1013]<<" "<<times.back()<<" "<<std::count_if(times.begin(),times.end(),[](double t){return t>1.e6*64/48000;})<<"\n";
        }
    }

    static void run(bool images){audio();mixedBank();stress();stateAndEditor(images);}
};
