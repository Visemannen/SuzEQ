#pragma once

namespace UndoChecks
{
using namespace LiveChecks;

void undo(juce::AudioProcessorEditor& editor)
{
    require(editor.keyPressed(juce::KeyPress('z',juce::ModifierKeys::commandModifier,0)),"Ctrl+Z ignored");
}

bool same(const Bank& a,const Bank& b)
{
    return a.project().createXml()->isEquivalentTo(b.project().createXml().get(),false);
}

void lockedCopy(int size,bool legacy,bool playing)
{
    Playing head;
    head.running=playing;
    head.recording=playing;
    Processor seed,p,reopened;
    if (legacy) loadArchive(seed,1);
    set(seed,"b11_on",1); set(seed,"b11_type",0); set(seed,"b11_gain",3);
    set(seed,"sat_on",0);
    const auto name=juce::String::fromUTF8("Lead \xe2\x80\x94 Original & <1>");
    require(edit(seed,[&](Bank& b)
    {
        return b.rename('A',name) && b.markSaved('A',"Voice") && b.savePair()
            && b.renamePair("AB","Main") && b.pinPair("AB",0);
    }),"named locked source");
    while (seed.snapshotView().size()<size) require(add(seed),"fill before lock");
    require(edit(seed,[](Bank& b){return b.recallPair("AB");}),"return to A");
    roundTrip(seed,p);
    p.setPlayHead(&head);
    p.prepareToPlay(48000,64);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    const auto original=p.snapshotView();
    require(original.active()=='A' && original.name('A')==name && original.toolbar()[0]=="AB",
            "unexpected original");
    click(*editor,"Snapshots");
    click(child<SnapshotPanel>(*editor),"Lock");
    const auto locked=p.snapshotView();
    require(locked.locked('A') && !child<BandControlPanel>(*editor).isEnabled(),"lock controls");
    auto verify=[&](const Bank& wanted)
    {
        require(same(p.snapshotView(),wanted),"unexpected live bank");
        roundTrip(p,reopened);
        require(same(reopened.snapshotView(),wanted),"changed on reopen");
    };
    juce::MidiBuffer midi;
    Buffer block(2,64);
    for (float db:{-9.f,7.f,11.f})
    {
        {
            SuzEQ::HostInput queue(playing);
            set(p,"b11_gain",db);
            set(p,"sat_pos",float(db>0));
        }
        block.clear();
        p.processBlock(block,midi);
        require(std::abs(gain(p)-db)<.001f,"locked live automation lost");
        verify(locked);
    }
    require(!edit(p,[](Bank& b){return b.rename('A',"Denied");}) &&
            !edit(p,[](Bank& b){return b.copyTo('B','A');}) &&
            !edit(p,[](Bank& b){return b.remove('A');}),"locked action accepted");
    const char id=locked.nextFree();
    if (id)
    {
        click(*editor,"+ New snapshot");
        auto copied=p.snapshotView();
        require(copied.active()==id && copied.size()==size+1 && !copied.locked(id)
                && child<BandControlPanel>(*editor).isEnabled() && copied.origin(id)=="Voice"
                && copied.sound(id).isEquivalentTo(locked.sound('A')) && std::abs(gain(p)-3)<.001f,
                "copy must use the stored source");
        verify(copied);
        require(edit(p,[&](Bank& b){return b.rename(id,"Verse");}),"rename copy");
        const auto named=p.snapshotView();
        auto& eq=child<EQGraphComponent>(*editor);
        eq.notifyDragStarted(11);
        for (int i=0;i<8;++i) eq.bandNodeDragged(11,800.f+i*20,6.f+i*.5f);
        eq.notifyDragEnded(11);
        auto edited=p.snapshotView();
        require(edited.modified(id) && edited.name(id)=="Verse" && edited.locked('A')
                && edited.name('A')==name && edited.sound('A').isEquivalentTo(original.sound('A'))
                && edited.toolbar()[0]=="AB" && edited.pairTitle("AB")=="Main"
                && std::abs(gain(p)-9.5f)<.001,"copy edit leaked");
        verify(edited);
        require(!edit(p,[](Bank& b){return b.undo(true);}),"menu skipped a parameter edit");
        editor.reset();
        editor.reset(p.createEditor());
        undo(*editor); verify(named);
        require(editor->keyPressed(juce::KeyPress('z',juce::ModifierKeys::commandModifier |
                juce::ModifierKeys::shiftModifier,0)),"Ctrl+Shift+Z ignored");
        verify(edited);
        undo(*editor); verify(named);
        undo(*editor); verify(copied);
        undo(*editor); verify(locked);
        require(!child<BandControlPanel>(*editor).isEnabled(),"lock lost after undo");
    }
    else require(!add(p) && same(p.snapshotView(),locked),"overflow copy");
    undo(*editor);
    verify(original);
    require(child<BandControlPanel>(*editor).isEnabled() && !edit(p,[](Bank& b){return b.undo();}),
            "incorrect undo depth after unlock");
    p.setPlayHead(nullptr);
}

void run()
{
    int failures=0;
    auto expect=[&](bool ok,const juce::String& label)
    {
        if (!ok) {std::cerr<<"FAIL undo "<<label<<"\n"; ++failures;}
    };
    {
        Processor p;
        std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
        const auto initial=p.snapshotView();
        undo(*editor);
        expect(same(initial,p.snapshotView()) && !edit(p,[](Bank& b){return b.undo(true);}),"empty command");
        bool empty=false;
        for(auto* c:editor->getChildren())
            if(c->getName()=="Undo" && !c->isEnabled()) empty=true;
        expect(empty,"missing disabled Undo on empty bank");
        require(edit(p,[](Bank& b){return b.rename('A',"Lead");}),"rename before redo");
        undo(*editor);
        expect(editor->keyPressed(juce::KeyPress('y',juce::ModifierKeys::commandModifier,0))
               && p.snapshotView().name('A')=="Lead","missing Ctrl+Y");
    }
    for (auto id:{"sat_pos","sat_on","an_pre","an_post"})
    for (bool graph:{false,true})
    {
        Processor p;
        p.prepareToPlay(48000,64);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
        // Keep the graph size fixed. A real resize deliberately ends its drag.
        // Show the SAT attachment when testing its PRE/POST button.
        if (juce::String(id)=="sat_on") click(*editor,"Snapshots");
        if (juce::String(id)=="sat_pos") click(*editor,"Saturation");
        const auto initial=p.snapshotView();
        auto& eq=child<EQGraphComponent>(*editor);
        auto& knob=child<juce::Slider>(child<BandControlPanel>(*editor),"knob-gain");
        if (graph) eq.notifyDragStarted(11);
        else knob.onDragStart();
        for (int i=1;i<=12;++i)
        {
            if (graph) eq.bandNodeDragged(11,750.f+50*i,float(i)/2);
            else knob.setValue(i*.5,juce::sendNotificationSync);
            if (i==4 || i==8)
            {
                SuzEQ::HostInput queue(true);
                set(p,id,1-p.getAPVTS().getRawParameterValue(id)->load());
            }
        }
        if (graph) eq.notifyDragEnded(11);
        else knob.onDragEnd();
        require(std::abs(gain(p)-6)<.001f,"incomplete drag");
        undo(*editor);
        expect(same(p.snapshotView(),initial),juce::String(graph?"graph ":"knob ")+id+
               " returned to "+juce::String(gain(p),2));
        expect(!edit(p,[](Bank& b){return b.undo();}),juce::String("extra step ")+id);
    }

    {
        Processor p;
        Bank b(p.getAPVTS());
        const auto initial=b.view();
        require(b.editGroup("AB",Bank::Group::duplicate) && b.editGroup("CD",Bank::Group::lock)
            && b.rename('A',"Original") && b.setTag("AC",Bank::Tag::mint) && b.moveSlot('D',-1)
            && b.savePair() && b.renamePair("AB","Main") && b.pinPair("AB",1),"history setup");
        const auto full=b.view();
        require(b.jump(0,b.timeline().version) && same(b,initial) &&
                b.jump(8,b.timeline().version) && same(b,full),"group redo jump");
        require(b.restore(initial.project()) && !b.redo() && !b.undo(),"history in restored bank");
    }
    for (int mode=0;mode<5;++mode)
    {
        Processor p;
        auto& params=p.getAPVTS();
        Bank bank(params);
        require(bank.savePair(),"save pair");
        const auto before=bank.view();
        auto op=[&]
        {
            switch (mode)
            {
                case 0: return bank.rename('A',"Lead");
                case 1: return bank.renamePair("AB","Main");
                case 2: return bank.flat('A',p.getDefaultAPVTSState());
                case 3: return bank.replace('B',bank.sound('A'),"Guitar");
                default: return bank.copyTo('A','B');
            }
        };
        require(op(),"initial snapshot command rejected");
        const auto after=bank.view();
        require(same(before,after)==(mode==4),"unexpected first command result");
        for (int i=0;i<35;++i) require(op(),"valid repeated command rejected");
        require(same(bank,after),"unchanged command changed project");
        if (!same(before,after))
            expect(bank.undo() && same(bank,before),"repeated command "+juce::String(mode));
        expect(bank.undo() && bank.pairs().empty() && !bank.undo(),"empty history step "+juce::String(mode));
    }
    require(!failures,"undo regression");
    std::cout<<"PASS 8 interrupted drags and 5 repeated snapshot commands\n";
    for (int size:{2,6,25,26})
        for (bool legacy:{false,true})
            for (bool playing:{false,true}) lockedCopy(size,legacy,playing);
    std::cout<<"PASS 16 lock, host changes, editable copy, menu and Ctrl+Z, close and reopen cases\n";
    Processor p;
    Bank bank(p.getAPVTS());
    for (int i=1;i<=108;++i)
        require(bank.rename('A',"Take "+juce::String(i)),"history fill");
    for (int i=107;i>=8;--i)
        require(bank.undo() && bank.name('A')=="Take "+juce::String(i),"history order");
    require(!bank.undo(),"history exceeded 100 steps");
    for (int i=9;i<=108;++i)
        require(bank.redo() && bank.name('A')=="Take "+juce::String(i),"redo order");
    auto end=bank.timeline(true);
    require(!bank.redo() && bank.jump(0,end.version) && !bank.jump(100,end.version),"stale history");
    require(bank.select('B') && bank.rename('A',"Take 8") && bank.redo(),"listening cleared redo");
    require(bank.rename('B',"Next") && !bank.redo(),"branch kept redo");
    std::cout<<"PASS last 100 actual changes retained in order\n";
}
}
