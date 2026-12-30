#pragma once

struct SaturationControlChecks
{
    static void run(bool images)
    {
        using namespace juce;
        Processor p;
        p.prepareToPlay(48000,64);
        auto e=std::make_unique<SuzEQAudioProcessorEditor>(p);
        e->setVisible(true);
        auto& power=e->satButton;
        auto& controls=e->editSat;
        auto& graph=e->eqGraph;
        auto* sat=p.getAPVTS().getParameter("sat_on");
        GestureCounter events;
        sat->addListener(&events);
        const auto folder=File::getCurrentWorkingDirectory().getChildFile("out/reports/sat-control");
        if(images)require(folder.createDirectory().wasOk(),"SAT images");
        for(int id=1;id<=6;++id)
        {
            e->skinMenu.setSelectedId(id,sendNotificationSync);
            for(int w:{912,940,1600})
            {
                e->setSize(w,w==912?380:w==940?520:900);
                const auto full=graph.getBounds();
                require(power.getBounds()==controls.getBounds().translated(0,31) && power.getWidth()==92
                        && power.getHeight()==27 && power.getRight()<e->outputGainSlider.getX(),"SAT switch layout");
                constexpr int positions[]={0,1,2,4,5,3,6,7};
                for(int i=0;i<8;++i)
                {
                    auto* type=e->controlPanel.findChildWithID("filterType"+String(i));
                    auto* row=positions[i]<4 ? &controls : &power;
                    require(type && type->getWidth()==69 && type->getHeight()==row->getHeight()
                            && type->getX()==71+(positions[i]%4)*72
                            && type->getY()+e->controlPanel.getY()==row->getY(),"filter grid symmetry");
                }
                for(auto* target:{&power,&controls})
                {
                    auto b=target->getBounds();
                    for(int x:{b.getX()+1,b.getCentreX(),b.getRight()-2})
                        require(e->getComponentAt(x,b.getCentreY())==target,"SAT hit target");
                }
                auto shot=[&](String suffix)
                {
                    if(!images || w!=912)return;
                    for(int i=0;i<8;++i)CurveAudit::tick();
                    auto image=e->createComponentSnapshot(e->getLocalBounds());
                    MemoryOutputStream data;
                    require(PNGImageFormat().writeImageToStream(image,data)
                        && folder.getChildFile(e->skinMenu.getText()+suffix+".png")
                            .replaceWithData(data.getData(),data.getDataSize()),"SAT screenshot");
                };
                require(!power.getToggleState() && !e->satPanelOpen,"SAT initial view");
                shot("-off");
                const int start=events.changes;
                controls.onClick();
                int visibleValues=0;
                for (auto* control : e->satPanel->getChildren())
                    if (auto* knob=dynamic_cast<Slider*>(control))
                        for (auto* part : knob->getChildren())
                            if (auto* value=dynamic_cast<Label*>(part))
                            {
                                require(value->findColour(Label::textColourId)==e->laf.colours().ink,
                                        "saturation value did not inherit the editor skin");
                                ++visibleValues;
                            }
                require(visibleValues==4,"missing saturation value fields");
                const auto narrow=graph.getBounds();
                require(controls.getToggleState() && e->satPanelOpen && narrow.getWidth()<full.getWidth()
                        && sat->getValue()==0 && events.changes==start,"SAT opened with sound change");
                power.setToggleState(true,sendNotificationSync);
                require(sat->getValue()==1 && events.changes==start+1 && e->satPanelOpen
                        && graph.getBounds()==narrow,"SAT switch moved open panel");
                shot("-open");
                power.setToggleState(false,sendNotificationSync);
                require(sat->getValue()==0 && e->satPanelOpen && graph.getBounds()==narrow,"SAT bypass closed panel");
                controls.onClick();
                set(p,"sat_on",1);
                require(power.getToggleState() && !e->satPanelOpen && graph.getBounds()==full,"host opened SAT");
                shot("-on");
                set(p,"sat_on",0);
                require(!power.getToggleState() && !e->satPanelOpen && events.changes==start+4,"SAT automation");
            }
        }
        controls.onClick();
        auto& panel=*e->satPanel;
        auto& params=p.getAPVTS();
        auto value=[&](auto id){return double(params.getRawParameterValue(id)->load());};
        const auto initial=p.getLatencySamples();
        int cases=0;
        for(int on:{0,1}) for(float drive:{0.f,18.9f,24.f}) for(float mix:{0.f,.5f,1.f})
        for(float asym:{0.f,.5f,1.f}) for(float level:{-12.f,0.f,6.f})
        {
            set(p,"sat_on",float(on)); set(p,"sat_drive",drive); set(p,"sat_mix",mix);
            set(p,"sat_char",asym); set(p,"sat_out",level);
            const auto writes=events.changes;
            panel.refreshExample();
            constexpr double a=.251188643150958;
            const auto target=[&](double x)
            {
                if(!on) return x;
                const auto k=std::pow(10.,value("sat_drive")/20)*(x>0 ? 1+.5*value("sat_char"):1.);
                return x+(std::tanh(k*x)/k*std::pow(10.,value("sat_out")/20)-x)*value("sat_mix");
            };
            const auto hi=target(a),lo=target(-a);
            require(std::abs(panel.positiveDb-20*std::log10(hi))<.0001 &&
                    std::abs((panel.positive.y-panel.lastArea.getCentreY())/
                       (panel.negative.y-panel.lastArea.getCentreY())-hi/lo)<.001,
                    "SAT example response or polarity");
            require(panel.lastArea.toFloat().contains(panel.mixedExample.getBounds()) &&
                    !panel.posButton.getBounds().intersects(panel.lastArea) &&
                    panel.lastArea.getBottom()<=panel.driveLabel.getY() &&
                    events.changes==writes && p.getLatencySamples()==initial,"SAT preview bounds, writes or delay");
            ++cases;
        }
        panel.setVisible(false);
        const auto saved=panel.shown;
        set(p,"sat_drive",2);
        panel.refreshExample();
        require(saved==panel.shown,"hidden SAT calculation");
        if(images)
        {
            set(p,"sat_drive",18.9f);set(p,"sat_char",0);set(p,"sat_out",0);
            e->setSize(940,520);
            panel.setVisible(true); panel.setAlpha(1.f); e->timerCallback();
            for(int i=1;i<=6;++i)
            {
                e->skinMenu.setSelectedId(i,sendNotificationSync);
                MemoryOutputStream data;
                require(PNGImageFormat().writeImageToStream(e->createComponentSnapshot(e->getLocalBounds()),data)
                    && folder.getChildFile(e->skinMenu.getText()+"-peak.png").replaceWithData(data.getData(),data.getDataSize()),"peak screenshot");
            }
        }
        std::cout<<"PASS "<<cases<<" static saturation examples and hidden panel\n";
        sat->removeListener(&events);
        require(events.starts==events.ends && events.starts>=36,"unbalanced SAT gestures");
        std::cout<<"PASS Saturation switch, panel, host changes, gestures, six styles and three sizes\n";
    }
};
