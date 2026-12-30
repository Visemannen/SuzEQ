#pragma once
namespace LiveChecks
{
void pairStorage()
{
    Processor p,copy;
    p.prepareToPlay(48000,64);
    for (int i=0;i<26;++i)
    {
        if (i==1) choose(p,'B');
        if (i>=2) require(add(p),"cannot create pair member");
        set(p,"b11_gain",float(i-12));
    }
    require(edit(p,[](Bank& b)
    {
        for (auto k : {"AD","BM","CK","EZ","GH","RS"})
            if (!b.assign(0,k[0]) || !b.assign(1,k[1]) || !b.savePair()) return false;
        return !b.assign(1,'R') && !b.assign(0,'?') && !b.savePair() && !b.recallPair("AB")
            && b.pinPair("AD",0) && b.pinPair("BM",1) && b.pinPair("EZ",2)
            && !b.pinPair("AD",2) && !b.pinPair("XY",1) && !b.pinPair("GH",3)
            && b.renamePair("CK","Vocal & bass <1>") && b.rename('C',"Clear")
            && b.lock('K',true) && b.recallPair("CK") && b.select('C');
    }),"pair setup");
    const auto original=p.snapshotView();
    require(original.comparison()=="CK" && original.active()=='C' && std::abs(gain(p)+10)<.001,"pair C");
    GestureCounter events;
    for (auto* param : p.getParameters()) param->addListener(&events);
    const bool pinned=edit(p,[](Bank& b)
    {
        return b.pinPair("CK",1) && b.saved("BM") && b.movePin(1,0) && b.pinPair({},2)
            && b.pinPair("GH",2) && !b.movePin(0,4);
    });
    for (auto* param : p.getParameters()) param->removeListener(&events);
    require(pinned && !events.starts && !events.ends && !events.changes,"pin wrote automation");
    roundTrip(p,copy);
    auto view=copy.snapshotView();
    require(view.comparison()=="CK" && view.pairs().size()==6 && view.active()=='C'
            && view.pairTitle("CK")=="Vocal & bass <1>" && view.locked('K')
            && view.toolbar()==std::array<juce::String,3>{"CK","AD","GH"},"pair recall");
    require(!view.sound('C').hasProperty("compare") && !view.sound('C').hasProperty("pairs")
            && !view.sound('C').getChildWithName("Snapshots").isValid(),"preset leaked pairs");
    require(edit(copy,[](Bank& b){return b.recallPair("BM");}) && std::abs(gain(copy))<.001,"remembered M");
    require(edit(copy,[](Bank& b){return b.recallPair("CK");}) && std::abs(gain(copy)+10)<.001,"remembered C");
    choose(copy,'K');
    require(std::abs(gain(copy)+2)<.001 && copy.snapshotView().comparison()=="CK","locked pair switched sides");
    for (char id='A';id<='Z';++id)
        require(original.sound(id).createXml()->isEquivalentTo(copy.snapshotView().sound(id).createXml().get(),true),"pair changed audio");
    require(edit(copy,[](Bank& b)
    {
        return b.remove('C') && !b.saved("CK") && b.toolbar()[0].isEmpty() && b.duplicate('K')
            && b.contains('C') && !b.saved("CK") && b.undo() && b.undo()
            && b.saved("CK") && b.toolbar()[0]=="CK" && b.removePair("CK") && b.contains('K')
            && b.contains('C') && b.toolbar()[0].isEmpty() && b.undo() && b.saved("CK");
    }),"stale link after deletion or undo");
    for (bool legacy : {true,false})
    {
        auto tree=original.project();
        auto list=tree.getChildWithName("Snapshots");
        if (legacy)
        {
            for (auto name : {"compare","pairs","pin0","pin1","pin2","nameCK"}) list.removeProperty(name,nullptr);
        }
        else
        {
            list.setProperty("compare","WW",nullptr);
            list.setProperty("pairs","ADAADAAAA!?",nullptr);
            list.setProperty("pin0","XY",nullptr);
        }
        Bank recovered(copy.getAPVTS());
        require(recovered.restore(tree) && recovered.active()=='C' && recovered.pairs().empty()
                && recovered.size()==26 && recovered.side(0)=='C' && recovered.side(1)!='C'
                && recovered.locked('K') && recovered.sound('C').isEquivalentTo(original.sound('C')),
                "invalid pair metadata lost snapshots");
    }
    std::cout<<"PASS 6 saved pairs, linked slots, 26 sounds, pins, legacy import, malformed links, reuse, undo, no host events\n";
}

juce::TextButton& pairControl(juce::Component& parent,const juce::String& name)
{
    std::function<juce::TextButton*(juce::Component&)> find=[&](auto& c)->juce::TextButton*
    {
        for (auto* child : c.getChildren())
        {
            if (!child->isVisible()) continue;
            if (auto* b=dynamic_cast<juce::TextButton*>(child))
                if (b->getName()==name || b->getComponentID()==name) return b;
            if (auto* b=find(*child)) return b;
        }
        return nullptr;
    };
    auto* button=find(parent);
    if (!button) throw std::runtime_error("missing pair control "+name.toStdString());
    return *button;
}

void pairEditor()
{
    Processor p,restored;
    p.prepareToPlay(48000,64);
    require(edit(p,[](Bank& b)
    {
        while (b.size()<26) if (!b.duplicate('A')) return false;
        for (auto k : {"AD","BM","CK","EZ","GH","RS"})
            if (!b.assign(0,k[0]) || !b.assign(1,k[1]) || !b.savePair()) return false;
        return b.recallPair("AD") && b.select('A');
    }),"editor pairs setup");
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto& pane=child<SnapshotPanel>(*editor);
    auto press=[&](const juce::String& id)
    {
        auto& b=pairControl(*editor,id);
        require(b.isEnabled() && b.onClick!=nullptr,"pair button not enabled");
        b.onClick();
    };
    auto picture=[&](const juce::String& id)
    {
        auto folder=juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/editor");
        auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        juce::MemoryOutputStream png;
        require(folder.createDirectory().wasOk() && juce::PNGImageFormat().writeImageToStream(image,png)
                && folder.getChildFile("Pairs-"+id+".png").replaceWithData(png.getData(),png.getDataSize()),"pair picture");
    };
    editor->setSize(940,560);
    press("Saved pairs");
    require(pane.isVisible() && pane.showingPairs(),"pairs tab");
    press("Pin AD");press("Pin BM");press("Pin EZ");press("Pin CK");
    click(pane,"Cancel");
    require(p.snapshotView().toolbar()[1]=="BM","cancel replaced favorite");
    press("Pin CK");
    picture("replace");
    press("replace2");
    require(p.snapshotView().toolbar()[1]=="CK" && p.snapshotView().saved("BM") && p.snapshotView().active()=='A',"replace link");
    press("pin2");
    require(p.snapshotView().active()=='K',"shortcut recall");
    press("pin2");
    require(p.snapshotView().active()=='C',"shortcut toggle");
    picture("panel");
    juce::Component& shortcut=pairControl(*editor,"pin2");
    require(shortcut.keyPressed(juce::KeyPress(juce::KeyPress::leftKey,juce::ModifierKeys::altModifier,0))
            && p.snapshotView().toolbar()[0]=="CK","keyboard order");
    auto drag=[&](const juce::String& id,int dx)
    {
        juce::Component& b=pairControl(*editor,id);
        auto start=b.getLocalBounds().getCentre().toFloat();
        auto now=juce::Time::getCurrentTime();
        const auto mouse=juce::Desktop::getInstance().getMainMouseSource();
        auto event=[&](float x,int flags)
        {
            return juce::MouseEvent(mouse,start.translated(x,0),juce::ModifierKeys(flags),1,0,0,0,0,
                                    &b,&b,now,start,now,1,x!=0);
        };
        b.mouseDown(event(0,juce::ModifierKeys::leftButtonModifier));
        b.mouseDrag(event(float(dx),juce::ModifierKeys::leftButtonModifier));
        b.mouseUp(event(float(dx),0));
    };
    drag("pin1",122);
    require(p.snapshotView().toolbar()[2]=="CK" && p.snapshotView().active()=='C',"drag changed sound or missed shortcut");
    drag("pin3",-122);
    press("Unpin CK");press("Pin RS");
    require(p.snapshotView().toolbar()[0]=="RS" && p.snapshotView().saved("CK"),"unpin");
    click(pane,"Manage pairs");
    press("Rename pair CK");
    auto& input=child<juce::TextEditor>(*editor);
    input.setText("Vocal mix",false);
    auto commit=input.onReturnKey;
    commit();
    require(p.snapshotView().pairTitle("CK")=="Vocal mix","rename pair");
    click(*editor,"Snapshots");
    press("Assign C to slot 1");
    for (auto name : {"Assign G to slot 2","Assign K to slot 2","Assign O to slot 2"}) press(name);
    require(p.snapshotView().comparison()=="CO" && p.snapshotView().active()=='O',"numbered panel choices");
    require(!pairControl(*editor,"Assign C to slot 2").isEnabled(),"other side was available");
    press("compare");press("savePair");
    require(pane.showingPairs() && p.snapshotView().saved("CO") && p.snapshotView().active()=='C',"save pair from toolbar");
    press("Pin CO");press("replace3");
    click(*editor,"Snapshots");
    picture("slots");
    for (int width : {912,940,1600})
    {
        editor->setSize(width,width==912?380:width==940?560:900);
        press("slot2");
        require(editor->keyPressed(juce::KeyPress('Z')) && p.snapshotView().comparison()=="CZ","picker key");
        if (width==940) picture("grid");
        require(editor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),"picker escape");
        press("pin3");
        require(p.snapshotView().comparison()=="CO" && p.snapshotView().active()=='C',"return to pair");
        press("Saved pairs");
        press("Pin EZ");
        for (auto id : {"replace1","replace2","replace3"})
            require(pane.getLocalBounds().contains(pairControl(pane,id).getBounds()),"replacement clipped");
        click(pane,"Cancel");
        click(*editor,"Snapshots");
    }
    roundTrip(p,restored);
    editor.reset(restored.createEditor());
    press("pin3");
    require(restored.snapshotView().active()=='O' && restored.snapshotView().comparison()=="CO"
            && restored.snapshotView().pairTitle("CK")=="Vocal mix","toolbar after reopen");
    std::cout<<"PASS 6A editor, direct slots, CGKO, grid, favorite replacement, cancel, rename, recall and reopening\n";
}

