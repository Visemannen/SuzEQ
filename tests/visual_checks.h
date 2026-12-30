#pragma once
struct VisualChecks
{
    static void run(bool images)
    {
        using namespace juce;
        Processor p;
        p.prepareToPlay(48000,64);
        set(p,"b11_on",1); set(p,"b11_type",0); set(p,"b11_freq",650);
        set(p,"b11_gain",4.5f); set(p,"b11_q",1.25f);
        auto e=std::make_unique<SuzEQAudioProcessorEditor>(p);
        e->setVisible(true);
        auto& graph=e->eqGraph;
        auto& r=graph.reference;
        auto shot=[&](String suffix)
        {
            if(!images) return;
            MemoryOutputStream data;
            auto file=File::getCurrentWorkingDirectory().getChildFile("out/history-checks/"+suffix+".png");
            require(PNGImageFormat().writeImageToStream(e->createComponentSnapshot(e->getLocalBounds()),data)
                    && file.replaceWithData(data.getData(),data.getDataSize()),"reference image");
        };
        graph.setSpectrumFrozen(true);
        for(int n=0;n<20;++n)graph.timerCallback();
        const auto initial=p.snapshotView();
        const auto h=p.editHistory();
        GestureCounter events;
        for(auto* param:p.getParameters())param->addListener(&events);
        for(int skin=1;skin<=6;++skin)
        {
            e->skinMenu.setSelectedId(skin,sendNotificationSync);
            for(int w:{912,940,1600})
            {
                e->setSize(w,w==912?380:w==940?520:900);
                graph.timerCallback();
                e->letters[1].setState(Button::buttonOver);
                require(r.slot=='B' && !r.dashes.isEmpty() && r.caption.contains("EQ only"),"missing inactive EQ");
                if(skin==1 && w==940) shot("a-slot");
                e->letters[1].setState(Button::buttonNormal);
                require(!r.slot && r.dashes.isEmpty() && graph.isSpectrumFrozen(),"preview left over");
                e->previewComparison(0);
                require(!r.slot,"active slot preview");
            }
        }
        require(events.starts==0 && events.changes==0 && events.ends==0 && p.editHistory().version==h.version &&
                UndoChecks::same(initial,p.snapshotView()),"preview modified state");
        e->setSize(940,520); e->skinMenu.setSelectedId(4,sendNotificationSync);
        graph.timerCallback();
        graph.notifyDragStarted(11);
        const auto bounds=r.dashes.getBounds();
        graph.bandNodeDragged(11,1800.f,6.5f);
        graph.timerCallback();
        require(!bounds.isEmpty() && r.dashes.getBounds()==bounds && r.band==11,"starting EQ moved");
        e->controlPanel.refreshFromAPVTS();
        shot("a-graph");
        graph.notifyDragEnded(11);
        require(r.dashes.isEmpty() && events.starts==2 && events.ends==2,"drag release");
        e->refreshHistory();
        e->undoButton.setState(Button::buttonOver);
        require(graph.editHint.startsWith("Undo ") && graph.editHint==e->undoButton.getDescription(),"undo hint");
        e->undoButton.setState(Button::buttonNormal);
        require(graph.editHint.isEmpty(),"undo hint stayed");
        auto& knob=e->controlPanel.knobs[2];
        e->controlPanel.setSelectedBand(11);
        knob.onDragStart();
        knob.setValue(4.,sendNotificationSync);
        graph.timerCallback();
        require(r.q && r.right>r.left && r.left<graph.freqToX(1800) && r.right>graph.freqToX(1800),"Q extent");
        shot("a-q");
        knob.onDragEnd();
        require(!r.q && events.starts==3 && events.ends==3,"knob release");
        graph.bandNodeQChanged(11,2.f); graph.timerCallback();
        require(r.q && r.wheelUntil>0,"wheel did not show Q");
        r.wheelUntil=1; graph.timerCallback();
        require(!r.q && r.dashes.isEmpty(),"wheel reference stayed");
        graph.notifyDragStarted(11);
        e->setSize(912,380);
        require(r.dashes.isEmpty(),"resize left reference");
        e->previewComparison(1);
        require(r.slot=='B',"slot before recall");
        e->chooseSlot('B');
        require(!r.slot && r.dashes.isEmpty() && p.snapshotView().active()=='B',"slot after recall");
        e->previewComparison(0);
        require(r.slot=='A',"slot A preview");
        e->undoButton.onClick();
        e->refreshHistory();
        e->redoButton.setState(Button::buttonOver);
        require(graph.editHint.startsWith("Redo ") && graph.editHint==e->redoButton.getDescription(),"redo hint");
        e->redoButton.setState(Button::buttonNormal);
        require(graph.editHint.isEmpty(),"redo hint stayed");
        e->previewComparison(p.snapshotView().active()=='A'?1:0);
        require(r.slot!=0,"preview before reload");
        Processor other;
        LiveChecks::roundTrip(other,p);
        graph.timerCallback();
        require(!r.slot && r.dashes.isEmpty(),"restored session reference");
        for(auto* param:p.getParameters())param->removeListener(&events);
        std::cout<<"PASS 18 silent comparisons, frozen spectrum, drag, knob, Q wheel, resize and recall\n";
    }
};
