#pragma once
#include "view_frame.h"

struct ZoomChecks
{
    using View = SuzEQ::EditorView;
    using Point = juce::Point<int>;
    using Editor = SuzEQAudioProcessorEditor;

    static void negotiate()
    {
        Processor p;
        p.prepareToPlay(48000,64);
        ViewTests::Frame frame(p);
        auto& e=dynamic_cast<Editor&>(*frame.pluginEditor);
        const Point area {9600,5400};
        auto check=[&](View v,float scale)
        {
            const auto px=v.pixels(scale);
            require(e.currentView()==v && e.hostScale==scale && frame.getWidth()==px.x && frame.getHeight()==px.y
                    && frame.getLocalBounds()==frame.getSizeToContainChild(),"view and host disagree");
        };
        frame.reject=true;
        e.chooseView(150,area);
        require(e.declined && frame.calls==1,"rejected menu zoom");
        check({},1);
        e.setSize(1031,603);
        check({},1);
        frame.reject=false;
        frame.defer=true;
        e.chooseView(12,area);
        check({},1);
        frame.acknowledge();
        check({1200,650},1);
        e.chooseView(125,area);
        check({1200,650},1);
        frame.acknowledge();
        check({1200,650,125},1);
        frame.defer=false;
        for (auto scale : {1.25f,1.5f,1.75f,2.f,2.25f,2.5f,3.f,1.f})
        {
            frame.setEditorScaleFactor(scale);
            check({1200,650,125},scale);
            e.chooseView(1,{1024,500});
            require(e.currentView().fits({1024,500},scale),"fit request exceeded screen");
            e.chooseView(3,area);
            check({1200,650,125},scale);
        }
        e.setSize(1031,603);
        check({1031,603,125},1);
        e.chooseView(2,area);
        check({},1);
        require(frame.calls==30,"unexpected resize request count");
        std::cout<<"PASS 30 window requests, corner, rejection, delayed answer, zoom, Fit, restore, reset\n";
    }

