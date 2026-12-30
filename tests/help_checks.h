#pragma once

struct HelpChecks
{
    template<class Host>
    static void keys(Host& host)
    {
        using namespace juce;
        int steps=0, clipped=0, lost=0;
        for(int skin=1; skin<=6; ++skin)
        {
            GestureCounter events;
            Processor p;
            p.prepareToPlay(48000,64);
            std::unique_ptr<AudioProcessorEditor> editor(p.createEditor());
            host.addAndMakeVisible(*editor);
            child<ComboBox>(*editor,"skin").setSelectedId(skin,sendNotificationSync);
            auto& help=LiveChecks::pairControl(*editor,"Help");
            MemoryBlock before,after;
            p.getStateInformation(before);
            for(auto* param:p.getParameters()) param->addListener(&events);
            for(Point<int> size:{Point<int>{912,380},{940,520},{1600,900}})
            {
                editor->setSize(size.x,size.y);
                host.enter(help);
                auto& h=child<HelpOverlay>(*editor);
                host.send(KeyPress::tabKey,ModifierKeys::shiftModifier);
                require(h.exitButton.hasKeyboardFocus(false),"Shift+Tab escaped Quick Help");
                host.send(KeyPress::escapeKey);
                host.enter(help);
                host.send(KeyPress::tabKey);
                require(h.manual.hasKeyboardFocus(false),"Tab escaped Quick Help");
                host.send(KeyPress::returnKey);
                require(h.search.hasKeyboardFocus(false) && h.links.size()==42,"guide search or topic count");
                for(int n=0;n<12 && !h.sidebar.hasKeyboardFocus(false);++n)
                {
                    host.send(KeyPress::tabKey);
                    require(h.hasKeyboardFocus(true),"Tab escaped guide");
                }
                require(h.sidebar.hasKeyboardFocus(false),"guide sidebar not reachable");
                for(int step=0;step<83;++step)
                {
                    const int index=step<42 ? step : 82-step;
                    host.send(KeyPress::tabKey,step<42 ? 0 : ModifierKeys::shiftModifier);
                    auto& b=*h.links[index];
                    require(b.hasKeyboardFocus(false),"Tab skipped guide topic");
                    if(!h.sidebar.getViewArea().contains(b.getBounds())) ++clipped;
                    if(step<42)
                    {
                        host.send(KeyPress::returnKey,ModifierKeys::ctrlModifier,true);
                        host.send(KeyPress::returnKey);
                        auto& t=SuzEQHelp::articles()[size_t(index)];
                        auto* info=h.article.getAccessibilityHandler();
                        require(b.getToggleState() && info && info->getTitle()==t.title &&
                                info->getDescription().contains(t.intro) && info->getHelp().contains(t.tip),
                                "guide article not exposed to accessibility");
                    }
                    ++steps;
                }
                editor->setSize(1600,900);
                editor->setSize(size.x,size.y);
                if(!h.links[0]->hasKeyboardFocus(false) ||
                   !h.sidebar.getViewArea().contains(h.links[0]->getBounds())) ++lost;
                host.send(KeyPress::escapeKey);
                require(!h.isVisible() && help.hasKeyboardFocus(false),"Escape failed to return focus to Help");
            }
            p.getStateInformation(after);
            for(auto* param:p.getParameters()) param->removeListener(&events);
            require(before==after && !events.starts && !events.ends && !events.changes,"guide changed project");
        }
        std::cout<<"GUIDE Tab steps="<<steps<<" clipped="<<clipped<<" lost after resize="<<lost<<std::endl;
        require(steps==1494 && !clipped && !lost,"guide keyboard focus offscreen");
    }

