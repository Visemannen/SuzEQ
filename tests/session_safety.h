#pragma once
#include "HostInput.h"
#include "ui/CopyConfirmation.h"

namespace LiveChecks
{
void stoppedAutomation()
{
    Playing head;
    head.running=false;
    Processor p,copy;
    p.setPlayHead(&head);
    p.prepareToPlay(48000,64);
    juce::MidiBuffer midi;
    Buffer block(2,64);
    BandEditing::write(p.getAPVTS(),"b11_gain",3);
    for (float db : {9.f,-3.f,6.f,0.f,3.f,9.f})
    {
        {
            SuzEQ::HostInput seek(false,true);
            set(p,"b11_gain",db);
        }
        require(std::abs(gain(p)-db)<.001f,"stopped automation not applied");
        block.clear();
        p.processBlock(block,midi);
        roundTrip(p,copy);
        require(std::abs(gain(copy)-3)<.001f,"stopped automation replaced saved gain");
    }
    // Both an explicit gesture and an ordinary stopped parameter queue in
    // other hosts must still be able to set a new base.
    BandEditing::write(p.getAPVTS(),"b11_gain",6);
    roundTrip(p,copy);
    require(std::abs(gain(copy)-6)<.001f,"gesture after seek lost");
    {
        SuzEQ::HostInput editQueue(false,false);
        set(p,"b11_gain",5);
    }
    roundTrip(p,copy);
    require(std::abs(gain(copy)-5)<.001f,"stopped edit in other host lost");
    p.setPlayHead(nullptr);
    std::cout<<"PASS stopped cursor, six read points, gesture and ordinary stopped queue\n";
}

void safeEdits()
{
    stoppedAutomation();
    Processor p,copy;
    p.prepareToPlay(48000,64);
    auto& state=p.getAPVTS();
    auto change=[&](float value)
    {
        BandEditing::begin(state);
        BandEditing::write(state,"b11_gain",value);
    };
    auto saved=[&](float db)
    {
        roundTrip(p,copy);
        return std::abs(gain(copy)-db)<.001f;
    };
    change(3);
    require(edit(p,[](Bank& b){return b.lock('A',true);}),"lock A");
    set(p,"b11_gain",11);
    require(saved(3),"locked save");
    require(edit(p,[](Bank& b){return b.lock('A',false);}),"unlock A");
    const bool unlock=saved(3);
    std::cout<<"PROBE unlock restored "<<gain(copy)<<" dB\n";
    choose(p,'B');
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto undo=[&]{ require(editor->keyPressed(juce::KeyPress('z',juce::ModifierKeys::commandModifier,0)),"Ctrl+Z"); };
    change(4);
    require(edit(p,[](Bank& b){return b.rename('B',"Quiet verse");}),"name B");
    change(6);
    {
        SuzEQ::HostInput queue(true);
        set(p,"b11_gain",9);
    }
    require(saved(6),"queue flush overwrote gesture");
    undo();
    const bool first=saved(4) && copy.snapshotView().name('B')=="Quiet verse";
    undo();
    const bool second=saved(4) && copy.snapshotView().name('B').isEmpty();
    undo();
    const bool third=saved(0) && copy.snapshotView().active()=='B';
    std::cout<<"PROBE undo edit/name/edit "<<first<<" "<<second<<" "<<third<<"\n";
    require(unlock && first && second && third,"lock or ordered undo regression");
    change(1);
    change(2);
    undo();
    require(saved(1),"consecutive edit merged");
    undo();
    require(saved(0),"first edit lost");
    std::cout<<"PASS lock, unlock, ordered undo, playback excluded from history\n";
}

void sharedTargets()
{
    Processor p,copy;
    set(p,"b11_gain",3);
    choose(p,'B');
    set(p,"b11_gain",-4);
    require(edit(p,[](Bank& b)
    {
        return b.rename('B',"Verse") && b.savePair() && b.renamePair("AB","Main")
            && b.pinPair("AB",0) && b.duplicate('A') && b.assign(0,'C')
            && b.savePair() && b.renamePair("CB","Alt") && b.pinPair("CB",1);
    }),"shared B setup");
    while (p.snapshotView().size()<26) require(add(p),"fill A-Z");
    choose(p,'A');
    auto before=p.snapshotView().project().createXml();
    auto same=[&]{return before->isEquivalentTo(p.snapshotView().project().createXml().get(),false);};
    require(!add(p) && !edit(p,[](Bank&){return false;}) && same(),"full or cancelled action changed project");
    require(edit(p,[](Bank& b){return b.lock('B',true);}),"lock target");
    auto prepare=[&]{return SuzEQ::CopyConfirmation::prepare(p,'A','B',p.getRestoreEpoch());};
    require(!prepare(),"confirmation for locked target");
    require(!edit(p,[](Bank& b){return b.copyTo('A','B');})
            && !edit(p,[](Bank& b){return b.replace('B',b.sound('A'),"New");})
            && !edit(p,[](Bank& b){return b.remove('B');})
            && !edit(p,[&](Bank& b){return b.flat('B',p.getDefaultAPVTSState());}),"locked overwrite");
    auto undo=[&]{require(edit(p,[](Bank& b){return b.undo();}) && same(),"undo did not restore full bank");};
    undo();
    const auto request=prepare();
    require(request && request->details.contains("Verse") && request->details.contains("AB   Main")
            && request->details.contains("CB   Alt"),"incomplete copy confirmation");
    {
        auto box=request->dialog(nullptr);
        require(box->getName()=="Copy A to B?" && box->getNumButtons()==2
                && box->getButton(0)->getButtonText()=="Cancel" && box->getButton(0)->getCommandID()==0
                && box->getButton(1)->getButtonText()=="Replace B" && box->getButton(1)->getCommandID()==1
                && static_cast<juce::Component&>(*box).keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),
                "copy buttons or escape");
    }
    require(!request->apply(p,0) && same(),"cancelled copy changed bank");
    require(request->apply(p,1),"copy to shared B");
    roundTrip(p,copy);
    for (auto key : {"AB","CB"})
    {
        require(edit(copy,[&](Bank& b){return b.recallPair(key) && b.select('B');}),"missing pair");
        auto view=copy.snapshotView();
        require(std::abs(gain(copy)-3)<.001f && view.name('B')=="Verse" && view.size()==26
             && view.toolbar()[0]=="AB" && view.toolbar()[1]=="CB"
             && view.pairTitle("AB")=="Main" && view.pairTitle("CB")=="Alt","links lost");
    }
    undo();
    require(!request->apply(p,1) && same(),"stale confirmation applied twice");
    require(edit(p,[](Bank& b){return b.remove('B');}) && p.snapshotView().pairs().empty(),"remove linked B");
    undo();
    require(edit(p,[&](Bank& b){return b.flat('B',p.getDefaultAPVTSState());}),"reset B");
    undo();
    require(edit(p,[](Bank& b){return b.replace('B',b.sound('A'),"Other");}),"load into B");
    undo();
    roundTrip(p,copy);
    choose(copy,'B');
    require(std::abs(gain(copy)+4)<.001f,"undo did not restore original B");
    std::cout<<"PASS full A-Z, shared B, two pinned pairs, copy, lock, load, reset, remove, undo, reopen\n";
}
}