    static void direct()
    {
        using namespace juce;
        Processor p;
        p.prepareToPlay(48000,64);
        Component host;
        host.setSize(10000,6000);
        host.setVisible(true);
        auto e=std::make_unique<Editor>(p);
        host.addAndMakeVisible(*e);
        auto hit=[&](TextButton& b,int x)
        {
            const auto pt=host.getLocalPoint(&b,Point{x,b.getHeight()/2});
            auto* target=dynamic_cast<TextButton*>(host.getComponentAt(pt));
            require(target==&b && target->isEnabled() && target->onClick,"wrong button under pointer");
            target->onClick();
        };
        require(e->letters[0].getName()=="Snapshot A" && e->letters[1].getName()=="Snapshot B"
            && e->letters[0].getToggleState() && e->openPairs.getWidth()==261,"unclear opening view");
        for (auto& b:e->shortcuts) require(!b.isVisible(),"empty shortcut at startup");
        for (auto* c:e->getChildren())
            if (auto* b=dynamic_cast<TextButton*>(c); b && b->isVisible())
                require(b->getTooltip().isNotEmpty(),"header tooltip missing");
        LayoutAudit::settle();
        LayoutAudit::render(*e,"Start");
        MemoryBlock before, after;
        p.getStateInformation(before);
        GestureCounter events;
        for (auto* param:p.getParameters()) param->addListener(&events);
        auto timing=[&](bool enabled)
        {
            e->showSettings();
            auto& body=*child<Viewport>(e->choices).getViewedComponent();
            int count=0;
            String previous;
            for (auto* c:body.getChildren())
            {
                auto& item=*dynamic_cast<TextButton*>(c);
                if (item.getName()=="Use exact SAT timing")
                {
                    require(previous=="Band detail" && item.isEnabled() && item.getToggleState()==enabled,
                            "wrong SAT timing menu");
                    ++count;
                }
                previous=item.getName();
            }
            e->choices.dismiss();
            require(count==1 && p.exactSatTiming()==enabled,"missing SAT timing choice");
        };
        timing(true);
        e->chooseSetting(305);
        timing(false);
        Processor other;
        LiveChecks::roundTrip(p,other);
        require(!other.exactSatTiming(),"unchecked timing did not persist");
        e->chooseSetting(305);
        timing(true);
        require(!other.exactSatTiming(),"SAT timing leaked between instances");
        p.getStateInformation(after);
        require(before==after && !events.changes && !events.starts && !events.ends,"timing toggle changed mix");
        require(e->tips && e->tips->getParentComponent()==e.get(),"hover tips off by default");
        require(!e->eqGraph.showsBandDetail(),"Direct must be the default");
        e->chooseSetting(304);
        require(e->eqGraph.showsBandDetail() && p.bandDetail,"band detail did not open");
        for (Point pt : {Point{2,2},{938,2},{2,518},{938,518}})
        {
            e->tips->displayTip(e->localPointToGlobal(pt),e->addSlot.getTooltip());
            require(e->tips->isVisible() && e->getLocalBounds().contains(e->tips->getBounds())
                    && !e->tips->getBounds().contains(pt),"hover tip clipped or over mouse");
            require(e->getComponentAt(e->tips->getBounds().getCentre())!=e->tips.get(),"tooltip ate click");
            e->tips->hideTip();
        }
        e->tips->displayTip(e->localPointToGlobal(e->addSlot.getBounds().getCentre()),e->addSlot.getTooltip());
        LayoutAudit::render(*e,"Hover");
        e->chooseSetting(301);
        require(!e->tips && !p.hoverTips,"tips not disabled");
        e->chooseSetting(302);
        require(e->help->isVisible() && e->help->article.getTitle()=="Compare two sounds","guide from settings");
        e->help->close();
        e->chooseSetting(303);
        require(e->help->isVisible() && e->help->article.getTitle()=="About SuzEQ","about from settings");
        e->help->close();
        hit(e->pick[1],14);
        require(e->choosing==1 && e->grid.isVisible() && e->current=='A',"arrow switched audio");
        require(e->grid.buttons[0].getButtonText()=="Snapshot A" && e->grid.buttons[1].getButtonText()=="Snapshot B",
                "grid repeated default letters");
        hit(e->letters[0],e->letters[0].getWidth()-9);
        require(!e->grid.isVisible() && !e->pick[1].getToggleState(),"picker did not close");
        e.reset();
        e=std::make_unique<Editor>(p);
        host.addAndMakeVisible(*e);
        require(!e->tips,"tips preference not retained");
        require(e->eqGraph.showsBandDetail(),"lost band detail on editor reopen");
        e->chooseSetting(304);
        require(!e->eqGraph.showsBandDetail() && !p.bandDetail,"cannot return to Direct");
        e->chooseSetting(301);
        p.getStateInformation(after);
        for (auto* param:p.getParameters()) param->removeListener(&events);
        require(before==after && !events.starts && !events.ends && !events.changes,"settings changed song");
        set(p,"b11_gain",3);
        hit(e->letters[1],59);
        require(e->current=='B' && std::abs(LiveChecks::gain(p))<.001,"B did not play");
        hit(e->letters[0],59);
        require(e->current=='A' && std::abs(LiveChecks::gain(p)-3)<.001,"A did not play");
        for (int i=0;i<4;++i) hit(e->addSlot,33);
        require(e->comparison=="FE" && e->current=='F',"F/E assignment");
        set(p,"b11_gain",-3);
        LayoutAudit::settle();
        LayoutAudit::render(*e,"Compare-FE");
        int checks=0;
        for (float scale : {1.f,1.25f,1.5f,1.75f,2.f,2.25f,2.5f,3.f})
        for (int zoom : {75,100,125,150,175,200})
        {
            e->setScaleFactor(scale);
            e->chooseView(zoom,{10000,6000});
            for (int x : {3,e->letters[0].getWidth()/2,e->letters[0].getWidth()-4})
            for (int i : {1,0})
            {
                hit(e->letters[i],x);
                require(e->current=="FE"[i] && std::abs(LiveChecks::gain(p)-(i?3:-3))<.001
                      && !e->grid.isVisible() && e->letters[i].getToggleState(),"name did not switch F/E");
                hit(e->pick[1-i],14);
                require(e->grid.isVisible() && e->choosing==1-i && e->current=="FE"[i],"arrow changed F/E");
                require(e->keyPressed(KeyPress(KeyPress::escapeKey)),"picker escape");
                ++checks;
            }
        }
        const auto initial=e->letters[0].getBounds();
        hit(e->savePair,15);
        e->pinPair("FE");
        require(e->shortcuts[0].isVisible() && !e->shortcuts[1].isVisible() && !e->shortcuts[2].isVisible()
             && e->letters[0].getBounds()==initial,"pinned pair changed compare row");
        hit(e->shortcuts[0],26);
        require(e->current=='E',"pinned pair did not switch");
        const String name="Bright lead / second chorus / parallel";
        require(LiveChecks::edit(p,[&](auto& bank){return bank.rename('E',name);}),"custom title");
        e->refreshSlots();
        e->showGrid(1);
        require(e->letters[1].getName().endsWith(name) && e->grid.buttons[4].getTooltip()==name
             && e->grid.buttons[4].getButtonText().endsWith(name) && p.snapshotView().title('E')==name,
             "renamed snapshot was truncated");
        e->showGrid(-1);
        e->chooseSetting(302);
        e->help->collectTargets();
        require(e->help->locate("pairs")->box.contains(e->shortcuts[0].getBounds()),"help missed a single pin");
        e->help->close();
        std::cout<<"PASS clean start, Settings, tips, A/B, "<<checks<<" F/E direct switches and list choices, Pin\n";
    }

