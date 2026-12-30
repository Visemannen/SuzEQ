#pragma once
#include "ui/PresetBrowser.h"

struct BrowserChecks
{
    static void run(bool images)
    {
        using namespace juce;
        auto out=File::getCurrentWorkingDirectory().getChildFile("out/history-checks");
        auto dir=out.getNonexistentChildFile("library","");
        require(dir.createDirectory().wasOk(),"fixture folder");
        Processor p,source;
        p.prepareToPlay(48000,64);
        p.setOversampling(2,true,p.getRestoreEpoch());
        auto editor=std::make_unique<SuzEQAudioProcessorEditor>(p);
        auto& e=*editor;
        e.setVisible(true);
        e.presetManager=std::make_unique<PresetManager>(p.getAPVTS(),p.getDefaultAPVTSState(),dir);
        auto& files=*e.presetManager;
        set(source,"b11_on",1); set(source,"b11_freq",1000); set(source,"b11_gain",6);
        set(source,"sat_on",1); set(source,"sat_drive",9); set(source,"sat_mix",.42f);
        require(files.saveSound("Amber Console",source.snapshotView().sound('A')),"fixture sound");
        require(dir.getChildFile("Broken.suzeq").replaceWithText("<bad>"),"broken fixture");
        auto clean=p.snapshotView().sound('A');
        require(files.saveSound("Clean",clean),"clean preset");
        int count=images?1000:10;
        for(int i=0;i<count;++i)
            require(dir.getChildFile("Clean.suzeq").copyFileTo(dir.getChildFile("Take "+String(i)+".suzeq")),"library fixture");
        auto shot=[&](String suffix)
        {
            if (!images) return;
            MemoryOutputStream data;
            require(PNGImageFormat().writeImageToStream(e.createComponentSnapshot(e.getLocalBounds()),data)
                && out.getChildFile(e.skinMenu.getText()+suffix+".png").replaceWithData(data.getData(),data.getDataSize()),"menu image");
        };
        GestureCounter events;
        for (auto* param:p.getParameters()) param->addListener(&events);
        const auto initial=p.snapshotView();
        auto started=Time::getMillisecondCounterHiRes();
        e.showPresets();
        const auto opened=Time::getMillisecondCounterHiRes()-started;
        auto& b=*e.library;
        auto wait=[&](auto done)
        {
            for(int i=0;i<3000 && !done();++i)
            {
                b.timerCallback();
                Thread::sleep(3);
            }
            require(done(),"library timeout");
        };
        wait([&]{return b.indexed && b.sound.isValid();});
        require(b.getNumRows()==count+4 && b.selected==0,"library size");
        require(!b.search.keyPressed(KeyPress(KeyPress::downKey)) && b.keyPressed(KeyPress(KeyPress::downKey))
             && b.list.getSelectedRow()==1,"browse from search field");
        wait([&]{return b.revision && b.revision->name=="Amber Console";});
        const auto elapsed=Time::getMillisecondCounterHiRes()-started;
        require(b.details.contains("SAT on") && b.params.contains("42.0%") && b.params.contains("9.00 dB")
            && b.comparison.bands.size()==1 && b.comparison.bands[0].sampleRate==192000,"preset details");
        auto peak=*std::max_element(b.comparison.db.begin(),b.comparison.db.end());
        require(std::abs(peak-6)<.002,"preview response");
        for(int skin=1;skin<=6;++skin)
        {
            e.skinMenu.setSelectedId(skin,sendNotificationSync);
            for (int w:{912,940,1600})
            {
                e.setSize(w,w==912?380:w==940?520:900);
                require(b.getBounds().getBottom()<=e.controlPanel.getY() && b.list.getHeight()>=78,"library fit");
                b.difference.setToggleState(w==912,sendNotificationSync);
                shot("-presets-"+String(w));
            }
        }
        b.satOnly.setToggleState(true,sendNotificationSync);
        wait([&]{return std::all_of(b.previews.begin(),b.previews.end(),[](auto& item){return bool(item);});});
        require(b.getNumRows()==1 && b.selected==1,"SAT filter");
        b.search.setText("Missing",false); b.filter();
        require(!b.getNumRows() && !b.add.isEnabled(),"empty search");
        b.satOnly.setToggleState(false,sendNotificationSync);
        b.search.setText("BROK",false); b.filter();
        wait([&]{return b.revision.has_value();});
        require(!b.add.isEnabled() && !b.load.isEnabled() && !b.sound.isValid(),"broken file offered");
        auto selectAmber=[&]
        {
            b.search.setText("amber",false); b.filter();
            wait([&]{return b.revision && b.revision->name=="Amber Console";});
        };
        selectAmber();
        auto original=*b.revision;
        require(files.saveSound(original.name,clean) && !files.unchanged(original),"replaced file");
        require(files.saveSound(original.name,source.snapshotView().sound('A')) && files.unchanged(original),"restore fixture");
        require(UndoChecks::same(initial,p.snapshotView()) && !events.starts && !events.changes &&
            !events.ends && !p.editHistory().total,"visual preview edited audio");
        for (auto* param:p.getParameters()) param->removeListener(&events);
        b.add.onClick();
        require(p.snapshotView().active()=='C' && p.snapshotView().origin('C')=="Amber Console"
                && p.getOversamplingOrder()==2 && p.usesLinearPhase(),"preset target or shared OS");
        require(e.keyPressed(KeyPress('z',ModifierKeys::commandModifier,0)) && UndoChecks::same(initial,p.snapshotView()),"undo preset");
        e.showPresets();
        wait([&]{return b.indexed;});
        selectAmber();
        b.load.onClick();
        auto rows=[&]() -> Component& {return *child<Viewport>(e.choices).getViewedComponent();};
        click(rows(),"Replace B   Snapshot B");
        require(p.snapshotView().active()=='A' && p.snapshotView().origin('B')=="Amber Console","inactive preset target");
        e.setSize(940,520);
        e.redoButton.onClick();
        e.historyButton.onClick();
        shot("-history");
        e.choices.dismiss();
        for(int skin=1;skin<=6;++skin)
        {
            e.skinMenu.setSelectedId(skin,sendNotificationSync);
            e.skinMenu.showPopup();
            require(rows().getNumChildComponents()==6,"skin cards");
            shot("-skins");
            e.choices.dismiss();
            e.showSettings(); shot("-settings"); e.choices.dismiss();
            e.showViewMenu(); shot("-zoom"); e.choices.dismiss();
            e.slotMenu.onClick(); shot("-snapshot"); e.choices.dismiss();
        }
        e.controlPanel.setSelectedBand(11);
        e.showFilterChoices(e.eqGraph,11,false);
        shot("-filter");
        auto before=p.snapshotView();
        require(LiveChecks::edit(p,[](auto& bank){return bank.select('B');}),"switch under menu");
        click(rows(),"High Cut");
        require(p.snapshotView().sound('B').isEquivalentTo(before.sound('B')),"stale node changed another sound");
        e.refreshSlots();
        e.showFilterChoices(e.eqGraph,11,false);
        LiveChecks::roundTrip(source,p);
        click(rows(),"Low Cut");
        require(p.getAPVTS().getRawParameterValue("b11_type")->load()==0,"stale menu after recall");
        e.refreshSlots();
        e.showFilterChoices(e.eqGraph,11,false);
        click(rows(),"Low Cut");
        e.showFilterChoices(e.eqGraph,11,true);
        shot("-slope");
        click(rows(),"48 dB/oct");
        require(p.getAPVTS().getRawParameterValue("b11_slope")->load()==5,"slope menu");
        set(p,"sat_on",1); set(p,"sat_mix",0); e.timerCallback();
        require(e.editSat.getTooltip().contains("dry") && e.satButton.getProperties()["blend"].toString().contains("Dry")
            && !e.satPanelOpen,"SAT dry indication");
        for (int i=0;i<5;++i)
        for(bool linear:{false,true})
        {
            p.setOversampling(i,linear,p.getRestoreEpoch());
            e.timerCallback();
            require(e.osButton.getToggleState()==(i!=0) && e.osButton.getTooltip().contains(String(p.getLatencySamples())+" samples")
                && e.osButton.getTooltip().contains("inactive")==(!i),"OS info");
        }
        p.setOversampling(2,true,p.getRestoreEpoch());
        e.timerCallback();
        require(e.osButton.getTooltip().contains("0.96 ms"),"OS length");
        shot("-dry");
        set(p,"sat_mix",.35f); e.timerCallback();
        require(e.satButton.getProperties()["blend"].toString().contains("35%"),"Mix indication");
        shot("-sat");
        require(source.setBandChannel(11,2,source.getRestoreEpoch()),"Side preset");
        require(files.saveSound("Wide air",source.snapshotView().sound('A')),"save Side preset");
        const auto side=files.readPreset("Wide air");
        require(SuzEQ::BandChannels::get(SuzEQ::BandChannels::read(side),11)==2,"preset channel lost");
        e.showPresets();
        auto& split=*e.library;
        split.showSound({},side);
        require(split.splitPreview && split.comparison.bands.empty() && split.comparisonSide.bands.size()==1 &&
            std::abs(*std::max_element(split.comparisonSide.db.begin(),split.comparisonSide.db.end())-6)<.002,"M/S preview");
        e.closePresets();
        std::cout<<"PASS "<<count+4<<" presets, open "<<opened<<" ms, first file "<<elapsed
                 <<" ms, silent search, SAT, curve, revision, targets, stale menus and six skins\n";
    }
};
