#pragma once
#include "phase_match.h"

struct FilterChecks
{
    static void response()
    {
        constexpr int delays[][5]={{0,68,74,76,77},{0,40,46,48,49},{0,16,20,22,23}};
        constexpr int low[]={0,3,4,5,5};
        juce::MidiBuffer midi;
        double worst=0,phase=0;
        for(int sr:{8000,22050,32000,44100,47999,48000,88200,96000,176400,192000,384000})
        {
            Processor p;
            p.prepareToPlay(sr,17);
            set(p,"b11_on",0);
            for(int order=0;order<=4;++order)for(bool linear:{false,true})
            {
                p.setOversampling(order,linear,p.getRestoreEpoch());
                const int delay=linear?delays[sr>=96000?2:sr>=48000?1:0][order]:low[order];
                require(p.getLatencySamples()==delay,"unexpected delay after switch");
                Buffer b(2,512);
                b.clear();
                b.setSample(0,0,.5f);
                p.processBlock(b,midi);
                require(b.getMagnitude(1,0,512)==0 && b.getMagnitude(0,0,512)>.1f,"silent or leaking impulse");
                if(!linear)continue;
                for(int i=0;i<512;++i)
                {
                    const float x=b.getSample(0,i);
                    require(std::isfinite(x) && (i<=2*delay ? std::abs(x-b.getSample(0,2*delay-i))<1.e-6f : x==0),
                            "asymmetric impulse or stale history");
                }
                for(int hz=20;hz<=std::min(20000.,sr*20000./44100);hz+=10)
                {
                    const double a=-juce::MathConstants<double>::twoPi*hz/sr;
                    std::complex<double> sum{},z=std::polar(1.,-a*delay),step=std::polar(1.,a);
                    for(int i=0;i<=2*delay;++i){sum+=2.*b.getSample(0,i)*z;z*=step;}
                    worst=std::max(worst,std::abs(20.*std::log10(std::abs(sum))));
                    phase=std::max(phase,std::abs(std::arg(sum))*180./juce::MathConstants<double>::pi);
                    require(std::abs(0.5*(sum+1.))>.99998,"parallel loss");
                }
            }
        }
        require(worst<.0003 && phase<.001,"phase or magnitude error");
        std::cout<<"PASS 110 filter switches, max gain dB "<<worst<<" phase degrees "<<phase<<std::endl;
    }
    static void sessions()
    {
        juce::MidiBuffer midi;
        for(int order=0;order<5;++order)
        {
            Processor a,b;
            setup(a,order,2048);
            juce::MemoryBlock old,fir,saved;
            a.getStateInformation(old);
            a.setOversampling(order,true,a.getRestoreEpoch());
            a.getStateInformation(fir);
            require(old!=fir && !b.usesLinearPhase(),"shared or missing phase");
            b.setStateInformation(fir.getData(),int(fir.getSize()));
            b.prepareToPlay(48000,7);
            b.getStateInformation(saved);
            require(b.usesLinearPhase() && b.getOversamplingOrder()==order && saved==fir,"lost filter state");
            a.prepareToPlay(48000,2048);
            for(int j=0;j<3;++j)
            {
                Buffer x(2,2048);
                for(int c=0;c<2;++c)for(int i=0;i<2048;++i)
                    x.setSample(c,i,float(.17*std::sin(.035*i*(c+1))+.1*std::cos(.87*i)));
                Buffer y(x);
                a.processBlock(x,midi);
                b.processBlock(y,midi);
                for(int c=0;c<2;++c)for(int i=0;i<2048;++i)
                    require(std::abs(x.getSample(c,i)-y.getSample(c,i))<2.e-6f,"FIR split block or recall");
            }
            auto tree=Processor::getXmlFromBinary(fir.getData(),int(fir.getSize()));
            tree->setAttribute("linearOversampling","2");
            juce::MemoryBlock bad;
            Processor::copyXmlToBinary(*tree,bad);
            const auto epoch=b.getRestoreEpoch();
            b.setStateInformation(bad.getData(),int(bad.getSize()));
            require(b.getRestoreEpoch()==epoch,"malformed filter accepted");
            b.setStateInformation(old.getData(),int(old.getSize()));
            b.setOversampling(4,true,epoch);
            b.getStateInformation(saved);
            require(!b.usesLinearPhase() && saved==old,"legacy or stale filter restore");
        }
        std::cout<<"PASS filter state, legacy, malformed, isolation and split blocks\n";
    }
    static void transitions()
    {
        juce::MidiBuffer midi;
        for(int order=1;order<=4;++order)
        {
            Processor live,offline,plain;
            LiveChecks::Playing head;
            head.running=true;
            for(auto* p:{&live,&offline,&plain})
            {
                p->setOversampling(order,true,p->getRestoreEpoch());
                SatPosition::init(*p,order,false,1000,p==&offline?513:31);
            }
            live.setPlayHead(&head);
            offline.setNonRealtime(true);
            SatTiming::Points points{{{35,1},{205,0},{367,1},{502,0}}};
            SuzEQ::SatQueue queue;
            queue.bind(&points,false);
            Buffer x(2,513);
            SatPosition::tone(x,1000);
            Buffer y(x),z(x);
            {
                SuzEQ::SatQueue::Scope scope(queue);
                live.processBlock(x,midi);
                offline.processBlock(y,midi);
            }
            plain.processBlock(z,midi);
            float change=0;
            for(int c=0;c<2;++c)for(int i=0;i<513;++i)
            {
                const auto v=x.getSample(c,i);
                require(std::isfinite(v) && std::abs(v-y.getSample(c,i))<2.e-6f,"linear SAT queue split");
                change=std::max(change,std::abs(v-z.getSample(c,i)));
            }
            require(change>.001f,"ignored linear SAT queue");
            live.setPlayHead(nullptr);
            auto& match=live.getEQProcessor().matchLevel();
            auto& changes=live.getChangeCapture();
            const auto token=match.revision();
            require(changes.start(48000,live.getLatencySamples(),1<<order),"arm before switch");
            match.select(token,SuzEQ::MatchLevel::input);
            live.setOversampling(order,false,live.getRestoreEpoch());
            live.processBlock(x,midi);
            auto interrupted=changes.collect();
            require(interrupted && interrupted->interrupted && token!=match.revision(),"stale analysis after switch");
            live.setOversampling(order,true,live.getRestoreEpoch());
            LiveChecks::choose(live,'B');
            LiveChecks::choose(live,'A');
            require(live.usesLinearPhase() && live.getOversamplingOrder()==order &&
                    !live.snapshotView().sound('A').hasProperty("linearOversampling"),"filter in snapshot");
            x.clear();
            x.setSample(0,0,std::numeric_limits<float>::quiet_NaN());
            live.processBlock(x,midi);
            auto& guard=live.getEQProcessor().outputProtection();
            // One invalid input sample is repaired locally. A finite
            // overrange fault must instead stop both channels.
            require(!guard.status().muted(),"isolated invalid sample caused stop");
            for(int c=0;c<2;++c)for(int i=0;i<513;++i)
                require(std::isfinite(x.getSample(c,i)),"invalid input poisoned linear filter");
            x.clear();
            x.setSample(0,0,std::numeric_limits<float>::max());
            live.processBlock(x,midi);
            require(guard.status().muted() && guard.status().numerical() && x.getMagnitude(0,513)==0,
                    "linear fault escaped guard");
            for(int j=0;j<20;++j)
            {
                live.setOversampling(j%5,j%2==0,live.getRestoreEpoch());
                ProtectionChecks::fill(x,.04f);
                live.processBlock(x,midi);
                require(guard.status().muted() && x.getMagnitude(0,513)==0,"switch cleared fault");
            }
        }
        std::cout<<"PASS linear SAT automation, live vs offline, invalidation, snapshots and 80 muted switches\n";
    }
    static void transport()
    {
        LiveChecks::Playing head;
        juce::MidiBuffer midi;
        Buffer x(2,128),y(2,128);
        // Offline mode can be configured before the first block arrives.
        Processor setup;
        setup.setNonRealtime(true);
        setup.setOversampling(2,true,setup.getRestoreEpoch());
        require(setup.getOversamplingOrder()==2 && setup.usesLinearPhase(),"offline setup blocked");
        setup.prepareToPlay(44100,128);
        x.clear();
        setup.processBlock(x,midi);
        setup.setOversamplingOrder(0);
        require(setup.getOversamplingOrder()==2,"offline change without playhead");
        for(int order=0;order<=4;++order)for(bool linear:{false,true})
        {
            Processor p,ref;
            for(auto* q:{&p,&ref})
            {
                q->prepareToPlay(44100,128);
                q->setOversampling(order,linear,q->getRestoreEpoch());
                q->setPlayHead(&head);
            }
            const auto delay=p.getLatencySamples();
            const auto epoch=p.getRestoreEpoch();
            juce::MemoryBlock before,after;
            p.getStateInformation(before);
            for(int i=0;i<4;++i)
            {
                head.running=i==0;
                head.recording=i==1;
                for(auto* q:{&p,&ref})q->setNonRealtime(i==2);
                for(int j=0;j<128;++j)for(int c=0;c<2;++c)
                    x.setSample(c,j,.125f*std::sin(.1f*float(j+i*128+c)));
                y.makeCopyOf(x);
                p.processBlock(x,midi);
                ref.processBlock(y,midi);
                for(int c=0;c<2;++c)
                    require(!std::memcmp(x.getReadPointer(c),y.getReadPointer(c),128*sizeof(float)),
                            "filter interruption");
                if(i==3)break;
                require(p.oversamplingLocked(),"transport guard");
                const auto token=p.getEQProcessor().matchLevel().revision();
                p.setOversampling(order,!linear,epoch);
                p.setOversamplingOrder((order+1)%5);
                p.getStateInformation(after);
                require(before==after && p.getLatencySamples()==delay &&
                        p.getEQProcessor().matchLevel().revision()==token,"blocked change altered session");
            }
            require(!p.oversamplingLocked() && p.getOversamplingOrder()==order &&
                    p.usesLinearPhase()==linear,"queued change");
            p.setOversampling(2,!linear,epoch);
            require(p.usesLinearPhase()!=linear && p.getOversamplingOrder()==2,"stopped change blocked");
            head.running=true;
            x.clear();
            p.processBlock(x,midi);
            p.setStateInformation(before.getData(),int(before.getSize()));
            require(p.usesLinearPhase()==linear && p.getOversamplingOrder()==order &&
                    p.getLatencySamples()==delay,"host recall blocked");
            p.releaseResources();
            require(!p.oversamplingLocked(),"release left transport locked");
        }
        std::cout<<"PASS 60 oversampling attempts during play, recording and export, identical audio, stop and recall\n";
    }
    static void editor(bool images)
    {
        using namespace juce;
        Processor p;
        p.prepareToPlay(48000,128);
        auto e=std::make_unique<SuzEQAudioProcessorEditor>(p);
        e->setVisible(true);
        auto& menu=e->osPanel;
        auto folder=File::getCurrentWorkingDirectory().getChildFile("out/reports/filters");
        if(images)require(folder.createDirectory().wasOk(),"filter images");
        for(int skin=1;skin<=6;++skin)
        {
            e->skinMenu.setSelectedId(skin,sendNotificationSync);
            for(int w:{912,940,1600})
            {
                e->setSize(w,w==912?380:w==940?520:900);
                const auto bounds=e->eqGraph.getBounds();
                e->osButton.onClick();
                require(menu.isVisible() && menu.getLocalBounds().contains(menu.box()),"clipped menu");
                for(auto& btn:menu.buttons)
                {
                    require(btn.isVisible() && menu.box().contains(btn.getBounds()),"clipped choice");
                    require(e->getComponentAt(btn.getBounds().getCentre())==&btn,"choice obscured");
                    for(auto& other:menu.buttons)if(&other!=&btn)
                        require(!btn.getBounds().intersects(other.getBounds()),"overlapping choices");
                }
                for(int filter:{5,6})for(int order:{0,1,3,4,2})
                {
                    menu.buttons[filter].onClick();
                    menu.buttons[order].onClick();
                    require(p.usesLinearPhase()==(filter==6) && p.getOversamplingOrder()==order
                        && menu.buttons[filter].getToggleState() && menu.buttons[order].getToggleState()
                        && menu.latency.startsWith(String(p.getLatencySamples())+" samples")
                        && e->osButton.getButtonText()==String(1<<order)+"x","wrong selection or readout");
                }
                require(menu.latency.contains("0.96 ms") && bounds==e->eqGraph.getBounds(),"rate or bounds");
                if(images)
                {
                    CurveAudit::tick();
                    auto image=e->createComponentSnapshot(e->getLocalBounds());
                    MemoryOutputStream data;
                    require(PNGImageFormat().writeImageToStream(image,data)
                        && folder.getChildFile(e->skinMenu.getText()+"-"+String(w)+".png")
                            .replaceWithData(data.getData(),data.getDataSize()),"filter screenshot");
                }
                LiveChecks::Playing head;
                p.setPlayHead(&head);
                juce::MidiBuffer midi;
                Buffer block(2,128);
                block.clear();
                p.processBlock(block,midi);
                menu.refresh();
                menu.buttons[5].onClick();
                menu.buttons[4].onClick();
                require(menu.locked && menu.getDescription().contains(menu.stopHint)
                        && menu.buttons[6].getToggleState() && menu.buttons[2].getToggleState()
                        && p.getLatencySamples()==46,"playing status or active filter");
                if(images)
                {
                    auto image=e->createComponentSnapshot(e->getLocalBounds());
                    MemoryOutputStream data;
                    require(PNGImageFormat().writeImageToStream(image,data)
                        && folder.getChildFile(e->skinMenu.getText()+"-live-"+String(w)+".png")
                            .replaceWithData(data.getData(),data.getDataSize()),"playing screenshot");
                }
                head.running=false;
                block.clear();
                p.processBlock(block,midi);
                menu.refresh();
                require(!menu.locked && !menu.getDescription().contains(menu.stopHint)
                        && menu.buttons[5].getDescription().isEmpty(),"stale transport message");
                menu.buttons[5].onClick();
                require(!p.usesLinearPhase() && p.getLatencySamples()==4,"still locked after stop");
                p.setPlayHead(nullptr);
                require(!menu.keyPressed(KeyPress('R')) && !menu.keyPressed(KeyPress(KeyPress::spaceKey))
                    && !menu.buttons[1].keyPressed(KeyPress(KeyPress::returnKey,ModifierKeys::ctrlModifier,0))
                    && menu.keyPressed(KeyPress(KeyPress::escapeKey)) && !menu.isVisible(),"menu keyboard");
            }
        }
        e->osButton.onClick();
        Processor replacement;
        juce::MemoryBlock state;
        replacement.getStateInformation(state);
        p.setStateInformation(state.getData(),int(state.getSize()));
        menu.buttons[6].onClick();
        require(!menu.isVisible() && !p.usesLinearPhase(),"stale menu");
        std::cout<<"PASS filter menu, 6 styles x 3 sizes, latency, Escape and host shortcuts\n";
    }
    template<typename Host>
    static void keys(Host& host)
    {
        using namespace juce;
        Processor p;
        p.prepareToPlay(48000,64);
        auto e=std::make_unique<SuzEQAudioProcessorEditor>(p);
        host.addAndMakeVisible(*e);
        auto& menu=e->osPanel;
        auto& controls=menu.buttons;
        for(int skin=1;skin<=6;++skin)
        {
            e->skinMenu.setSelectedId(skin,sendNotificationSync);
            for(Point<int> size:{Point<int>{912,380},{940,520},{1600,900}})
            {
                e->setSize(size.x,size.y);
                p.setOversampling(0,false,p.getRestoreEpoch());
                host.enter(e->osButton);
                require(controls[0].hasKeyboardFocus(false),"rate focus");
                for(int i=1;i<=8;++i)
                {
                    host.send(KeyPress::tabKey);
                    require(controls[i%8].hasKeyboardFocus(false),"Tab escaped filter menu");
                }
                host.send(KeyPress::rightKey);
                host.send(KeyPress::rightKey);
                host.send(KeyPress::returnKey);
                host.send(KeyPress::downKey);
                host.send(KeyPress::rightKey);
                host.send(KeyPress::returnKey,ModifierKeys::ctrlModifier,true);
                require(!p.usesLinearPhase() && controls[6].hasKeyboardFocus(false),"modified Enter changed filter");
                host.send(KeyPress::returnKey);
                require(p.usesLinearPhase() && p.getLatencySamples()==46,"filter keyboard choice");
                host.shortcuts(controls[6],false,true);
                host.send(KeyPress::escapeKey);
                require(!menu.isVisible() && e->osButton.hasKeyboardFocus(false),"filter focus return");
            }
        }
        std::cout<<"PASS 18 native filter menus, 144 Tab moves, arrows, Enter, Escape and host shortcuts\n";
    }

    static void run(bool images)
    {
        response();
        sessions();
        transitions();
        transport();
        phaseMatch(true);
        ChangesChecks::signal(true);
        editor(images);
    }
};
