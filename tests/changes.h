#pragma once

struct ChangesChecks
{
    using Editor=SuzEQAudioProcessorEditor;
    using Capture=SuzEQ::ChangeCapture;
    using Report=SuzEQ::ChangeReport;

    static Report analyze(std::unique_ptr<Capture::Take> take)
    {
        require(take!=nullptr,"no Changes capture");
        SuzEQ::ChangeAnalysis analysis(std::move(take));
        while (!analysis.step()) {}
        return analysis.report();
    }

    static void signal(bool linear=false)
    {
        using namespace juce;
        // A 375 Hz bin with opposite polarity must survive stereo analysis.
        for (int channels:{1,2})
        for (int order=0;order<=4;++order)
        {
            Processor p,control;
            for (auto* engine:{&p,&control})
            {
                if (channels==1) engine->setPlayConfigDetails(1,1,48000,64);
                engine->setOversampling(order,linear,engine->getRestoreEpoch());
                engine->prepareToPlay(48000,64);
                set(*engine,"out_gain",6);
            }
            auto& capture=p.getChangeCapture();
            const int delay=p.getLatencySamples();
            require(!capture.requested() && p.getLatencySamples()==control.getLatencySamples(),"unexpected delay");
            MidiBuffer midi;
            Buffer a(channels,257), b(channels,257);
            std::vector<float> rendered;
            for (int block=-12;block<562;++block)
            {
                if (block==0) require(capture.start(48000,delay,1<<order),"start capture");
                for (int i=0;i<257;++i)
                    for (int ch=0;ch<channels;++ch)
                    {
                        const float x=float((ch==0?.125:-.125)*std::sin((block*257+i)*MathConstants<double>::twoPi/128));
                        a.setSample(ch,i,x); b.setSample(ch,i,x);
                    }
                p.processBlock(a,midi);
                control.processBlock(b,midi);
                for (int c=0;c<channels;++c)
                    require(!std::memcmp(a.getReadPointer(c),b.getReadPointer(c),257*sizeof(float)),"Changes altered audio");
                if (block>=0) rendered.insert(rendered.end(),a.getReadPointer(0),a.getReadPointer(0)+257);
            }
            auto take=capture.collect();
            require(take && take->frames==144000 && !capture.requested()
                && !std::memcmp(rendered.data()+delay,take->audio.getReadPointer(2),144000*sizeof(float)),
                "wrong final output or compensation");
            auto r=analyze(std::move(take));
            require(r.status==Report::valid && r.strongest<0 && r.changes[2]
                && std::abs(*r.changes[2])<.001 && std::abs(r.output.rms-r.input.rms-6)<.02
                && std::abs(r.input.peak+18.0618)<.001 && std::abs(r.input.rms+21.0721)<.001,"tone level or share");
            for (size_t i=0;i<6;++i) require((i==2)==r.changes[i].has_value(),"false band");
            require(!capture.beginBlock(a,false,48000),"idle capture");
        }
        Capture c;
        Buffer a(2,32); a.clear();
        for (int i=0;i<32;++i)
        {
            require(c.start(44100,4,4) && c.beginBlock(a,false,44100),"claim");
            c.cancel();
            require(!c.start(44100,4,4),"storage reused mid-write");
            c.endBlock(a,4,false);
            require(!c.requested() && !c.collect(),"cancelled block published");
        }
        for (int i=0;i<5;++i)
        {
            require(c.start(44100,0,1) && c.beginBlock(a,i==0,i==4?48000:44100),"abort setup");
            if (i==1) c.invalidate();
            c.endBlock(a,i==2 ? 2 : 1,i==3);
            require(analyze(c.collect()).status==Report::interrupted,"mixed take");
        }
        for (int i=0;i<6;++i)
        {
            auto t=std::make_unique<Capture::Take>(48000,0,1,0);
            if (i==1 || i==3) t->audio.setSample(0,0,.2f);
            if (i==2 || i==3) t->audio.setSample(2,0,.2f);
            if (i==4) t->audio.setSample(0,1200,std::numeric_limits<float>::quiet_NaN());
            if (i==5) for (int ch:{0,2}) FloatVectorOperations::fill(t->audio.getWritePointer(ch),.000001f,t->frames);
            const Report::Status expected[]={Report::quiet,Report::noOutput,Report::noInput,Report::tooShort,Report::interrupted,Report::quiet};
            require(analyze(std::move(t)).status==expected[i],"silence, one-sided, short or faulty signal");
        }
        std::cout<<"PASS Changes, 10 mono/stereo paths, 1x-16x, 257 over 64, unity of audio, delay, 32 cancellations, 11 edge cases\n";
    }