    static void run()
    {
        using namespace juce;
        using Look = SuzEQLookAndFeel;
        Processor p;
        p.prepareToPlay(48000,256);
        for (auto band : {2,6,11,18})
        {
            auto k = "b"+std::to_string(band)+"_";
            set(p,(k+"on").c_str(),1);
            set(p,(k+"gain").c_str(),band==6 ? -3.f : 2.4f);
            set(p,(k+"freq").c_str(),band==2 ? 110.f : band==6 ? 390.f : band==11 ? 2500.f : 9400.f);
        }
        std::unique_ptr<AudioProcessorEditor> editor(p.createEditor());
        editor->setVisible(true); // JUCE excludes invisible parents from pointer hit tests.
        auto& menu=child<ComboBox>(*editor,"skin");
        auto& panel=child<BandControlPanel>(*editor);
        auto& graph=child<EQGraphComponent>(*editor);
        graph.setActiveBand(11);
        auto& snaps=child<SnapshotPanel>(*editor);
        auto folder=File::getCurrentWorkingDirectory().getChildFile("out/reports/help");
        require(folder.createDirectory().wasOk(),"help directory");
        MidiBuffer midi;
        Buffer signal(2,256);
        Random noise(3701);
        for (int n=0;n<64;++n)
        {
            for (int i=0;i<256;++i)
            {
                const float f=float(n*256+i)/48000.f;
                const float v=.08f*std::sin(f*720.f)+.06f*std::sin(f*2630.f)+.014f*(noise.nextFloat()-.5f);
                for (int ch=0;ch<2;++ch) signal.setSample(ch,i,v);
            }
            p.processBlock(signal,midi);
            if (n%8==7) { Thread::sleep(21); Timer::callPendingTimersSynchronously(); }
        }
        auto picture=[&](String label)
        {
            auto image=editor->createComponentSnapshot(editor->getLocalBounds());
            MemoryOutputStream data;
            require(PNGImageFormat().writeImageToStream(image,data)
                && folder.getChildFile(menu.getText()+"-"+label+"-"+String(editor->getWidth())+".png")
                    .replaceWithData(data.getData(),data.getDataSize()),"help capture");
        };
        MemoryBlock before, after;
        p.getStateInformation(before);
        auto undo=p.getUndoManager().getNumActionsInCurrentTransaction();
        GestureCounter events;
        for (auto* param : p.getParameters()) param->addListener(&events);
        int tours=0, cards=0;
        for (int id=1; id<=6; ++id)
        {
            menu.setSelectedId(id,sendNotificationSync);
            click(*editor,"?");
            auto& h=child<HelpOverlay>(*editor);
            require(h.isVisible() && h.demo.isVisible(),"Quick Help should open on Bell Q");
            auto pointer=[&h](String id)
            {
                auto point=h.locate(id)->box.getCentre().toFloat();
                return MouseEvent(Desktop::getInstance().getMainMouseSource(),point,{},1,0,0,0,0,
                                  &h,&h,Time::getCurrentTime(),point,{},1,false);
            };
            h.mouseMove(pointer("plus"));
            h.timerCallback();
            require(h.active=="plus","mouse hover");
            h.mouseDown(pointer("plus"));
            h.mouseMove(pointer("skin"));
            h.timerCallback();
            require(h.active=="plus" && h.pinned,"click did not pin");
            h.keyPressed(KeyPress(KeyPress::rightKey));
            require(h.active=="swap","keyboard target");
            require(!editor->keyPressed(KeyPress(KeyPress::deleteKey)), "help leaked Delete");
            require(!editor->keyPressed(KeyPress('z',ModifierKeys::commandModifier,0)), "help leaked undo");
            for (int w : {912,940,1600})
            {
                editor->setSize(w,w==912 ? 380 : w==940 ? 520 : 900);
                h.close();
                auto& shortcut=child<TextButton>(*editor,"aboutShortcut");
                for (Point<int> hit : { Point<int>{25,12}, {25,33} })
                    require(editor->getComponentAt(hit)==&shortcut,"About symbol or label missed");
                for (Point<int> hit : { Point<int>{75,14}, {70,32}, {128,21} })
                {
                    auto* target=editor->getComponentAt(hit);
                    require(target==&menu || menu.isParentOf(target),"skin menu hit target");
                }
                click(*editor,"About");
                require(h.isVisible() && h.mode==HelpOverlay::Mode::guide && h.returnToAbout
                        && h.article.getTitle()=="About SuzEQ" && h.discord.isVisible()
                        && menu.getSelectedId()==id,"direct About did not reach the article");
                h.keyPressed(KeyPress(KeyPress::escapeKey));
                require(!h.isVisible() && !h.returnToAbout,"About Escape");
                click(*editor,"?");
                h.inspect("q",false);
                require(&Look::of(h)==&Look::palette(id-1),"help skin mismatch");
                require(h.getBounds()==editor->getLocalBounds(),"help size");
                auto check=[&]
                {
                    require(h.getLocalBounds().contains(h.card),"help card outside editor");
                    for (auto* c : h.getChildren())
                        if (c->isVisible()) require(h.getLocalBounds().contains(c->getBounds()),"help item outside editor");
                    if (h.mode!=HelpOverlay::Mode::guide)
                    {
                        require(!h.mark.isEmpty() && h.getLocalBounds().contains(h.mark),"missing help target");
                        require(!h.card.contains(h.mark.getCentre()) || h.mark.getWidth()>500,"target covered");
                        auto* hit=editor->getComponentAt(h.mark.getCentre());
                        if (!(hit==&h || h.isParentOf(hit) || dynamic_cast<ResizableCornerComponent*>(hit)))
                            throw std::runtime_error("click through help on "+h.title.toStdString());
                    }
                };
                check();
                h.demo.setValue(2.2,sendNotificationSync);
                picture("quick");
                h.demo.setValue(3.75,sendNotificationSync);
                require(h.demo.getValue()>3.7,"illustration inactive");
                click(h,"Pin");
                require(h.pinned,"pin");
                click(h,"Unpin");
                require(!h.pinned,"unpin");
                const auto targets=h.targets;
                for (auto& t : targets)
                {
                    h.inspect(t.id,false);
                    check();
                    require(h.active==t.id && h.title.isNotEmpty() && h.explanation.isNotEmpty(),"unmapped control");
                    ++cards;
                }
                h.inspect("match",false);
                require(h.title=="Match level" && h.tip.contains("recording"),"Match level Quick Help");
                check();
                h.inspect("plus",false);
                click(h,"User Guide");
                check();
                picture("guide");
                h.search.setText("zzzz-invalid",false);
                h.search.onTextChange();
                require(h.index==-1 && !h.show.isVisible(),"empty search");
                h.keyPressed(KeyPress(KeyPress::escapeKey));
                require(h.search.isEmpty() && h.index>=0,"escape did not clear search");
                for (auto query : {"ringing","CPU","SAT OUT","automation","resonance","A/B","high pass","about","AGPLv3","Steinberg","parallel phase","Hear processed","LUFS","Check export","Mid/Side","Band Solo","Keep protected","narrow band","Edit history","Choose your help"})
                {
                    h.search.setText(query,false);
                    h.search.onTextChange();
                    require(h.index>=0 && h.links[h.index]->isVisible(),"missing search result");
                }
                h.search.setText("",false);
                h.search.onTextChange();
                require(h.links.size()==42,"guide contents");
                int i=0;
                for (auto& t : SuzEQHelp::articles())
                {
                    auto* link=h.links[i++];
                    require(link->isVisible(),"missing article");
                    link->onClick();
                    require(&h.topic()==&t && h.article.getDescription().contains(t.title),"wrong article");
                    if (String(t.id)=="about")
                    {
                        require(h.vstMark.isValid() && h.article.getDescription().contains(String::fromUTF8("\xc2\xa9 2026 Shaun Wiseman"))
                                && h.article.getDescription().contains("by Wiseman."),"About credits");
                        for (auto* b : {&h.licence,&h.notices})
                            require(b->isVisible() && h.reader.getViewArea().contains(b->getBounds()),"hidden licence button");
                        require(h.article.getDescription().contains(String::fromUTF8("VST\xc2\xae 3 effect \xc2\xb7 Windows x64. VST is a registered trademark"))
                                && h.reader.getViewArea().getHeight()>=h.article.getHeight(),"About format and trademark");
                        require(h.discord.isVisible() && h.reader.getViewArea().contains(h.discord.getBounds())
                                && h.article.getComponentAt(h.discord.getBounds().getCentre()) == &h.discord
                                && h.discord.getButtonText() == "Discord Channel"
                                && h.discord.invite.toString(false) == "https://discord.com/invite/PeJfSu767P",
                                "About Discord invite or hit target");
                        // Exercise the real control without opening a browser during tests.
                        auto openInvite = h.discord.onClick;
                        int activated = 0;
                        h.discord.onClick = [&activated] { ++activated; };
                        click(h.article,"Discord Channel");
                        h.discord.onClick = openInvite;
                        require(activated == 1 && h.mode == HelpOverlay::Mode::guide,"Discord activation");
                        picture("about");
                        click(h.article,"Read AGPLv3");
                        require(h.mode==HelpOverlay::Mode::document && h.document.isReadOnly()
                                && h.document.getText().contains("GNU AFFERO GENERAL PUBLIC LICENSE")
                                && h.document.getText().contains("END OF TERMS AND CONDITIONS"),"AGPL text");
                        require(h.document.getCaretRectangleForCharIndex(0).getY()>=0,"clipped document heading");
                        picture("agpl");
                        h.keyPressed(KeyPress(KeyPress::pageDownKey));
                        require(h.document.getCaretPosition()>0,"licence scrolling");
                        click(h,"Back");
                        require(h.mode==HelpOverlay::Mode::guide && &h.topic()==&t,"Back from licence");
                        click(h.article,"Third-party notices");
                        require(h.document.isVisible() && h.document.getCaretPosition()==0
                                && h.document.getText().contains("Steinberg Media Technologies")
                                && h.document.getText().contains("Khronos"),"component notices");
                        require(h.document.getCaretRectangleForCharIndex(0).getY()>=0,"clipped document heading");
                        picture("notices");
                        h.keyPressed(KeyPress(KeyPress::escapeKey));
                        require(h.mode==HelpOverlay::Mode::guide && &h.topic()==&t,"Escape from notices");
                    }
                    else require(!h.discord.isVisible() && !h.licence.isVisible() && !h.notices.isVisible(),"misplaced licence button");
                    if (String(t.id)=="match" || String(t.id)=="os")
                    {
                        picture(String(t.id)+"-article");
                        require(h.article.getDescription().contains(String(t.id)=="os" ? "separate dry track" : "before Output gain"),
                                "missing phase or level advice");
                    }
                    click(h,"Show me");
                    for (int n=0; n<int(t.steps.size()); ++n)
                    {
                        require(h.mode==HelpOverlay::Mode::tour && h.step==n && h.title==t.steps[size_t(n)].title,
                                "tour step");
                        check();
                        if (i==1 && n==0) picture("tour");
                        if(String(t.id)=="ms" && n==1)picture("side-tour");
                        if (String(t.id)=="os" && n>=1 && n<=4)
                        {
                            auto* target=h.locate(t.steps[size_t(n)].target);
                            auto& filters=child<OversamplingPanel>(*editor);
                            require(target && h.mark==target->box && filters.isVisible() && !h.card.intersects(h.mark),
                                    "filter tour target");
                            if(n==2)picture("filter-tour");
                        }
                        if (String(t.id)=="match" && n>0)
                        {
                            auto* target=h.locate(t.steps[size_t(n)].target);
                            require(target && h.mark==target->box && child<MatchPanel>(*editor).isVisible(),"Match tour target");
                            if(n==2)picture("match-tour");
                        }
                        if (n==1)
                        {
                            click(h,"Back");
                            require(h.step==0,"tour back");
                            click(h,"Next");
                        }
                        click(h,n+1==int(t.steps.size())?"Finish":"Next");
                        ++tours;
                    }
                    require(h.mode==HelpOverlay::Mode::guide && !snaps.isVisible()
                            && !child<MatchPanel>(*editor).isVisible() && !child<OversamplingPanel>(*editor).isVisible(),"tour exit");
                }
                click(h,"Quick Help");
            }
            click(h,"x");
            require(!h.isVisible() && graph.getActiveBand()==11 && !snaps.isVisible(),"help did not close");
        }
        p.getStateInformation(after);
        for (auto* param : p.getParameters()) param->removeListener(&events);
        require(before==after && p.getUndoManager().getNumActionsInCurrentTransaction()==undo,"help changed project");
        require(!events.starts && !events.changes && !events.ends,"help wrote automation");
        auto& h=child<HelpOverlay>(*editor);
        click(*editor,"?");
        require(h.active=="q","expected Bell before automation");
        set(p,"b11_type",1.f);
        h.refreshContext(); // Deliberately run help before the panel's own timer.
        require(h.active=="slope" && !h.demo.isVisible(),"stale target before panel timer");
        Thread::sleep(125);
        Timer::callPendingTimersSynchronously();
        h.refreshContext();
        require(h.active=="slope" && !h.demo.isVisible(),"automation did not update Quick Help");
        for (auto type : {0,2,6,3,1,0})
        {
            set(p,"b11_type",float(type));
            h.refreshContext();
            require(h.active==((type==1 || type==2) ? "slope" : "q"),"wrong automated target");
            require(h.demo.isVisible()==(type==0),"stale automated Q curve");
        }
        h.close();
        for (auto type : {"Bell","Low Cut","High Cut","Low Shelf","High Shelf","Notch","Band Pass","Tilt"})
        {
            click(panel,type);
            click(*editor,"?");
            const bool cut=String(type).contains("Cut");
            require(h.active==(cut ? "slope":"q") && h.demo.isVisible()==(String(type)=="Bell"),"wrong filter help");
            if (String(type)=="Band Pass") require(h.locate("peak") && !h.locate("gain"),"Band Pass centre gain");
            h.keyPressed(KeyPress(KeyPress::escapeKey));
        }
        auto& pairs=LiveChecks::pairControl(*editor,"Saved pairs");
        pairs.onClick();
        click(*editor,"?");
        require(h.active=="pairs","help started on the wrong list");
        h.openGuide();
        h.selectArticle(topicIndexFor(h,"manage"),true);
        tourTo(h,"organize");
        require(snaps.isVisible() && snaps.organize.isVisible() && !snaps.isManaging()
                && h.mark==h.getLocalArea(&snaps.organize,snaps.organize.getLocalBounds()),"guide missed Manage");
        tourTo(h,"lock");
        require(snaps.isVisible() && !snaps.showingPairs() && !pairs.getToggleState(),"tour did not switch lists");
        h.close();
        require(snaps.isVisible() && snaps.showingPairs() && pairs.getToggleState(),"help lost pairs selection");
        click(*editor,"?");
        h.openGuide();
        h.selectArticle(topicIndexFor(h,"match"),true);
        tourTo(h,"compareMatch");
        require(child<MatchPanel>(*editor).isVisible(),"Match tour did not open");
        h.close();
        require(!child<MatchPanel>(*editor).isVisible() && snaps.isVisible() && snaps.showingPairs(),
                "Match tour lost saved pairs");
        click(*editor,"Snapshots");
        click(snaps,"Lock");
        click(*editor,"?");
        require(h.tip.contains("locked"),"missing lock hint");
        h.openGuide();
        h.selectArticle(topicIndexFor(h,"drive"),true);
        click(h,"Show me");
        require(!snaps.isVisible() && child<SaturationPanel>(*editor).isVisible(),"tour SAT not shown");
        h.close();
        require(snaps.isVisible() && !panel.isEnabled(),"lost locked overview");
        for (int i=2;i<26;++i) click(*editor,"+ New snapshot");
        click(*editor,"?");
        h.inspect("plus",false);
        require(h.title.contains("26"),"full slots");
        h.close();
        click(*editor,"Saturation");
        click(*editor,"?");
        h.openGuide();
        h.selectArticle(topicIndexFor(h,"manage"),true);
        tourTo(h,"lock");
        require(snaps.isVisible(),"management panel missing");
        h.close();
        require(!snaps.isVisible() && child<SaturationPanel>(*editor).isVisible(),"lost open SAT");
        click(*editor,"?");
        h.openGuide();
        editor.reset();
        std::cout<<"PASS native help, 6 skins x 3 sizes, "<<cards<<" quick targets, "<<tours
                 <<" guided steps, 8 filters, search, locks, 26 slots, no host events, unchanged state and undo\n";
    }

    static void tourTo(HelpOverlay& h, const juce::String& target)
    {
        int i=0;
        for (auto& step:h.topic().steps)
        {
            if (target==step.target) { h.tour(i); return; }
            ++i;
        }
        throw std::runtime_error("missing guide step for "+target.toStdString());
    }

    static int topicIndexFor(HelpOverlay& h, juce::String id)
    {
        for (int i=0; i<h.links.size(); ++i)
            if (h.links[i]->getComponentID()=="topic-"+id) return i;
        throw std::runtime_error("missing topic");
    }
};
