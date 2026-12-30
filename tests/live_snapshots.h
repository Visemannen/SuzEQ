#pragma once
#include "snapshots.h"

namespace LiveChecks
{
using Bank = Processor::Snapshots;
bool edit(Processor& p, const Processor::SnapshotAction& op)
{
    return p.editSnapshots(op,p.getRestoreEpoch());
}
void choose(Processor& p, char id)
{
    require(edit(p,[id](Bank& b){return b.select(id);}),"select snapshot");
}
bool add(Processor& p)
{
    return edit(p,[](Bank& b){return b.duplicate(b.active());});
}
void roundTrip(Processor& from, Processor& to)
{
    juce::MemoryBlock blob;
    from.getStateInformation(blob);
    const auto epoch = to.getRestoreEpoch();
    to.setStateInformation(blob.getData(),int(blob.getSize()));
    require(to.getRestoreEpoch()!=epoch && !to.recoveredSnapshots(),"project restore failed");
}
float gain(Processor& p) { return p.getAPVTS().getRawParameterValue("b11_gain")->load(); }
void storage()
{
    for (int n : {2,6,26})
    {
        Processor p,copy;
        p.setOversamplingOrder(3);
        for (int i=0; i<n; ++i)
        {
            if (i==1) choose(p,'B');
            if (i>1) require(add(p),"cannot add new snapshot");
            set(p,"b11_gain",float(i-12));
            require(edit(p,[i](Bank& b){ return b.rename(b.active(),"Version "+juce::String(i)); }),"rename");
        }
        if (n==26) require(!add(p),"slot overflow");
        require(edit(p,[](Bank& b){ return b.lock('A',true); }),"lock");
        roundTrip(p,copy);
        auto state = copy.snapshotView();
        require(state.size()==n && state.locked('A') && state.active()=='A'+n-1,"bad list metadata");
        for (int i=0; i<n; ++i)
        {
            char id = char('A'+i);
            choose(copy,id);
            require(std::abs(gain(copy)-(i-12))<.001 && copy.getOversamplingOrder()==3,"wrong audio or OS");
            require(state.name(id)=="Version "+juce::String(i),"bad name");
        }
        if (n==26)
        {
            require(edit(copy,[](Bank& b){return b.remove('M');}) && add(copy)
                    && copy.snapshotView().active()=='M',"reuse M");
            require(edit(copy,[](Bank& b){return b.undo();}) && !copy.snapshotView().contains('M'),"undo add");
            require(edit(copy,[](Bank& b){return b.undo();}) && copy.snapshotView().name('M')=="Version 12","undo delete");
        }
        roundTrip(copy,p);
        require(p.snapshotView().size()==n,"second restore");
    }
    std::cout << "PASS 2, 6, 26 slots, all names and gains, locked A, reuse M, undo, two saves without editor\n";
}

void presetMark()
{
    Processor p;
    auto& params=p.getAPVTS();
    int rounded=0;
    for (auto id:{"out_gain","b11_gain","sat_out"})
        for (float db:{-6.f,-2.f,-.5f,0.f,.5f,2.f,6.f})
        {
            auto* param=params.getParameter(id);
            require(param!=nullptr,"preset gain parameter");
            Bank b(params);
            auto sound=b.sound('A');
            auto gainNode=sound.getChildWithProperty("id",id);
            require(gainNode.isValid(),"gain node");
            gainNode.setProperty("value",juce::String(db),nullptr);
            require(b.replace('A',sound,"Lead"),"load decimal preset");
            const auto back=param->convertFrom0to1(param->convertTo0to1(db));
            if (back!=db) ++rounded;
            gainNode.setProperty("value",back,nullptr);
            require(b.capture(sound) && !b.modified('A') && !b.nextUndoIsParameter(),
                    "unchanged preset marked edited after host round trip");
            const auto oneStep=db-param->getNormalisableRange().interval;
            gainNode.setProperty("value",param->convertFrom0to1(param->convertTo0to1(oneStep)),nullptr);
            require(b.capture(sound) && b.modified('A') && b.nextUndoIsParameter(),"small real edit ignored");
            require(b.undo() && !b.modified('A') && b.origin('A')=="Lead" &&
                    b.undo() && b.origin('A').isEmpty() && !b.undo(),"incorrect preset undo history");
        }
    require(rounded>0,"rounding not exercised");
    std::cout<<"PASS 21 preset gains, "<<rounded<<" rounded, actual edits and undo preserved\n";
}

void presets()
{
    Processor p,copy;
    const auto folder=juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/preset-fixtures");
    PresetManager files(p.getAPVTS(),p.getDefaultAPVTSState(),folder);
    auto old=files.readPreset("Old"), modern=files.readPreset("Current");
    require(old.isValid() && modern.isValid() && !files.readPreset("Invalid").isValid(),"preset read");
    set(p,"b11_gain",3);
    GestureCounter counter;
    for (auto* param : p.getParameters()) param->addListener(&counter);
    bool loaded = edit(p,[&](Bank& b){return b.replace('B',old,"Old");});
    for (auto* param : p.getParameters()) param->removeListener(&counter);
    require(loaded && !counter.starts && !counter.changes && !counter.ends && std::abs(gain(p)-3)<.001,
            "inactive preset altered sound or host parameters");
    choose(p,'B');
    require(p.getEQProcessor().usesLegacyDSP() && !p.snapshotView().modified('B'),"bad original mode");
    require(edit(p,[&](Bank& b){return b.addPreset(modern,"Current");}),"new preset C");
    require(!p.getEQProcessor().usesLegacyDSP(),"modern preset in old mode");
    set(p,"b11_gain",4);
    roundTrip(p,copy);
    auto saved=copy.snapshotView();
    require(saved.modified('C') && saved.origin('C')=="Current" && saved.origin('B')=="Old","lost source");
    require(files.saveSound("Export",saved.sound('C')),"export active");
    auto exported = files.readPreset("Export");
    require(exported.isValid() && exported.getNumChildren()==153 && !exported.hasProperty("duplicateMono")
            && !exported.hasProperty("satTiming")
            && !exported.hasProperty("oversamplingOrder"),"project data in preset");
    choose(copy,'B');
    require(copy.getEQProcessor().usesLegacyDSP(),"legacy after reload");
    require(edit(copy,[&](Bank& b){return b.flat('B',copy.getDefaultAPVTSState());})
            && copy.getEQProcessor().usesLegacyDSP(),"flat changed mode");
    choose(copy,'C');
    require(std::abs(gain(copy)-4)<.001,"flat leaked into another slot");
    auto damaged=saved.project();
    damaged.getChildWithName("Snapshots").setProperty("active","?",nullptr);
    juce::MemoryBlock blob;
    Processor::copyXmlToBinary(*damaged.createXml(),blob);
    auto epoch=copy.getRestoreEpoch();
    copy.setStateInformation(blob.getData(),int(blob.getSize()));
    require(copy.recoveredSnapshots() && copy.snapshotView().size()==2 && std::abs(gain(copy)-4)<.001,
            "active root recovery");
    require(!copy.editSnapshots([](Bank& b){return b.remove('B');},epoch),"stale editor command");
    std::cout << "PASS inactive preset without host events, mixed DSP versions, single export, corrupt list recovery\n";
}

struct Playing : juce::AudioPlayHead
{
    bool running=true, recording=false, looping=false;
    juce::int64 sample=0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying(running);
        info.setIsRecording(recording);
        info.setIsLooping(looping);
        info.setTimeInSamples(sample);
        return info;
    }
};