    static void editor()
    {
        using namespace juce;
        Processor p;
        p.prepareToPlay(48000,128);
        set(p,"b11_freq",3000);
        set(p,"b11_gain",5);
        set(p,"b11_on",1);
        auto e=std::make_unique<Editor>(p);
        e->setVisible(true);
        auto& pane=e->changes;
        auto& capture=p.getChangeCapture();
        auto folder=File::getCurrentWorkingDirectory().getChildFile("out/reports/changes");
        require(folder.createDirectory().wasOk(),"Changes images");
        auto picture=[&](String label)
        {
            auto image=e->createComponentSnapshot(e->getLocalBounds());
            MemoryOutputStream data;
            require(PNGImageFormat().writeImageToStream(image,data)
                && folder.getChildFile(e->skinMenu.getText()+"-"+label+".png").replaceWithData(data.getData(),data.getDataSize()),
                "Changes capture image");
        };
        GestureCounter events;
        MemoryBlock before, after;
        p.getStateInformation(before);
        for (auto* param:p.getParameters()) param->addListener(&events);
        const auto initial=e->eqGraph.getBounds();
        click(*e,"Changes");
        require(pane.isVisible() && !pane.isTimerRunning() && !capture.requested(),"opening started processing");
        click(pane,"Measure 3 s");
        require(capture.requested() && pane.isTimerRunning(),"measure failed");
        Buffer b(2,128);
        MidiBuffer midi;
        for (int i=0;i<1125;++i)
        {
            for (int j=0;j<128;++j)
            {
                const double phase=j*MathConstants<double>::twoPi/128;
                const float v=float(.11*std::sin(phase)+.06*std::sin(8*phase));
                b.setSample(0,j,v);b.setSample(1,j,-v);
            }
            p.processBlock(b,midi);
        }
        require(!capture.requested(),"kept capturing past three seconds");
        for (int i=0;i<100 && pane.isTimerRunning();++i) pane.advance();
        require(!pane.isTimerRunning() && !pane.analysis && pane.result && pane.result->strongest==4
            && pane.details.isEnabled(),"missing Changes result");
        CurveAudit::tick();
        int checks=0;
        for (int id=1;id<=6;++id)
        {
            e->skinMenu.setSelectedId(id,sendNotificationSync);
            for (int w=912;w<=1600;++w)
            {
                const int h=380+(w-912)*520/688;
                e->setSize(w,h);
                const auto graph=e->eqGraph.getBounds();
                require(graph==Rectangle<int>(10,73,w-312,h-171)
                    && pane.getBounds()==Rectangle<int>(w-294,73,284,h-171)
                    && e->changesButton.getRight()==w-13 && e->slotMenu.getRight()<e->freezeButton.getX()
                    && e->analyzerPostButton.getRight()<e->changesButton.getX(),"layout drift");
                for (auto* c:{&pane.measure,&pane.details,&e->changesButton})
                {
                    const auto pt=e->getLocalPoint(c,c->getLocalBounds().getCentre());
                    require(e->getComponentAt(pt)==c,"Changes hit");
                }
                ++checks;
            }
            for (int w:{912,940,1600})
            {
                e->setSize(w,w==912?380:w==940?520:900);
                CurveAudit::tick();
                picture("Overview-"+String(w));
                pane.details.setToggleState(true,dontSendNotification);
                picture("Details-"+String(w));
                pane.details.setToggleState(false,dontSendNotification);
            }
            for (auto* button:std::initializer_list<TextButton*>{&e->overview,&e->editSat})
            {
                const auto anchor=e->changesButton.getBounds();
                button->onClick();
                require(!pane.isVisible() && !capture.requested() && e->changesButton.getBounds()==anchor,"side panel overlap");
                click(*e,"Changes");
                require(pane.isVisible() && !e->snapshots.isVisible() && !e->satPanelOpen && pane.result
                    && e->changesButton.getBounds()==anchor,"panel switch lost take");
            }
        }
        e->setSize(940,520);
        click(pane,"Measure 3 s");click(pane,"Cancel");
        require(!capture.requested() && !pane.isTimerRunning(),"cancel button");
        click(pane,"Measure 3 s");click(*e,"?");
        require(!capture.requested() && !pane.isTimerRunning(),"capture under help");
        e->help->close();
        click(pane,"Measure 3 s");click(*e,"Changes");
        require(!capture.requested() && !pane.isTimerRunning() && e->eqGraph.getBounds()==initial,"close failed");
        click(*e,"Changes");click(pane,"Measure 3 s");
        e.reset();
        require(!capture.requested(),"editor close did not cancel");
        p.getStateInformation(after);
        for (auto* param:p.getParameters()) param->removeListener(&events);
        require(before==after && !events.starts && !events.ends && !events.changes,"Changes modified project or automation");
        std::cout<<"PASS Changes "<<checks<<" resizes, 36 images, sidebar, close, cancel, no host events or state changes\n";
    }

