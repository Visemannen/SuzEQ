#pragma once

namespace ManageChecks
{
using namespace juce;
using Bank=Processor::Snapshots;
using Tag=Bank::Tag;

String order(const Bank& b)
{
    String result;
    for (int i=0;i<b.size();++i) result+=String::charToString(b.idAt(i));
    return result;
}

void model()
{
    for (int scene=0;scene<4;++scene)
    {
        Processor p,restored;
        loadArchive(p,scene);
        auto b=p.snapshotView();
        const auto initial=b.project();
        require(!b.moveSlot('A',-1) && !b.moveSlot('B',1) && !b.moveSlot('Q',1)
                && !b.moveSlot('A',0) && !b.moveSlot('A',2) && !b.setTag("AC",Tag::mint)
                && !b.setTag("",Tag::mint) && !b.setTag("A",Tag(99)) && !b.undo()
                && initial.isEquivalentTo(b.project()),"invalid organization changed state");
        while (b.size()<26) require(b.duplicate('A'),"full bank");
        require(b.assign(0,'A') && b.assign(1,'Z') && b.savePair() && b.pinPair("AZ",1)
                && b.renamePair("AZ","Verse and chorus") && b.rename('Z',"Final take") && b.lock('Z',true),
                "organizer fixture");
        const auto full=b.view();
        for (int i=0;i<25;++i) require(b.moveSlot('Z',-1),"move to first");
        require(b.setTag("AZ",Tag::blue) && !b.setTag("AZ",Tag::blue) && !b.moveSlot('Z',-1),"tag or boundary");
        Bank copy(restored.getAPVTS());
        require(copy.restore(ValueTree::fromXml(*b.project().createXml())) && UndoChecks::same(copy,b)
                && order(copy)=="ZABCDEFGHIJKLMNOPQRSTUVWXY" && copy.locked('Z') && copy.name('Z')=="Final take"
                && copy.toolbar()[1]=="AZ" && copy.pairTitle("AZ")=="Verse and chorus" && copy.tag('Z')==Tag::blue,
                "lost order or metadata");
        for (int i=0;i<26;++i)
        {
            const char id=char('A'+i);
            require(copy.sound(id).isEquivalentTo(full.sound(id)) && !copy.sound(id).hasProperty("color"),
                    "presentation leaked into preset");
        }
        auto damaged=b.project();
        damaged.getChildWithName("Snapshots").getChild(0).setProperty("color","999",nullptr);
        require(copy.restore(damaged) && copy.tag('Z')==Tag::none && copy.tag('A')==Tag::blue
                && copy.locked('Z') && copy.sound('Z').isEquivalentTo(full.sound('Z')),"invalid tag damaged sound");
        for (int i=0;i<26;++i) require(b.undo(),"missing presentation undo");
        require(UndoChecks::same(b,full),"order undo not exact");
        require(b.moveSlot('Z',-1) && b.setTag("AZ",Tag::gold) && b.select('B') && b.markSaved('B',"New take"),
                "audition after organizing");
        const auto pair=b.comparison();
        require(b.undo() && b.undo() && b.active()=='B' && b.comparison()==pair && b.origin('B')=="New take"
                && order(b)==order(full),"undo recalled another sound");
        require(b.setTag("B",Tag::mint) && b.remove('B') && b.duplicate('A') && b.tag('B')==Tag::none,
                "reused letter inherited color");
        for (Tag t:{Tag::coral,Tag::gold,Tag::mint,Tag::blue,Tag::violet,Tag::none})
        {
            require(b.setTag("ABZ",t) && copy.restore(b.project()) && copy.tag('Z')==t && copy.tag('A')==t
                    && copy.tag('B')==t && copy.locked('Z') && copy.toolbar()[1]=="AZ","color round trip");
        }
    }
    LiveChecks::Playing head;
    Processor p,copy;
    p.setPlayHead(&head);
    set(p,"b11_gain",3);
    p.prepareToPlay(48000,64);
    MidiBuffer midi;
    Buffer block(2,64);
    block.clear();
    p.processBlock(block,midi);
    set(p,"b11_gain",9);
    require(LiveChecks::edit(p,[](Bank& b){return b.moveSlot('A',1) && b.setTag("AB",Tag::mint);})
            && std::abs(LiveChecks::gain(p)-9)<.001f,"presentation stopped automation");
    LiveChecks::roundTrip(p,copy);
    require(std::abs(LiveChecks::gain(copy)-3)<.001f && order(copy.snapshotView())=="BA"
            && copy.snapshotView().tag('B')==Tag::mint,"presentation saved playback value");
    std::cout<<"PASS Manage 4 archived banks, 100 moves, undo, colors, identity, live +9 and reopened +3\n";
}

void seed(Processor& p)
{
    p.prepareToPlay(48000,256);
    for (int band:{2,6,11,18})
    {
        const auto k="b"+std::to_string(band)+"_";
        set(p,(k+"on").c_str(),1);
        set(p,(k+"freq").c_str(),band==2 ? 110.f : band==6 ? 390.f : band==11 ? 2500.f : 9500.f);
        set(p,(k+"gain").c_str(),band==2 ? 3.2f : band==6 ? -3.4f : band==11 ? 2.4f : 1.5f);
    }
    require(LiveChecks::add(p),"create C");
    set(p,"b11_gain",3.5f);
    require(LiveChecks::edit(p,[](Bank& b)
    {
        return b.rename('A',"Lead vocal") && b.rename('B',"More air") && b.rename('C',"Warm verse")
            && b.lock('A',true) && b.savePair() && b.renamePair("AC","Lead comparison") && b.pinPair("AC",0);
    }),"named AC");
}

void editor()
{
    int cases=0;
    for (int skin=1;skin<=6;++skin)
    {
        GestureCounter events;
        Processor p,restored;
        seed(p);
        Component host;
        host.setSize(3600,2100);
        host.setVisible(true);
        std::unique_ptr<AudioProcessorEditor> e(p.createEditor());
        host.addAndMakeVisible(*e);
        auto& menu=child<ComboBox>(*e,"skin");
        menu.setSelectedId(skin,sendNotificationSync);
        auto& panel=child<SnapshotPanel>(*e);
        auto& graph=child<EQGraphComponent>(*e);
        graph.setActiveBand(11);
        click(*e,"Snapshots");
        auto button=[&](String id)->TextButton& {return LiveChecks::pairControl(panel,id);};
        auto press=[&](TextButton& b) {
            auto pt=host.getLocalPoint(&b,b.getLocalBounds().getCentre());
            if (!b.isEnabled() || !b.isVisible() || host.getComponentAt(pt)!=&b || !b.onClick)
            {
                LayoutAudit::render(*e,"Manage-failure");
                std::cout<<"hit="<<pt.toString()<<" button="<<b.getBounds().toString()<<" editor="
                         <<e->getBounds().toString()<<" enabled="<<b.isEnabled()<<" visible="<<b.isVisible()<<"\n";
                throw std::runtime_error("unreachable Manage button "+b.getTitle().toStdString());
            }
            b.onClick();
        };
        auto& a=button("A Lead vocal");
        auto& c=button("C Warm verse");
        auto original=p.snapshotView();
        for (auto* param:p.getParameters()) param->addListener(&events);
        for (Point<int> size:{Point<int>{940,520},{1600,900},{912,380}})
        for (float scale:{1.f,2.f})
        {
            e->setScaleFactor(scale);
            e->setSize(size.x,size.y);
            auto area=graph.getBounds();
            auto& view=child<Viewport>(panel);
            view.setViewPosition(0,0);
            press(panel.organize);
            require(panel.isManaging() && !panel.lock.isVisible() && !panel.copy.isVisible()
                    && !button("Move A up").isEnabled() && !button("Move C down").isEnabled(),"mode or limits");
            press(a);
            view.setViewPosition(0,1000);
            press(c);
            require(UndoChecks::same(original,p.snapshotView()) && a.getToggleState() && c.getToggleState(),
                    "selection changed project");
            press(button("Move C up"));
            require(order(p.snapshotView())=="ACB" && c.getY()==52 && c.getToggleState(),"move did not follow C");
            press(button("Actions..."));
            require(!button("Remove  /  A is locked").isEnabled() && button("Lock 1").isEnabled(),
                    "protected selection");
            press(button("Set color..."));
            if (size.x==940 && scale==1)
            {
                Random random(422);
                MidiBuffer midi;
                Buffer audio(2,256);
                float low=0;
                for(int n=0;n<128;++n)
                {
                    for (int i=0;i<256;++i)
                    {
                        const float t=float(n*256+i)/48000.f;
                        low=low*.94f+(random.nextFloat()-.5f)*.10f;
                        float v=low+.12f*std::sin(t*640)+.07f*std::sin(t*1800)+.03f*std::sin(t*12440);
                        for (int ch=0;ch<2;++ch) audio.setSample(ch,i,v);
                    }
                    p.processBlock(audio,midi);
                    if (n%8==7) { Thread::sleep(21); Timer::callPendingTimersSynchronously(); }
                }
            }
            if (size.x==940 && scale==1) LayoutAudit::render(*e,"Manage-"+menu.getText()+"-palette");
            press(button("Mint"));
            auto edited=p.snapshotView();
            require(edited.tag('A')==Tag::mint && edited.tag('C')==Tag::mint && edited.tag('B')==Tag::none
                    && edited.active()=='C' && edited.comparison()=="AC" && edited.locked('A')
                    && edited.toolbar()[0]=="AC" && edited.pairTitle("AC")=="Lead comparison"
                    && original.sound('C').isEquivalentTo(edited.sound('C')),"wrong targets or changed audio");
            if (size.x==940 && scale==1) LayoutAudit::render(*e,"Manage-"+menu.getText());
            if (size.x==912 && scale==1) LayoutAudit::render(*e,"Manage-"+menu.getText()+"-small");
            press(button("Actions..."));
            if (scale==1 && size.x!=1600)
                LayoutAudit::render(*e,"Actions-"+menu.getText()+(size.x==912?"-small":""));
            press(button("Duplicate 2"));
            auto copies=p.snapshotView();
            require(order(copies)=="ACBDE" && copies.active()=='C' && copies.comparison()=="AC"
                    && copies.name('D')=="Lead vocal" && copies.tag('E')==Tag::mint && !copies.locked('D')
                    && copies.sound('E').isEquivalentTo(edited.sound('C')),"wrong group copy");
            UndoChecks::undo(*e);
            require(UndoChecks::same(edited,p.snapshotView()),"group undo");
            press(panel.organize);
            require(!panel.isManaging() && !a.getToggleState() && c.getToggleState()
                    && panel.lock.isVisible() && button("Assign C to slot 2").getToggleState(),"Done did not restore listening");
            if (size.x==940 && scale==1) LayoutAudit::render(*e,"Manage-"+menu.getText()+"-done");
            LiveChecks::roundTrip(p,restored);
            require(UndoChecks::same(edited,restored.snapshotView()),"editor round trip");
            UndoChecks::undo(*e);
            require(order(p.snapshotView())=="ACB" && p.snapshotView().tag('A')==Tag::none
                    && p.snapshotView().tag('C')==Tag::none,"color not undone together");
            UndoChecks::undo(*e);
            require(UndoChecks::same(original,p.snapshotView()) && graph.getBounds()==area && graph.getActiveBand()==11,
                    "undo changed state, graph or active EQ band");
            ++cases;
        }
        e->setScaleFactor(1.f);
        press(panel.organize);
        press(a);
        press(button("Clear"));
        require(!a.getToggleState() && !button("Actions...").isEnabled(),"Clear should reset selection");
        press(a);
        press(button("Actions..."));
        press(button("Set color..."));
        press(button("Back"));
        require(a.getToggleState() && UndoChecks::same(original,p.snapshotView()),"Back changed selection or color");
        press(a);
        auto& b=button("B More air");
        press(b);
        press(button("Actions..."));
        press(button("Lock 1"));
        require(p.snapshotView().locked('B'),"group lock button");
        press(button("Actions..."));
        press(button("Unlock 1"));
        require(UndoChecks::same(original,p.snapshotView()),"group unlock button");
        auto request=[&]
        {
            press(button("Actions..."));
            auto& remove=button("Remove...");
            auto at=host.getLocalPoint(&remove,remove.getLocalBounds().getCentre());
            press(remove);
            require(host.getComponentAt(at)==&button("Cancel"),"double click could delete");
        };
        request();
        press(button("Cancel"));
        require(UndoChecks::same(original,p.snapshotView()),"cancel removed letter");
        request();
        press(button("Remove 1"));
        require(p.snapshotView().size()==2 && !p.snapshotView().contains('B') && panel.isManaging()
                && !button("Actions...").isEnabled(),"remove or selection");
        UndoChecks::undo(*e);
        require(UndoChecks::same(original,p.snapshotView()) && graph.getActiveBand()==11,"remove undo");
        press(b);
        request();
        require(LiveChecks::edit(p,[](Bank& bank){return bank.rename('B',"Edited");}),"edit during question");
        press(button("Remove 1"));
        require(p.snapshotView().name('B')=="Edited","stale question removed altered letter");
        request();
        LiveChecks::roundTrip(restored,p);
        press(button("Remove 1"));
        require(UndoChecks::same(restored.snapshotView(),p.snapshotView()) && !panel.isManaging(),"stale project");
        press(panel.organize);
        press(LiveChecks::pairControl(*e,"Saved pairs"));
        require(panel.showingPairs() && !panel.isManaging(),"manager leaked into pairs");
        for(auto* param:p.getParameters()) param->removeListener(&events);
        require(!events.starts && !events.ends && !events.changes,"Manage touched automation");
    }
    require(cases==36,"incomplete Manage coverage");
    std::cout<<"PASS Manage 36 style/size/scale cases, locks, pairs, graph, restore and no parameter writes\n";
}
void groups()
{
    using G=Bank::Group;
    for (int n=2;n<=26;++n)
    {
        Processor p;
        auto b=p.snapshotView();
        require(b.rename('A',"Original") && b.savePair() && b.pinPair("AB",0)
                && b.lock('A',true) && b.setTag("AB",Tag::mint) && b.moveSlot('B',-1),"group fixture");
        while (b.size()<n) require(b.duplicate('A'),"fill group");
        require(b.recallPair("AB"),"return to pair");
        const auto base=b.view();
        auto g=b.view();
        for (auto op:{G::lock,G::unlock,G::duplicate,G::remove})
            for (auto invalid:{"","?","AA","BB","A!"})
                require(!g.editGroup(invalid,op) && !g.undo(),"invalid group edited history");
        require(!g.editGroup("AB",G::remove) && !g.editGroup("B",G::remove)
                && !g.editGroup("AB",G::unlock) && !g.undo() && UndoChecks::same(g,base),"protected group");
        require(g.editGroup("AB",G::lock) && g.locked('B') && g.editGroup("AB",G::unlock)
                && !g.locked('A') && !g.locked('B') && g.undo() && g.locked('A') && g.locked('B')
                && g.undo() && !g.undo() && UndoChecks::same(g,base),"group lock or undo");
        if (n>24)
            require(!g.editGroup("AB",G::duplicate) && !g.undo() && UndoChecks::same(g,base),"partial duplicate");
        else
        {
            const char dest=g.nextFree();
            require(g.editGroup("AB",G::duplicate) && g.size()==n+2 && g.active()==base.active()
                    && g.comparison()=="AB" && g.name(dest+1)=="Original" && g.tag(dest+1)==Tag::mint
                    && !g.locked(dest+1) && g.select(dest) && g.undo() && !g.undo()
                    && UndoChecks::same(g,base),"duplicate or undo from new letter");
        }
        if (n>=4)
        {
            require(g.editGroup("CD",G::remove) && g.size()==n-2 && g.toolbar()[0]=="AB"
                    && g.undo() && !g.undo() && UndoChecks::same(g,base),"group remove or undo");
            require(g.assign(0,'C') && g.savePair() && g.pinPair("CB",1) && g.recallPair("AB")
                    && !g.editGroup("DC",G::remove) && g.contains('D') && g.toolbar()[1]=="CB","linked deletion");
            require(g.editGroup("AB",G::lock) && g.select('B') && g.markSaved('B',"New take")
                    && g.undo() && g.active()=='B' && g.origin('B')=="New take","group undo rewound listening");
        }
    }
    std::cout<<"PASS Actions 25 sizes, capacity, protected pairs, group lock, removal and undo\n";
}
void run() { model(); groups(); editor(); }
}