void transportMatrix()
{
    for (bool open : {false,true})
    for (bool old : {false,true})
    for (bool locked : {false,true})
    {
        Playing head;
        Processor seed,p,copy;
        if (old) loadArchive(seed,1);
        // The archive uses a Cut here. Select a gain-bearing band for the knob test.
        set(seed,"b11_type",float(ParamIDs::Bell));
        set(seed,"b11_on",1);
        set(seed,"b11_gain",3);
        if (locked) require(edit(seed,[](Bank& b){return b.lock('A',true);}),"setup lock");
        roundTrip(seed,p);
        p.setPlayHead(&head);
        p.prepareToPlay(48000,64);
        std::unique_ptr<juce::AudioProcessorEditor> editor(open ? p.createEditor() : nullptr);
        auto save=[&](float db)
        {
            roundTrip(p,copy);
            if (std::abs(gain(copy)-db)>=.001f || copy.getEQProcessor().usesLegacyDSP()!=old
                || copy.snapshotView().locked('A')!=locked)
                std::cerr<<"open="<<open<<" old="<<old<<" locked="<<locked<<" expected="<<db
                         <<" restored="<<gain(copy)<<" live="<<gain(p)<<" sample="<<head.sample<<"\n";
            require(std::abs(gain(copy)-db)<.001f && copy.getEQProcessor().usesLegacyDSP()==old
                    && copy.snapshotView().locked('A')==locked,"transport autosave");
        };
        auto block=[&](float db)
        {
            set(p,"b11_gain",db);
            juce::MidiBuffer midi;
            Buffer x(2,64);
            x.clear();
            p.processBlock(x,midi);
            require(std::abs(gain(p)-db)<.001f,"live value suppressed");
        };
        block(9);
        save(3);
        head.looping=true;
        for (auto sample : {64,128,0,48000,128})
        {
            head.sample=sample;
            block(sample==0 ? 8.f : -4.f);
            save(3);
        }
        head.running=head.looping=false;
        block(5);
        const float stopped=locked ? 3.f : 5.f;
        save(stopped);
        head.running=true;
        block(7);
        save(stopped);
        head.recording=true;
        if (!locked)
        {
            if (editor)
            {
                auto& panel=child<BandControlPanel>(*editor);
                if (panel.getSelectedBand()!=11) click(panel,"12");
                require(panel.getSelectedBand()==11,"gain edit on wrong band");
                auto& knob=child<juce::Slider>(panel,"knob-gain");
                knob.onDragStart();
                knob.setValue(6.,juce::sendNotificationSync);
                knob.onDragEnd();
            }
            else BandEditing::write(p.getAPVTS(),"b11_gain",6);
        }
        const float expected=locked ? 3.f : 6.f;
        save(expected);
        block(10);
        save(expected);
        choose(p,'B');
        block(-7);
        choose(p,'A');
        require(std::abs(gain(p)-expected)<.001f,"snapshot base changed");
        save(expected);
        copy.setPlayHead(&head);
        copy.prepareToPlay(48000,64);
        set(copy,"b11_gain",11);
        juce::MidiBuffer midi;
        Buffer x(2,64);
        x.clear();
        copy.processBlock(x,midi);
        roundTrip(copy,seed);
        require(std::abs(gain(copy)-11)<.001f && std::abs(gain(seed)-expected)<.001f,
                "second playback or resave");
        p.setPlayHead(nullptr);
        copy.setPlayHead(nullptr);
    }
    std::cout<<"PASS 8 transports: loop, seek, stop, restart, record, switch, legacy, lock, editor, reopen\n";
}