    static void peer(Editor& e)
    {
        using namespace juce;
        auto& p=e.audioProcessor;
        auto& pane=e.changes;
        auto& strip=e.controlPanel;
        auto& q=child<Label>(strip,"q");
        e.setSize(912,380);
        for (int type:{0,3,4,5,6,7,1,2,0})
        {
            set(p,"b11_type",float(type));
            strip.setSelectedBand(11);
            auto& target=BandEditing::cut(type) ? static_cast<Component&>(child<ComboBox>(strip)) : static_cast<Component&>(q);
            target.grabKeyboardFocus();
            e.updateFocusHelp();
            require(target.hasKeyboardFocus(true) && !e.focusBox.isEmpty() && e.getLocalBounds().contains(e.focusBox)
                && !e.focusBox.intersects(e.getLocalArea(&target,target.getLocalBounds())),"missing or clipped focus help");
            auto* client=dynamic_cast<TooltipClient*>(&target);
            require(client && client->getTooltip()==e.focusText,"focus and hover disagree");
            if (!BandEditing::cut(type))
            {
                const bool shape=type==3 || type==4 || type==7;
                require(q.getName()==(shape?"Shape (Q)":"Width (Q)"),"wrong filter label");
                if (type==6) require(e.focusText.contains("6.02"),"Band Pass gain missing");
            }
            require(e.keyPressed(KeyPress(KeyPress::escapeKey)) && e.focusBox.isEmpty(),"focus help Escape");
            e.grabKeyboardFocus();
            e.updateFocusHelp();
        }
        e.enableTips(false);
        q.grabKeyboardFocus();
        e.timerCallback();
        require(e.focusBox.isEmpty(),"disabled focus tip");
        e.enableTips(true);
        e.grabKeyboardFocus();
        e.showChanges(true);
        require(pane.isShowing(),"no native Changes window");
        click(pane,"Measure 3 s");
        Buffer block(2,512);
        MidiBuffer midi;
        for (int i=0;i<282;++i)
        {
            for (int c=0;c<2;++c) for (int n=0;n<512;++n)
                block.setSample(c,n,.01f*float(std::sin(n*MathConstants<double>::twoPi/128)));
            p.processBlock(block,midi);
        }
        for (int n=0;n<100 && pane.isTimerRunning();++n) pane.timerCallback();
        require(!pane.isTimerRunning() && pane.result && pane.result->status==Report::valid,"no result in native window");
        click(pane,"Measure 3 s");
        e.setVisible(false);
        if (pane.isTimerRunning()) pane.timerCallback();
        require(!pane.isTimerRunning() && !p.getChangeCapture().requested(),"hidden window kept measuring");
        std::cout<<"PASS 9 focus tips, Escape, disabled tips, native Changes result and hide\n";
    }

    static void cost()
    {
        using namespace juce;
        for (int tracks:{1,8})
        {
            std::vector<std::unique_ptr<Processor>> engines;
            std::vector<std::unique_ptr<Editor>> editors;
            for (int i=0;i<tracks;++i)
            {
                auto p=std::make_unique<Processor>();
                p->prepareToPlay(48000,64);
                for (int k=0;k<6;++k)
                {
                    const auto band="b"+std::to_string(k)+"_";
                    set(*p,(band+"on").c_str(),1);
                    set(*p,(band+"gain").c_str(),1);
                }
                editors.push_back(std::make_unique<Editor>(*p));
                editors.back()->setVisible(true);
                engines.push_back(std::move(p));
            }
            Buffer original(2,64),audio(2,64);
            Random rng(314);
            for (int c=0;c<2;++c) for (int i=0;i<64;++i) original.setSample(c,i,(rng.nextFloat()-.5f)*.1f);
            MidiBuffer midi;
            auto time=[](){return Time::getHighResolutionTicks();};
            auto us=[](int64 ticks){return 1.e6*double(ticks)/double(Time::getHighResolutionTicksPerSecond());};
            for (int repeat=0;repeat<6;++repeat)
            for (int step=0;step<4;++step)
            {
                int mode=(step+repeat)%4;
                for (auto& e:editors)
                {
                    e->showChanges(mode!=0);
                    if (mode>=2) e->changes.start();
                    if (mode==3) e->changes.cancel();
                    require(e->changes.isTimerRunning()==(mode==2),"idle timer");
                }
                std::vector<double> times;
                for (int i=0;i<2250;++i)
                {
                    auto start=time();
                    for (auto& p:engines)
                    {
                        audio.makeCopyOf(original,true);
                        p->processBlock(audio,midi);
                    }
                    if (i>=100) times.push_back(us(time()-start));
                }
                std::sort(times.begin(),times.end());
                double total=0,worst=0;
                for (auto& e:editors)
                {
                    auto& pane=e->changes;
                    require(!e->audioProcessor.getChangeCapture().requested(),"continuous sampling");
                    while (pane.isTimerRunning())
                    {
                        auto start=time();
                        pane.advance();
                        const auto duration=us(time()-start);
                        total+=duration;
                        worst=std::max(worst,duration);
                    }
                }
                std::cout<<tracks<<" "<<mode<<" "<<times[1075]<<" "<<times[2128]<<" "<<times.back()<<" "<<total<<" "<<worst<<"\n";
            }
        }
    }
};