    static void shortcutDrag()
    {
        using namespace juce;
        Processor p,restored;
        p.prepareToPlay(48000,64);
        set(p,"b11_gain",4);
        LiveChecks::choose(p,'B');
        set(p,"b11_gain",-5);
        auto e=std::make_unique<Editor>(p);
        e->setVisible(true);
        e->setSize(1150,540);
        e->openPairs.onClick();
        LayoutAudit::settle();
        LayoutAudit::render(*e,"Empty-pairs",1.25f);
        require(e->addSlot.getButtonText()=="+ New snapshot" && e->addSlot.getTooltip().contains("snapshot C")
             && e->saveButton.getButtonText()=="Save preset" && e->initPatchButton.getButtonText()=="Reset B"
             && e->editSat.getButtonText()=="Saturation" && e->freezeButton.getButtonText()=="Freeze"
             && e->savePair.getButtonText().contains("Save pair"),"unclear action labels");
        e->snapshots.save.onClick();
        e->pinPair("AB");
        require(e->savePair.getButtonText().contains("Saved") && e->openPairs.getToggleState(),"missing saved state");
        GestureCounter events;
        for (auto* param:p.getParameters()) param->addListener(&events);
        int checks=0;
        auto drag=[&](int from,int to,int cancel,bool capture)
        {
            Component& button=e->shortcuts[size_t(from)];
            const auto start=button.getLocalBounds().getCentre().toFloat();
            auto dest=e->shortcuts[size_t(to)].getBounds().getCentre().toFloat()-button.getPosition().toFloat();
            const auto now=Time::getCurrentTime();
            auto mouse=[&](auto point,int flags)
            {
                return MouseEvent(Desktop::getInstance().getMainMouseSource(),point,ModifierKeys(flags),
                                  1,0,0,0,0,&button,&button,now,start,now,1,point!=start);
            };
            const auto epoch=p.getEditEpoch();
            button.mouseDown(mouse(start,ModifierKeys::leftButtonModifier));
            button.mouseDrag(mouse(dest,ModifierKeys::leftButtonModifier));
            require(e->dragSource==from && e->dropTarget==to && p.getEditEpoch()==epoch,"bad drop preview");
            if (capture) LayoutAudit::render(*e,"Drop",1.25f);
            if (cancel==1) dest=start;
            if (cancel==2) dest.y+=40;
            if (cancel==3) e->setSize(e->getWidth()+1,e->getHeight());
            if (cancel) button.mouseDrag(mouse(dest,ModifierKeys::leftButtonModifier));
            button.mouseUp(mouse(dest,0));
            const auto view=p.snapshotView();
            require(e->dragSource==-1 && e->dropTarget==-1 && view.toolbar()[size_t(cancel?from:to)]=="AB"
                 && view.comparison()=="AB" && view.active()=='B' && std::abs(LiveChecks::gain(p)+5)<.001
                 && p.getEditEpoch()==epoch+(cancel?0:1),"drop changed sound, lost pin or committed cancellation");
            ++checks;
        };
        for (int id=1;id<=6;++id)
        for (float scale:{1.f,2.f})
        {
            e->setScaleFactor(scale);
            e->skinMenu.setSelectedId(id,sendNotificationSync);
            e->setSize(1150,540);
            drag(0,2,0,id==1 && scale==1);
            e->setSize(912,380);
            if (id==1 && scale==1) LayoutAudit::render(*e,"Compact",1.25f);
            require(e->freezeButton.getButtonText()=="Freeze" && e->savePair.getButtonText().contains("Saved")
                    && e->savePair.getRight()<e->slotMenu.getX() && e->slotMenu.getRight()<e->freezeButton.getX()
                    && e->freezeButton.getRight()<e->analyzerPreButton.getX()
                    && e->analyzerPreButton.getRight()<e->analyzerPostButton.getX()
                    && e->analyzerPostButton.getRight()<e->changesButton.getX()
                    && e->changesButton.getBottom()<e->snapshots.getY(),"crowded compact labels");
            for (int cancel:{1,2,3}) drag(2,0,cancel,false);
            drag(2,0,0,false);
        }
        drag(0,2,0,false);
        for (auto* param:p.getParameters()) param->removeListener(&events);
        require(!events.starts && !events.ends && !events.changes && checks==61,"pin drag wrote host automation");
        LiveChecks::roundTrip(p,restored);
        require(restored.snapshotView().toolbar()[2]=="AB" && restored.snapshotView().active()=='B',"lost moved pin");
        LiveChecks::choose(restored,'A');
        require(std::abs(LiveChecks::gain(restored)-4)<.001,"pin drag changed other snapshot");
        std::cout<<"PASS 61 shortcut drags, Drop, return, vertical exit, resize, reopening, no gestures\n";
    }