void automation()
{
    Playing head;
    Processor p,copy;
    p.setPlayHead(&head);
    set(p,"b11_gain",3);
    p.prepareToPlay(48000,64);
    juce::MidiBuffer midi;
    Buffer audio(2,64);
    audio.clear();
    p.processBlock(audio,midi);
    set(p,"b11_gain",9);
    require(std::abs(gain(p)-9)<.001,"playback suppressed");
    roundTrip(p,copy);
    require(std::abs(gain(copy)-3)<.001,"automation baked into project");
    auto* param=p.getAPVTS().getParameter("b11_gain");
    param->beginChangeGesture();
    set(p,"b11_gain",6);
    param->endChangeGesture();
    set(p,"b11_gain",10);
    choose(p,'B');
    choose(p,'A');
    require(std::abs(gain(p)-6)<.001,"lost user edit");
    require(edit(p,[](Bank& b){return b.lock('A',true);}),"lock current");
    set(p,"b11_gain",11);
    roundTrip(p,copy);
    require(std::abs(gain(copy)-6)<.001 && copy.snapshotView().locked('A'),"lock lost");
    p.setPlayHead(nullptr);
    std::cout << "PASS simulated transport, playback, manual edit, lock and autosave\n";
}

void concurrent()
{
    Processor p;
    p.prepareToPlay(48000,64);
    set(p,"b11_gain",8);
    set(p,"sat_drive",9);
    set(p,"sat_on",1);
    choose(p,'B');
    set(p,"b11_gain",-6);
    std::atomic<bool> stop {false}, valid {true};
    std::atomic<int> blocks {0};
    std::thread audio([&]
    {
        juce::MidiBuffer midi;
        Buffer data(2,64);
        while (!stop.load())
        {
            data.clear();
            data.setSample(0,0,.1f);
            p.processBlock(data,midi);
            for (int i=0; i<64; ++i)
                if (!std::isfinite(data.getSample(0,i))) valid = false;
            ++blocks;
        }
    });
    std::thread autosave([&]
    {
        for (int n=0; n<32; ++n)
        {
            juce::MemoryBlock bytes;
            p.getStateInformation(bytes);
            auto xml=Processor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
            if (!xml || !xml->getChildByName("Snapshots")) { valid=false; break; }
            auto tree=juce::ValueTree::fromXml(*xml);
            const auto id=tree.getChildWithName("Snapshots")["active"].toString();
            float db=tree.getChildWithProperty("id","b11_gain")["value"];
            if (std::abs(db-(id=="A"?8.f:-6.f))>.001f) valid=false;
        }
    });
    for (int n=0; n<64; ++n)
        if (!edit(p,[n](Bank& b){return b.select(n%2 ? 'B':'A');})) valid=false;
    autosave.join();
    stop=true;
    audio.join();
    require(valid.load() && blocks.load()>0,"concurrent change or save");
    std::cout << "PASS 64 switches, 32 concurrent saves and " << blocks << " finite audio blocks\n";
}

