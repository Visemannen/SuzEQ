#pragma once

template<class T>
T& child(juce::Component& parent, juce::String id = {})
{
    for (auto* component : parent.getChildren())
        if (auto* item = dynamic_cast<T*>(component))
            if (id.isEmpty() || component->getComponentID() == id) return *item;
    throw std::runtime_error("missing child: " + id.toStdString());
}

void click(juce::Component& parent, juce::String name)
{
    for (auto* component : parent.getChildren())
        if (auto* button = dynamic_cast<juce::TextButton*>(component))
            if (button->getButtonText() == name && button->onClick)
            {
                button->onClick();
                return;
            }
    throw std::runtime_error("button missing: " + name.toStdString());
}

struct GestureCounter : juce::AudioProcessorParameter::Listener
{
    int starts {}, ends {}, changes {};
    void parameterValueChanged(int, float) override { ++changes; }
    void parameterGestureChanged(int, bool start) override { start ? ++starts : ++ends; }
};

void skinChecks()
{
    using Look = SuzEQLookAndFeel;
    Processor p, other;
    p.prepareToPlay(48000, 256);
    other.prepareToPlay(48000, 256);
    for (auto band : {2,6,11,18})
    {
        const auto key = "b" + std::to_string(band) + "_";
        set(p,(key+"on").c_str(),1);
        set(p,(key+"freq").c_str(),band==2 ? 100.f : band==6 ? 390.f : band==11 ? 2500.f : 9500.f);
        set(p,(key+"gain").c_str(),band==2 ? 3.5f : band==6 ? -3.3f : band==11 ? 2.4f : 1.3f);
        set(p,(key+"q").c_str(),band==6 ? 1.45f : 1.1f);
    }
    set(p, "an_post", 1);
    set(p, "an_pre", 0);
    set(p, "sat_drive", 12);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor()), peer(other.createEditor());
    auto& menu = child<juce::ComboBox>(*editor, "skin");
    auto& panel = child<BandControlPanel>(*editor);
    auto& graph = child<EQGraphComponent>(*editor);
    require(menu.getNumItems()==6 && menu.getText()=="Classic", "Classic default");
    graph.setActiveBand(11);
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/editor");
    auto picture = [&](juce::String name)
    {
        auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        juce::MemoryOutputStream png;
        require(juce::PNGImageFormat().writeImageToStream(image, png)
                && folder.getChildFile(name+".png").replaceWithData(png.getData(), png.getDataSize()),
                "skin snapshot");
    };
    auto tick = [] { juce::Thread::sleep(19); juce::Timer::callPendingTimersSynchronously(); };
    juce::Random random(422);
    juce::MidiBuffer midi;
    Buffer input(2,256);
    float low=0;
    for (int frame=0; frame<25; ++frame)
    {
        for (int block=0; block<8; ++block)
        {
            for (int n=0; n<256; ++n)
            {
                const auto t = float(n+256*(block+8*frame))/48000;
                low = low*.96f+(random.nextFloat()-.5f)*.075f;
                const auto v = low+.14f*std::sin(t*640)+.07f*std::sin(t*1800)+.03f*std::sin(t*12440);
                for (int ch=0; ch<2; ++ch) input.setSample(ch,n,v);
            }
            p.processBlock(input,midi);
        }
        tick();
    }

    auto& knob = child<juce::Slider>(panel,"knob-gain");
    auto* gain = p.getAPVTS().getParameter("b11_gain");
    GestureCounter drag;
    gain->addListener(&drag);
    knob.onDragStart();
    for (int n=1; n<=10; ++n) knob.setValue(2.4+.2*n,juce::sendNotificationSync);
    knob.onDragEnd();
    gain->removeListener(&drag);
    require(drag.starts==1 && drag.ends==1 && drag.changes==10, "knob gesture");
    const auto beforeUndo = p.getUndoManager().getNumActionsInCurrentTransaction();
    menu.setSelectedId(2,juce::sendNotificationSync);
    require(beforeUndo == p.getUndoManager().getNumActionsInCurrentTransaction(),"skin broke undo");
    editor->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0));
    require(std::abs(p.getAPVTS().getRawParameterValue("b11_gain")->load()-2.4)<.001, "knob undo");
    tick();

    GestureCounter events;
    const auto& params = p.getParameters();
    for (auto* param : params) param->addListener(&events);
    juce::MemoryBlock state;
    p.getStateInformation(state);
    int swaps=0;
    for (bool expanded : {false,true})
    {
        if (expanded)
        {
            click(*editor,"Saturation");
            for (int n=0;n<10;++n) tick();
        }
        for (int w : {912,940,1600})
        {
            editor->setSize(w,w==912 ? 380 : w==940 ? 520 : 900);
            const auto bounds = graph.getBounds();
            if (expanded)
            {
                auto& sat = child<SaturationPanel>(*editor);
                require(sat.isVisible() && !sat.getBounds().intersects(bounds), "panel covered graph");
            }
            for (int id=1;id<=6;++id)
            {
                menu.setSelectedId(id,juce::sendNotificationSync);
                require(p.editorSkin==id-1 && &Look::of(graph)==&Look::palette(id-1)
                        && &Look::of(panel)==&Look::palette(id-1), "theme propagation");
                require(&Look::of(*peer)==&Look::palette(Look::Classic), "other editor changed");
                require(panel.getSelectedBand()==11 && graph.getBounds()==bounds
                        && graph.getGainLimit()==12, "skin changed layout or selection");
                for (auto* parent : {static_cast<juce::Component*>(editor.get()), static_cast<juce::Component*>(&panel)})
                    for (auto* c : parent->getChildren())
                        if (c->isVisible()) require(parent->getLocalBounds().contains(c->getBounds()),"control outside editor");
                juce::MemoryBlock result;
                p.getStateInformation(result);
                require(result==state, "skin changed processor state");
                if (w==940 || id==1)
                    picture(juce::String(Look::palette(id-1).name)+(expanded?"-sat-":"-eq-")+juce::String(w));
                ++swaps;
            }
        }
    }
    for (auto* param : params) param->removeListener(&events);
    require(events.changes==0 && events.starts==0 && events.ends==0, "skin wrote to host");
    click(*editor,"B");
    click(*editor,"A");
    require(menu.getSelectedId()==6 && other.editorSkin==0, "A/B changed skin");
    editor.reset();
    editor.reset(p.createEditor());
    require(child<juce::ComboBox>(*editor,"skin").getSelectedId()==6,"skin lost on reopen");
    require(editor->getWidth()==1600 && editor->getHeight()==900,"last skin test size lost on reopen");
    // The gallery captures the standard size, independent of the last test case.
    editor->setSize(940,520);
    auto vocal = p.getAPVTS().copyState();
    for (auto item : vocal)
        if (item["id"].toString()=="b11_gain") item.setProperty("value",1.f,nullptr);
    auto flat = p.getDefaultAPVTSState();
    require(p.editSnapshots([&](auto& b){
        return b.flat('A',flat) && b.rename('A',"Original") && b.lock('A',true)
            && b.replace('B',vocal,"Warm Vocal") && b.rename('B',"Warmth")
            && b.duplicate('B') && b.rename('C',"More Air");
    },p.getRestoreEpoch()),"demo setup");
    set(p,"b11_gain",2.4f);
    click(*editor,"Snapshots");
    child<EQGraphComponent>(*editor).setActiveBand(11);
    for (int n=0; n<16; ++n)
    {
        for (int i=0; i<256; ++i)
        {
            low=low*.96f+(random.nextFloat()-.5f)*.075f;
            for (int ch=0; ch<2; ++ch) input.setSample(ch,i,low+.1f*std::sin((i+256*n)*.014f));
        }
        p.processBlock(input,midi);
        tick();
    }
    auto& picker=child<juce::ComboBox>(*editor,"skin");
    for (int id=1; id<=6; ++id)
    {
        picker.setSelectedId(id,juce::sendNotificationSync);
        require(editor->getWidth()==940 && editor->getHeight()==520,"unexpected snapshot gallery size");
        picture(juce::String(Look::palette(id-1).name)+"-az-940");
    }
    picker.setSelectedId(1,juce::sendNotificationSync);
    click(*editor,"Snapshots");
    picture("Classic-letters-940");
    std::cout << "PASS " << swaps << " skin views, no host events, identical state, two editors, knob undo\n";
}