    static void run()
    {
        negotiate();
        direct();
        shortcutDrag();
        using namespace juce;
        const Point large { 12000, 8000 };
        Processor p;
        p.prepareToPlay(48000,64);
        Component host;
        host.setSize(large.x,large.y);
        host.setVisible(true);
        auto e=std::make_unique<Editor>(p);
        host.addAndMakeVisible(*e);
        MemoryBlock before, after;
        p.getStateInformation(before);
        GestureCounter events;
        for (auto* param : p.getParameters()) param->addListener(&events);
        const auto initial=e->currentView();
        require(initial==View{},"zoom default");
        e->chooseView(12,large);
        click(*e,"Snapshots");
        const auto graph=e->eqGraph.getBounds();
        require(graph.getWidth()==888 && graph.getHeight()==479,"A base");
        e->chooseView(125,large);
        require(e->currentView().pixels(1)==Point(1500,813) && e->eqGraph.getBounds()==graph,
                "A must grow the window without consuming graph space");
        LayoutAudit::render(*e,"Zoom-125",1.25f);
        e->setSize(1031,603);
        require(e->zoom==125 && e->eqGraph.getWidth()==719,"free resize changed zoom");
        const auto prior=e->currentView();
        e->setScaleFactor(1.5f);
        e->chooseView(200,{1342,600});
        require(e->currentView()==prior,"oversized zoom accepted");
        e->chooseView(1,{1342,600});
        require(e->zoom==98 && e->currentView().fits({1342,600},1.5f),"fit on small display");
        e->chooseView(3,large);
        require(e->currentView()==prior,"restore prior view");
        e->chooseView(2,large);
        require(e->currentView()==initial,"reset view");
        int cases=0, points=0, fit=0;
        for (float hostScale : {1.f,1.25f,1.5f,1.75f,2.f,2.25f,2.5f,3.f})
        for (int zoom : {75,85,90,100,110,125,150,175,200})
        for (Point size : {Point{912,380},{940,520},{1031,603},{1600,900}})
        {
            e->setScaleFactor(hostScale);
            e->setSize(size.x,size.y);
            e->chooseView(zoom,large);
            auto view=e->currentView();
            require(view==View{size.x,size.y,zoom},"zoom changed logical dimensions");
            auto outer=host.getLocalArea(e.get(),e->getLocalBounds().toFloat());
            const auto px=view.pixels(hostScale);
            require(std::abs(outer.getWidth()-px.x)<=.51f && std::abs(outer.getHeight()-px.y)<=.51f,
                    "combined scale applied incorrectly");
            for (auto* parent : {static_cast<Component*>(e.get()),static_cast<Component*>(&e->controlPanel)})
                for (auto* c:parent->getChildren())
                    if (c->isVisible() && (dynamic_cast<Button*>(c) || dynamic_cast<Slider*>(c) || dynamic_cast<ComboBox*>(c)))
                    {
                        auto pt=host.getLocalPoint(c,c->getLocalBounds().getCentre());
                        auto* hit=host.getComponentAt(pt);
                        require(hit==c || c->isParentOf(hit),"missed zoomed control");
                        ++points;
                    }
            const auto priorGraph=e->eqGraph.getBounds();
            const auto anchor=e->changesButton.getBounds();
            click(*e,"Changes");
            require(e->changes.isVisible() && !e->snapshots.isVisible() && e->eqGraph.getBounds()==priorGraph
                    && e->changesButton.getBounds()==anchor && e->currentView()==view,"zoomed panel jump");
            for (auto* c:e->changes.getChildren())
                if (auto* button=dynamic_cast<Button*>(c))
                {
                    auto pt=host.getLocalPoint(c,c->getLocalBounds().getCentre());
                    require(button->isVisible() && host.getComponentAt(pt)==c,"missed zoomed Changes control");
                    ++points;
                }
            click(*e,"Snapshots");
            require(e->snapshots.isVisible() && !e->changes.isVisible() && e->eqGraph.getBounds()==priorGraph
                    && e->changesButton.getBounds()==anchor && e->currentView()==view,"zoomed panel return");
            for (Point area : {Point{1264,592},{1342,600},{1896,888},{2540,1290},{3808,1904},{3840,2064}})
            {
                auto result=view.fitted(area,hostScale);
                require(result.fits(area,hostScale) && result.width>=912 && result.width<=view.width
                     && result.height>=380 && result.height<=view.height && result.percent<=zoom,"fit overflow");
                if (view.fits(area,hostScale)) require(result==view,"fit altered a fitting window");
                if (result.percent<zoom)
                    require(!View{912,380,result.percent+1}.fits(area,hostScale),"unnecessary zoom reduction");
                ++fit;
            }
            ++cases;
        }
        e->setScaleFactor(1);
        e->chooseView(125,large);
        auto atClose=e->currentView();
        e.reset();
        e=std::make_unique<Editor>(p);
        require(e->currentView()==atClose,"lost zoom on reopening");
        p.getStateInformation(after);
        for (auto* param : p.getParameters()) param->removeListener(&events);
        require(before==after && !events.starts && !events.changes && !events.ends,"view modified session");
        Processor other;
        require(other.editorView==initial,"view leaked to another instance");
        for (bool dpi : {false,true})
        {
            BandDrag::Fixture f;
            BandDrag::Watch freq(f.p,"b11_freq"), gain(f.p,"b11_gain");
            float first=0;
            f.drag(f.centre(11),{{4,0},{25,-10}},false,[&]
            {
                if (first==0) first=freq.value();
                if (dpi) f.editor->setScaleFactor(1.75f);
                else f.editor->setSize(1200,650);
            });
            require(freq.gesture() && freq.value()==first && gain.silent(),"resize continued a stale drag");
        }
        std::cout<<"PASS zoom "<<cases<<" layouts, "<<points<<" hits, "<<fit
                 <<" fit cases, restore, reopen, gesture cancellation, unchanged state\n";
    }
};