void editor()
{
    Processor p,copy;
    p.prepareToPlay(48000,128);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    click(*editor,"B");
    set(p,"b11_gain",2);
    click(*editor,"+ New snapshot");
    require(p.snapshotView().active()=='C' && std::abs(gain(p)-2)<.001,"plus");
    auto& panel=child<SnapshotPanel>(*editor);
    auto checkCopy=[&](char id)
    {
        require(panel.isVisible() && !panel.showingPairs(),"new copy did not open Snapshots");
        auto& list=child<juce::Viewport>(panel);
        for (auto* c:list.getViewedComponent()->getChildren())
            if (auto* row=dynamic_cast<juce::TextButton*>(c))
                if (row->isVisible() && row->getButtonText()==juce::String::charToString(id)
                    && row->getToggleState() && list.getViewArea().contains(row->getBounds())) return;
        throw std::runtime_error("new snapshot not selected and fully visible");
    };
    checkCopy('C');
    click(*editor,"Snapshots");
    require(!panel.isVisible() && p.snapshotView().active()=='C',"cannot close after duplicate");
    click(*editor,"Snapshots");
    require(panel.isVisible(),"missing overview");
    click(panel,"Lock");
    require(!child<BandControlPanel>(*editor).isEnabled(),"locked controls");
    click(*editor,"+ New snapshot");
    require(p.snapshotView().active()=='D' && child<BandControlPanel>(*editor).isEnabled(),"edit copy");
    checkCopy('D');
    click(*editor,"Reset D");
    click(*editor,"C");
    require(std::abs(gain(p)-2)<.001,"flat leaked");
    click(*editor,"Saturation");
    require(!panel.isVisible(),"overlapping panels");
    click(*editor,"Snapshots");
    require(!child<SaturationPanel>(*editor).isVisible(),"SAT overlay during snapshot browse");
    editor->setSize(912,380);
    click(*editor,"Saved pairs");
    require(panel.showingPairs(),"pair list setup");
    for (int i=4; i<26; ++i)
    {
        if (i==5) click(*editor,"Saturation");
        click(*editor,"+ New snapshot");
        checkCopy(char('A'+i));
        require(!child<SaturationPanel>(*editor).isVisible(),"new snapshot obscured by SAT");
    }
    require(p.snapshotView().active()=='Z',"no Z in editor");
    for (int width : {912,940,1600,912})
    {
        editor->setSize(width,width==912 ? 380 : width==940 ? 520 : 900);
        bool visible = false;
        for (auto* c : editor->getChildren())
        {
            if (c->isVisible()) require(editor->getLocalBounds().contains(c->getBounds()),"clipped UI");
            if (auto* b=dynamic_cast<juce::TextButton*>(c))
                if (b->getButtonText()=="Z") visible = b->isVisible() && b->getToggleState();
        }
        require(visible && !panel.getBounds().intersects(child<EQGraphComponent>(*editor).getBounds()),"active slot hidden");
    }
    roundTrip(p,copy);
    editor.reset(copy.createEditor());
    click(*editor,"Snapshots");
    require(copy.snapshotView().active()=='Z' && child<SnapshotPanel>(*editor).isVisible(),"editor reopen Z");
    std::cout << "PASS editor A-Z, +, locked controls, Flat, panel sizes and reopening on Z\n";
}
}