void compareEditorAudio()
{
    Processor open, closed;
    for (auto* p : {&open, &closed})
    {
        setup(*p, 0, 257);
        set(*p, "sat_char", .65f);
        set(*p, "b0_type", 1);
        set(*p, "b0_slope", 2);
        set(*p, "b0_on", 1);
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor(open.createEditor());
    click(*editor,"?");
    auto& help = child<HelpOverlay>(*editor);
    auto& graph = child<EQGraphComponent>(*editor);
    auto& analyzer = open.getEQProcessor().getSpectrumAnalyzer();
    juce::MidiBuffer midi;
    SuzEQ::SpectrumBins bins;
    int frames = 0;
    for (int os = 0; os < 5; ++os)
    {
        open.setOversamplingOrder(os);
        closed.setOversamplingOrder(os);
        for (int b = 0; b < 128; ++b)
        {
            if (b==0) click(help,"User Guide");
            if (b==32) click(help,"Show me");
            if (b==64) click(help,"User Guide");
            if (b==96) click(help,"Quick Help");
            if (b%16 == 0)
                child<juce::ComboBox>(*editor,"skin").setSelectedId(1 + (os*8+b/16)%6,juce::sendNotificationSync);
            if (b == 32 || b == 64) graph.setSpectrumFrozen(b == 32);
            Buffer x(2, 257);
            for (int i = 0; i < 257; ++i)
            {
                const auto sample = float(.2*std::sin((i+257*b)*.13));
                x.setSample(0, i, sample);
                x.setSample(1, i, -sample);
            }
            Buffer y(x);
            open.processBlock(x, midi);
            closed.processBlock(y, midi);
            for (int ch = 0; ch < 2; ++ch)
                require(std::memcmp(x.getReadPointer(ch), y.getReadPointer(ch), sizeof(float)*257) == 0,
                        "editor affected audio");
            if (b%8 == 7 && analyzer.processFFTOnUIThread(bins))
            {
                require(!graph.isSpectrumFrozen(), "FFT during freeze");
                ++frames;
            }
        }
    }
    require(frames >= 40, "analyzer not connected");
    std::cout << "PASS 640 bit-identical stereo blocks with and without editor\n";
}

void editorChecks()
{
    Processor p;
    p.prepareToPlay(48000, 128);
    auto value = [&](const char* id) { return p.getAPVTS().getRawParameterValue(id)->load(); };
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto& graph = child<EQGraphComponent>(*editor);
    auto& panel = child<BandControlPanel>(*editor);
    require(panel.getSelectedBand() == 11 && graph.getActiveBand() == 11, "initial band");
    for (int i = 0; i < 24; ++i)
    {
        click(panel, juce::String(i+1));
        require(graph.getActiveBand() == i && panel.getSelectedBand() == i, "panel selection");
        graph.bandNodeClicked(23-i);
        require(panel.getSelectedBand() == 23-i, "node selection");
    }
    click(panel, "4");
    editor->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
    require(value("b3_on") == 0 && value("b11_on") == 1, "wrong deletion");
    click(*editor, "Reset A");
    require(graph.getActiveBand() == 11, "reset selection");
    auto& hz = child<juce::Label>(panel, "frequency");
    auto& db = child<juce::Label>(panel, "gain");
    auto& q = child<juce::Label>(panel, "q");
    auto enter = [](juce::Label& label, juce::String text) {
        label.setText(text, juce::sendNotificationSync);
    };
    for (auto text : {"2,5 kHz", "2500 Hz", "2.5K", "2500", "bogus", "2 kHz junk", "--"})
    {
        enter(hz, text);
        require(std::abs(value("b11_freq")-2500) < .02, "frequency input");
    }
    enter(db, "-2,5 dB");
    enter(q, "4,0");
    require(std::abs(value("b11_gain")+2.5) < .001 && std::abs(value("b11_q")-4) < .001, "decimal comma");
    click(panel, "Band Pass");
    require(!db.isEditableOnDoubleClick() && db.getText().contains("12.04"), "band pass peak");
    click(panel, "Low Cut");
    graph.bandNodeQChanged(11, 12);
    graph.bandNodeDragged(11, 2500.f, 7.f);
    require(!q.isVisible() && !db.isVisible() && std::abs(value("b11_q")-4)<.001
            && std::abs(value("b11_gain")+2.5)<.001, "inactive cut controls");
    click(panel, "Bell");
    require(q.isVisible() && db.isVisible() && db.isEditableOnDoubleClick(), "restore editors");
    for (int i = 0; i < 22; ++i) {
        juce::Thread::sleep(18);
        juce::Timer::callPendingTimersSynchronously();
    }
    require(std::abs(graph.dbPerPixel()*graph.getHeight()-24.f)<.01, "12 dB scale");
    auto* freq = p.getAPVTS().getParameter("b11_freq");
    auto* gain = p.getAPVTS().getParameter("b11_gain");
    GestureCounter counter;
    freq->addListener(&counter);
    gain->addListener(&counter);
    graph.notifyDragStarted(11);
    for (int i = 0; i < 12; ++i) graph.bandNodeDragged(11, 1000.f+20*i, 1.f+.25f*i);
    graph.notifyDragEnded(11);
    freq->removeListener(&counter);
    gain->removeListener(&counter);
    require(counter.starts == 2 && counter.ends == 2 && counter.changes == 24, "drag gestures");
    editor->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0));
    require(std::abs(value("b11_freq")-2500)<.02 && std::abs(value("b11_gain")+2.5)<.001, "drag undo");
    click(*editor, juce::String::charToString(0xb1)+"12 dB");
    p.setOversamplingOrder(2);
    click(*editor, "B");
    require(graph.getGainLimit() == 12 && p.getOversamplingOrder() == 2, "B range or OS");
    editor.reset(p.createEditor());
    click(*editor, "A");
    auto& reopened = child<EQGraphComponent>(*editor);
    require(reopened.getGainLimit() == 30 && std::abs(value("b11_freq")-2500)<.02, "lost A after reopen");
    for (int i = 0; i < 22; ++i) {
        juce::Thread::sleep(18);
        juce::Timer::callPendingTimersSynchronously();
    }
    require(std::abs(reopened.dbPerPixel()*reopened.getHeight()-60.f)<.01, "30 dB scale");
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/editor");
    require(folder.createDirectory().wasOk(), "snapshot folder");
    for (int width : {912, 940, 1600})
    {
        editor->setSize(width, width == 912 ? 380 : width == 940 ? 520 : 900);
        if (width == 940)
        {
            click(child<BandControlPanel>(*editor), "High Cut");
            auto& currentGraph=child<EQGraphComponent>(*editor);
            const auto beforeSat=currentGraph.getBounds();
            set(p, "sat_on", 1);
            set(p, "sat_drive", 12);
            set(p, "sat_char", .5f);
            require(currentGraph.getBounds()==beforeSat,"SAT automation moved graph");
            click(*editor,"Saturation");
            for (int frame = 0; frame < 14; ++frame)
            {
                juce::Thread::sleep(20);
                juce::Timer::callPendingTimersSynchronously();
            }
            require(child<SaturationPanel>(*editor).isVisible(), "SAT not shown");
            require(currentGraph.getWidth()<beforeSat.getWidth() && value("sat_on")==1,"SAT navigation");
        }
        auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        juce::MemoryOutputStream png;
        require(juce::PNGImageFormat().writeImageToStream(image, png)
                && folder.getChildFile(juce::String(width)+".png").replaceWithData(png.getData(), png.getDataSize()),
                "editor snapshot");
    }
    juce::MemoryBlock saved;
    p.getStateInformation(saved);
    click(*editor, "B");
    p.setStateInformation(saved.getData(), int(saved.getSize()));
    click(*editor, "B");
    require(value("sat_on") == 1 && value("b11_type") == 2, "stale A/B after host restore");
    click(*editor, "B");
    require(value("sat_on")==0 && value("b11_type")==0, "stored B missing after host restore");
    std::cout << "PASS band selection, input, gain scales, gestures, undo, A/B reopen, 3 snapshots\n";
}