void pairLayout()
{
    Processor p;
    p.prepareToPlay(48000,64);
    juce::Component host;
    host.setSize(5200,3100);
    host.setVisible(true);
    std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
    host.addAndMakeVisible(*e);
    auto& pane=child<SnapshotPanel>(*e);
    auto& graph=child<EQGraphComponent>(*e);
    auto& strip=child<BandControlPanel>(*e);
    auto layout=[&]
    {
        std::vector<juce::Rectangle<int>> boxes { e->getBounds(),graph.getBounds(),strip.getBounds(),pane.getBounds() };
        for (auto* c:e->getChildren()) if (c->isVisible() && dynamic_cast<juce::Button*>(c)) boxes.push_back(c->getBounds());
        return boxes;
    };
    click(*e,"Snapshots");
    const auto fixed=layout();
    for (int n=3;n<=26;++n)
    {
        click(*e,"+ New snapshot");
        require(p.snapshotView().size()==n && layout()==fixed,"snapshot count moved editor controls");
    }
    for (int n=0;n<6;++n)
    {
        pairControl(*e,"savePair").onClick();
        require(layout()==fixed,"saving favorite changed geometry");
        click(*e,"Snapshots");
        pairControl(*e,"Assign "+juce::String::charToString('A'+n)+" to slot 2").onClick();
    }
    require(p.snapshotView().pairs().size()==6,"layout favorites");
    auto& skin=child<juce::ComboBox>(*e,"skin");
    int total=0,hits=0;
    auto sweep=[&]
    {
        for (int id=1;id<=6;++id)
        {
            skin.setSelectedId(id,juce::sendNotificationSync);
            for (auto size : {juce::Point<int>(912,380),{912,900},{940,520},{1031,603},{1366,768},{1600,380},{1600,900}})
            {
                e->setSize(size.x,size.y);
                for (float scale : {1.f,1.25f,1.5f,1.75f,2.f,2.5f,3.f})
                {
                    e->setScaleFactor(scale);
                    auto outer=host.getLocalArea(e.get(),e->getLocalBounds());
                    require(std::abs(outer.getWidth()-size.x*scale)<=1 && std::abs(outer.getHeight()-size.y*scale)<=1,"wrong host scale");
                    auto check=[&](juce::Component& parent)
                    {
                        for (auto* c:parent.getChildren())
                        {
                            if (!c->isVisible() || !dynamic_cast<juce::Button*>(c)) continue;
                            require(parent.getLocalBounds().contains(c->getBounds()),"button outside parent");
                            auto pt=host.getLocalPoint(c,c->getLocalBounds().getCentre());
                            if (host.getComponentAt(pt)!=c)
                                throw std::runtime_error("scaled hit missed "+c->getName().toStdString());
                            ++hits;
                        }
                    };
                    const auto openGraph=graph.getBounds();
                    require(!pane.getBounds().intersects(openGraph),"panel overlaps scaled graph");
                    check(*e);check(pane);check(strip);
                    pairControl(*e,"Saved pairs").onClick();
                    require(pane.isVisible() && pane.showingPairs(),"wrong panel after switching");
                    check(*e);check(pane);
                    require(graph.getBounds()==openGraph,"pairs moved graph");
                    click(*e,"Snapshots");
                    click(*e,"Snapshots");
                    check(*e);
                    require(graph.getHeight()==openGraph.getHeight() && graph.getY()==openGraph.getY(),"opening panel changed graph height");
                    click(*e,"Snapshots");
                    require(graph.getBounds()==openGraph && host.getLocalArea(e.get(),e->getLocalBounds())==outer,"opening panel moved editor");
                    ++total;
                }
            }
        }
        e->setScaleFactor(1.f);
        e->setSize(940,520);
    };
    sweep();
    require(layout()==fixed,"geometry drift after resize");
    // The clean header hides empty pins. Repeat the complete sweep with
    // three real shortcuts to retain every hit check from the 6A layout.
    const auto bank=p.snapshotView();
    const auto listen=pairControl(*e,"listen1").getBounds();
    pairControl(*e,"Saved pairs").onClick();
    for (int n=0;n<3;++n)
    {
        pairControl(pane,"Pin "+bank.pairs()[n].key).onClick();
        require(pairControl(*e,"pin"+juce::String(n+1)).isVisible(),"used pin hidden");
        require(pairControl(*e,"listen1").getBounds()==listen,"pin moved direct comparison");
    }
    click(*e,"Snapshots");
    const auto withPins=layout();
    sweep();
    require(layout()==withPins && hits>=54096 && total==588,"missing hits or drift with pins");
    pairControl(*e,"Saved pairs").onClick();
    for (int n=0;n<3;++n) pairControl(pane,"Unpin "+bank.pairs()[n].key).onClick();
    click(*e,"Snapshots");
    require(layout()==fixed && p.snapshotView().pairs().size()==6,"unpin changed layout or saved pairs");
    std::cout<<"PASS fixed layout for 2-26 snapshots, 6 favorites, "<<total<<" size/skin/scale cases and "<<hits<<" button hits\n";
}
}
