#pragma once

// Separate diagnostics. Keep failures visible without relaxing the release checks.
namespace LayoutAudit
{
using namespace juce;

void render(Component& c, String name, float scale=1.f)
{
    auto folder=File::getCurrentWorkingDirectory().getChildFile("out/reports/layout");
    Image image(Image::RGB,int(std::ceil(c.getWidth()*scale)),int(std::ceil(c.getHeight()*scale)),true,SoftwareImageType{});
    {
        Graphics g(image);
        g.addTransform(AffineTransform::scale(scale));
        c.paintEntireComponent(g,true);
    }
    MemoryOutputStream png;
    require(folder.createDirectory().wasOk() && PNGImageFormat().writeImageToStream(image,png)
            && folder.getChildFile(name+".png").replaceWithData(png.getData(),png.getDataSize()),"layout image");
}

void settle()
{
    for (int i=0;i<24;++i)
    {
        Thread::sleep(19);
        Timer::callPendingTimersSynchronously();
    }
}

// Mirror EQGraphComponent's 512 log samples and compare with the exact centre
// and the processor output. Revisit this model if the drawing mesh changes.
void curveDetail()
{
    Processor p;
    constexpr int n=960;
    p.setOversamplingOrder(0);
    p.prepareToPlay(48000,n);
    std::array<double,512> points{}, db{};
    const float lo=std::log10(20.f), hi=std::log10(20000.f);
    for (int i=0;i<512;++i) points[i]=std::pow(10.,double(lo+float(i)/511*(hi-lo)));
    Buffer tone(2,n), audio(2,n);
    MidiBuffer midi;
    for (int hz : {1000,10000,18000})
    for (int type : {0,5})
    for (int q : {1,40})
    {
        set(p,"b11_freq",float(hz));
        set(p,"b11_type",float(type));
        set(p,"b11_gain",12);
        set(p,"b11_q",float(q));
        for (int i=0;i<n;++i)
            for (int j=0;j<2;++j) tone.setSample(j,i,.02f*float(std::sin(MathConstants<double>::twoPi*hz*i/48000)));
        for (int k=0;k<50;++k)
        {
            audio.makeCopyOf(tone,true);
            p.processBlock(audio,midi);
        }
        double centre=p.getAPVTS().getRawParameterValue("b11_freq")->load(), exact=0;
        p.getEQProcessor().getDisplayFrequencyResponse(points.data(),db.data(),512);
        p.getEQProcessor().getDisplayFrequencyResponse(&centre,&exact,1);
        double peak=type==0?*std::max_element(db.begin(),db.end()):*std::min_element(db.begin(),db.end());
        double ratio=audio.getRMSLevel(0,0,n)/tone.getRMSLevel(0,0,n);
        auto level=20*std::log10(std::max(1.e-12,ratio));
        require(std::isfinite(level) && std::isfinite(peak) && std::isfinite(exact)
                && (type==0 ? std::abs(level-12)<.025 && std::abs(exact-12)<.001 : level<-70 && exact<-70),
                "centre response");
        std::cout<<"Curve "<<(type==0?"Bell":"Notch")<<" "<<hz<<" Hz Q="<<q
                 <<" audio="<<level<<" dB exact="<<exact<<" dB mesh extremum="<<peak<<" dB\n";
    }
}

int run()
{
    curveDetail();
    Processor p;
    p.prepareToPlay(48000,256);
    for (int i : {2,6,11,18})
    {
        auto key="b"+std::to_string(i)+"_";
        set(p,(key+"on").c_str(),1);
        set(p,(key+"freq").c_str(),i==2?100.f:i==6?390.f:i==11?2500.f:9500.f);
        set(p,(key+"gain").c_str(),i==2?3.f:i==6?-3.5f:i==11?3.8f:1.6f);
        set(p,(key+"q").c_str(),i==6?1.45f:1.f);
    }
    require(LiveChecks::edit(p,[](auto& bank)
    {
        while (bank.size()<26) if (!bank.duplicate('A')) return false;
        for (auto k : {"AD","BM","CK","EZ","GH","RS"})
            if (!bank.assign(0,k[0]) || !bank.assign(1,k[1]) || !bank.savePair()) return false;
        return bank.pinPair("AD",0) && bank.pinPair("BM",1) && bank.pinPair("CK",2)
            && bank.rename('A',"Lead vocal") && bank.rename('D',"More air")
            && bank.rename('B',"Warmth") && bank.rename('C',"Clean")
            && bank.recallPair("AD") && bank.select('A');
    }),"layout fixtures");
    Component host;
    host.setSize(5200,3100);
    host.setVisible(true);
    std::unique_ptr<AudioProcessorEditor> e(p.createEditor());
    host.addAndMakeVisible(*e);
    auto& graph=child<EQGraphComponent>(*e);
    auto& strip=child<BandControlPanel>(*e);
    auto& pane=child<SnapshotPanel>(*e);
    auto& skin=child<ComboBox>(*e,"skin");
    graph.setActiveBand(11);
    settle();
    GestureCounter events;
    MemoryBlock state,result;
    p.getStateInformation(state);
    for (auto* param:p.getParameters()) param->addListener(&events);
    int hits=0, grids=0, misses=0;
    auto test=[&](Component& b)
    {
        require(b.getParentComponent()->getLocalBounds().contains(b.getBounds()) && !b.getBounds().isEmpty(),"clipped target");
        for (int x : {2,b.getWidth()/2,b.getWidth()-3})
            for (int y : {2,b.getHeight()/2,b.getHeight()-3})
            {
                auto* hit=host.getComponentAt(host.getLocalPoint(&b,Point<int>(x,y)));
                ++hits;
                if (hit!=&b && !b.isParentOf(hit))
                {
                    if (misses++<5) std::cout<<"CHECK hit "<<b.getName()<<" "<<x<<","<<y<<"\n";
                }
            }
    };
    auto controls=[&](Component& c)
    {
        for (auto* b:c.getChildren())
            if (b->isVisible() && (dynamic_cast<Button*>(b) || dynamic_cast<Slider*>(b) ||
                dynamic_cast<ComboBox*>(b) || (dynamic_cast<Label*>(b) && static_cast<Label*>(b)->isEditable())))
                test(*b);
    };
    click(*e,"Snapshots");
    for (int w=912;w<=1600;++w)
    {
        e->setSize(w,520);
        controls(*e);
        controls(strip);
        require(graph.getWidth()==w-312 && graph.getHeight()==349,"width sweep");
    }
    LiveChecks::pairControl(*e,"slot1").onClick();
    auto& grid=*LiveChecks::pairControl(*e,"Z").getParentComponent();
    int small=0, shortest=1000;
    for (int h=380;h<=900;++h)
    {
        e->setSize(912,h);
        auto& z=LiveChecks::pairControl(grid,"Z");
        shortest=jmin(shortest,z.getHeight());
        if (z.getHeight()<24) ++small;
        require(graph.getHeight()==h-171 && !graph.getBounds().intersects(pane.getBounds()),"height sweep");
        controls(grid);
        ++grids;
        if (h==380) render(*e,"grid-min");
    }
    std::cout<<"Grid heights="<<grids<<" below 24="<<small<<" shortest="<<shortest<<"\n";
    for (int id=1;id<=6;++id)
    {
        skin.setSelectedId(id,sendNotificationSync);
        for (auto size : {Point<int>{912,380},{940,520},{1031,603},{1600,900}})
        {
            e->setSize(size.x,size.y);
            for (float scale : {1.f,1.25f,1.5f,1.75f,2.f,2.25f,2.5f,3.f})
            {
                e->setScaleFactor(scale);
                controls(*e);
                controls(grid);
                controls(pane);
                controls(strip);
            }
        }
    }
    e->setScaleFactor(1);
    skin.setSelectedId(1,sendNotificationSync);
    require(e->keyPressed(KeyPress(KeyPress::escapeKey)),"grid close");
    click(*e,"Snapshots");
    for (bool panel : {false,true})
    {
        if (panel) click(*e,"Snapshots");
        String prefix=panel?"panel-":"eq-";
        for (int percent : {100,125,150,175,200})
        {
            e->setSize(960,520);
            render(*e,prefix+String(percent),percent*.01f);
        }
        e->setSize(1200,650);
        render(*e,prefix+"wide");
        render(*e,prefix+"wide-125",1.25f);
        render(*e,prefix+"wide-150",1.5f);
    }
    click(*e,"Saturation");
    settle();
    auto& sat=child<SaturationPanel>(*e);
    require(sat.isVisible() && !pane.isVisible(),"SAT view");
    for (int h=380;h<=900;++h)
    {
        e->setSize(912,h);
        controls(sat);
        require(!sat.getBounds().intersects(graph.getBounds()),"SAT over graph");
        if (h==425 || h==426)
        {
            std::cout<<"SAT editor height="<<h<<" first knob "<<child<Slider>(sat).getBounds().toString()<<"\n";
            render(*e,"sat-"+String(h));
        }
    }
    click(*e,"Saturation");
    settle();
    click(*e,"?");
    auto& help=child<HelpOverlay>(*e);
    for (auto action : {"User Guide","Show me","x"})
    {
        for (auto size : {Point<int>{912,380},{1031,603},{1600,900}})
        {
            e->setSize(size.x,size.y);
            for (float f : {1.f,1.25f,1.5f,1.75f,2.f,2.25f,2.5f,3.f})
            {
                e->setScaleFactor(f);
                require(help.getBounds()==e->getLocalBounds(),"help size");
                controls(help);
            }
        }
        click(help,action);
    }
    e->setScaleFactor(1);
    p.getStateInformation(result);
    for (auto* param:p.getParameters()) param->removeListener(&events);
    require(!events.changes && !events.starts && !events.ends && result==state,"resize changed state or host events");
    std::cout<<hits<<" interior points, "<<misses<<" misses, identical state and no host events\n";

    // Probe the destination of the same mouse position before sending any gesture.
    int wrong=0, clipped=0;
    for (int i=0;i<24;++i) set(p,("b"+std::to_string(i)+"_on").c_str(),i==11 || i==12?1.f:0.f);
    set(p,"b11_freq",1000); set(p,"b12_freq",1200);
    set(p,"b11_gain",0); set(p,"b12_gain",0);
    graph.setActiveBand(11);
    e->setSize(912,380);
    settle();
    auto node=[&](int i)->BandNode&
    {
        for (auto* c:graph.getChildren())
            if (auto* b=dynamic_cast<BandNode*>(c); b && b->getBandIndex()==i && b->isVisible()) return *b;
        throw std::runtime_error("node missing");
    };
    for (int w : {912,940,1031,1600})
    {
        e->setSize(w,380);
        for (bool open : {false,true})
        {
            if (pane.isVisible()!=open) click(*e,"Snapshots");
            for (float f : {1.f,1.25f,1.5f,1.75f,2.f,2.25f,2.5f,3.f})
            {
                e->setScaleFactor(f);
                auto pt=host.getLocalPoint(&graph,node(11).getBounds().getCentre());
                auto* target=dynamic_cast<BandNode*>(host.getComponentAt(pt));
                if (!target || target->getBandIndex()!=11) ++wrong;
                if (f==1) std::cout<<"Graph width="<<graph.getWidth()<<" separation="<<node(12).getX()-node(11).getX()
                                   <<" band 12 centre hits "<<(target?target->getBandIndex()+1:0)<<"\n";
            }
            e->setScaleFactor(1);
            if (w==912) render(*e,open?"near-panel":"near-open");
        }
    }
    e->setSize(912,380);
    // Deliver a drag to the hit-tested node. Only this synthetic instance is edited.
    auto drag=[&](Point<int> start,int dx,int dy)
    {
        auto* b=dynamic_cast<BandNode*>(graph.getComponentAt(start));
        require(b!=nullptr,"no node at drag start");
        auto local=b->getLocalPoint(&graph,start).toFloat();
        auto now=Time::getCurrentTime();
        auto event=[&](Point<float> pt,int flags)
        {
            return MouseEvent(Desktop::getInstance().getMainMouseSource(),pt,ModifierKeys(flags),
                              1,0,0,0,0,b,b,now,local,now,1,pt!=local);
        };
        auto end=local.translated(float(dx),float(dy));
        b->mouseDown(event(local,ModifierKeys::leftButtonModifier));
        b->mouseDrag(event(end,ModifierKeys::leftButtonModifier));
        b->mouseUp(event(end,0));
    };
    auto gain=[&](int i){return p.getAPVTS().getRawParameterValue(ParamIDs::bandParam(i,"gain"))->load();};
    GestureCounter left,right;
    auto* a=p.getAPVTS().getParameter("b11_gain");
    auto* b=p.getAPVTS().getParameter("b12_gain");
    const auto untouched=gain(12);
    a->addListener(&left);
    b->addListener(&right);
    drag(node(11).getBounds().getCentre(),0,-10);
    a->removeListener(&left);
    b->removeListener(&right);
    std::cout<<"Drag at 12: gains="<<gain(11)<<","<<gain(12)<<" gestures="<<left.starts<<","<<right.starts<<"\n";
    bool misplaced=gain(11)<=0 || gain(12)!=untouched || left.starts!=1 || left.ends!=1 || right.starts || right.ends;
    set(p,"b12_on",0);
    graph.setActiveBand(11);
    click(*e,juce::String::charToString(0xb1)+"12 dB");
    auto& knob=child<Slider>(strip,"knob-gain");
    knob.onDragStart();
    knob.setValue(24,sendNotificationSync);
    knob.onDragEnd();
    settle();
    require(graph.getGainLimit()==30 && std::abs(gain(11)-24)<.001f,"range setup");
    click(*e,juce::String::charToString(0xb1)+"30 dB");
    settle();
    std::cout<<"After range switch to 12: "<<gain(11)<<" dB\n";
    require(graph.getGainLimit()==12 && std::abs(gain(11)-24)<.001f,"range switch changed sound");
    auto hzBefore=p.getAPVTS().getRawParameterValue("b11_freq")->load();
    drag({node(11).getBounds().getCentreX(),3},5,0);
    auto hzAfter=p.getAPVTS().getRawParameterValue("b11_freq")->load();
    require(hzAfter>hzBefore,"horizontal drag not delivered");
    std::cout<<"Horizontal drag "<<hzBefore<<" -> "<<hzAfter<<" Hz: +24 dB -> "<<gain(11)<<" dB\n";
    bool clamped=std::abs(gain(11)-24)>.001f;
    for (float hz : {20.f,20000.f})
        for (float db : {-30.f,30.f})
        {
            set(p,"b11_freq",hz); set(p,"b11_gain",db);
            graph.resized();
            auto box=node(11).getBounds();
            auto visible=box.getIntersection(graph.getLocalBounds());
            if (box!=visible) ++clipped;
            std::cout<<"Corner "<<hz<<" Hz "<<db<<" dB box="<<box.toString()<<" visible="<<visible.toString()<<"\n";
        }
    settle();
    render(*e,"corner");
    std::cout<<"Band 12 centre misses="<<wrong<<"/64 clipped corners="<<clipped<<"/4\n";
    return wrong || clipped || misses || small || misplaced || clamped ? 2 : 0;
}
}
