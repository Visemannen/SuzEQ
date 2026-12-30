#pragma once

namespace LiveChecks
{
void recovery()
{
    Processor seed,p,copy;
    seed.setOversamplingOrder(2);
    set(seed,"b11_gain",3);
    require(edit(seed,[](Bank& b){return b.rename('A',"Original") && b.savePair() && b.pinPair("AB",0);}),
            "recovery setup");
    juce::MemoryBlock good;
    seed.getStateInformation(good);
    auto encoded=[](const juce::ValueTree& tree)
    {
        juce::MemoryBlock data;
        Processor::copyXmlToBinary(*tree.createXml(),data);
        return data;
    };
    for (int i=0;i<8;++i)
    {
        roundTrip(seed,p);
        auto tree=juce::ValueTree::fromXml(*Processor::getXmlFromBinary(good.getData(),int(good.getSize())));
        auto list=tree.getChildWithName("Snapshots");
        switch (i)
        {
            case 0: tree.setProperty("dspRevision",99,nullptr); break;
            case 1: tree.getChild(0).setProperty("value","NaN",nullptr); break;
            case 2: tree.setProperty("oversamplingOrder","3x",nullptr); break;
            case 3: tree.setProperty("duplicateMono","invalid",nullptr); break;
            case 4: list.setProperty("version",99,nullptr); break;
            case 5: list.getChild(1).getChild(0).removeChild(0,nullptr); break;
            case 6: list.setProperty("active","?",nullptr); break;
            case 7: list.setProperty("pairs","!?!",nullptr); break;
        }
        auto bad=encoded(tree);
        if (i==4) bad.append("Future data",11);
        const auto epoch=p.getRestoreEpoch();
        p.setStateInformation(bad.getData(),int(bad.getSize()));
        juce::MemoryBlock saved;
        p.getStateInformation(saved);
        if (i<4)
        {
            require(p.getRestoreEpoch()==epoch && saved==good,"malformed root changed session");
            continue;
        }
        require(p.recoveredSnapshots() && p.getRestoreEpoch()!=epoch && std::abs(gain(p)-3)<.001f
                && p.getOversamplingOrder()==2,"missing recovery indication");
        require(saved==bad,"autosave lost original damaged data");
        require(!p.setExactSatTiming(!p.exactSatTiming(),p.getRestoreEpoch()),"protected timing changed");
        copy.setStateInformation(saved.getData(),int(saved.getSize()));
        require(copy.recoveredSnapshots() && std::abs(gain(copy)-3)<.001f,"recovered autosave reopen");
        BandEditing::write(p.getAPVTS(),"b11_gain",9);
        p.finishEdit();
        p.setOversamplingOrder(4);
        p.getStateInformation(saved);
        require(saved==bad && p.getOversamplingOrder()==2,"protected autosave replaced original with editor closed");
        require(!add(p) && !edit(p,[](Bank& b){return b.rename('A',"Overwrite");}),"protected bank edited");
        require(p.editsProtected() && !p.allowRecoveryEdits(epoch),"stale permission accepted");
        require((p.recoveryKind()==Processor::Recovery::pairs)==(i==7),"wrong recovery reason");
        if (i==7) require(p.snapshotView().name('A')=="Original","lost snapshot name after pair damage");
        std::unique_ptr<juce::AudioProcessorEditor> ui(p.createEditor());
        ui->setVisible(true);
        auto& dialog=child<RecoveryPrompt>(*ui);
        auto& graph=child<EQGraphComponent>(*ui);
        require(!dialog.showing() && !graph.isEnabled() && ui->getComponentAt(graph.getBounds().getCentre())==&dialog,
                "recovery gesture not shielded");
        click(*ui,"+ New snapshot");
        require(!child<SnapshotPanel>(*ui).isVisible(),"denied copy opened panel");
        require(dialog.showing() && dialog.getTitle().contains(i==7?"pairs":"active sound"),"missing recovery prompt");
        for (auto* b:dialog.getChildren())
            require(ui->getComponentAt(b->getBounds().getCentre())==b,"recovery action unreachable");
        if (i==4 || i==7)
        {
            ui->setSize(912,380);
            auto dir=juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/recovery");
            require(dir.createDirectory().wasOk(),"recovery image directory");
            auto image=ui->createComponentSnapshot(ui->getLocalBounds());
            juce::MemoryOutputStream bytes;
            require(juce::PNGImageFormat().writeImageToStream(image,bytes)
                    && dir.getChildFile(i==7?"pairs.png":"active.png").replaceWithData(bytes.getData(),bytes.getDataSize()),
                    "recovery screenshot");
        }
        click(dialog,"Keep protected");
        require(p.editsProtected() && !dialog.showing(),"Keep protected failed");
        ui->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        require(dialog.showing(),"delete did not prompt");
        ui->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        require(p.editsProtected() && !dialog.showing(),"Esc failed");
        click(*ui,"Reset A");
        p.setStateInformation(bad.getData(),int(bad.getSize()));
        click(dialog,"Allow edits");
        require(p.editsProtected(),"old dialog unlocked a new load");
        ui.reset();
        ui.reset(p.createEditor());
        click(*ui,"+ New snapshot");
        click(child<RecoveryPrompt>(*ui),"Allow edits");
        p.getStateInformation(saved);
        require(!p.editsProtected() && p.recoveredSnapshots() && saved==bad && p.snapshotView().size()==2
                && child<EQGraphComponent>(*ui).isEnabled(),"permission replayed edit or lost original");
        ui.reset();
        BandEditing::write(p.getAPVTS(),"b11_gain",6);
        roundTrip(p,copy);
        require(std::abs(gain(copy)-6)<.001f,"lost edit after recovery");
    }
    roundTrip(seed,p);
    require(!p.recoveredSnapshots() && !p.editsProtected() && p.snapshotView().toolbar()[0]=="AB","recovery leaked into valid session");
    {
        Playing head;
        Processor bank,live,reference;
        roundTrip(seed,bank);
        for (int i=2;i<26;++i)
        {
            require(add(bank),"recovery full bank");
            set(bank,"b11_gain",float(i-12));
        }
        choose(bank,'A');
        set(bank,"b11_on",1);
        set(bank,"b11_freq",750);
        roundTrip(bank,reference);
        juce::MemoryBlock bytes,stored;
        bank.getStateInformation(bytes);
        auto tree=juce::ValueTree::fromXml(*Processor::getXmlFromBinary(bytes.getData(),int(bytes.getSize())));
        tree.getChildWithName("Snapshots").setProperty("pin2","ZZ",nullptr);
        bytes=encoded(tree);
        live.setStateInformation(bytes.getData(),int(bytes.getSize()));
        require(live.editsProtected() && live.snapshotView().size()==26 && live.snapshotView().toolbar()[0]=="AB",
                "pair repair discarded intact data");
        for (auto* engine : {&live,&reference})
        {
            engine->setPlayHead(&head);
            engine->prepareToPlay(48000,64);
            set(*engine,"b11_gain",9);
        }
        juce::MidiBuffer midi;
        double energy=0;
        for (int block=0;block<96;++block)
        {
            Buffer x(2,64),y(2,64);
            for (int j=0;j<64;++j)
                for (int ch=0;ch<2;++ch)
                    x.setSample(ch,j,float(.01*std::sin(juce::MathConstants<double>::twoPi*j/64)));
            y.makeCopyOf(x);
            live.processBlock(x,midi);
            reference.processBlock(y,midi);
            for (int ch=0;ch<2;++ch) for (int j=0;j<64;++j)
            {
                require(x.getSample(ch,j)==y.getSample(ch,j),"protected playback differs");
                if (block>=80) energy+=juce::square(double(x.getSample(ch,j)));
            }
        }
        require(energy>0 && live.allowRecoveryEdits(live.getRestoreEpoch()),"unlock during playback");
        live.getStateInformation(stored);
        require(stored==bytes && std::abs(gain(live)-9)<.001f,"approval captured automation or interrupted playback");
        BandEditing::write(live.getAPVTS(),"b11_gain",6);
        roundTrip(live,copy);
        require(copy.snapshotView().name('A')=="Original" && copy.snapshotView().toolbar()[0]=="AB"
                && copy.snapshotView().size()==26 && std::abs(gain(copy)-6)<.001f,"full repaired bank lost edits");
        choose(copy,'Z');
        require(std::abs(gain(copy)-13)<.001f,"lost last sound in recovered bank");
        std::cout<<"PASS 26 protected snapshots, valid pin, bit-identical automated playback and edit during transport\n";
    }
    auto dir=juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/preset-fixtures");
    PresetManager files(p.getAPVTS(),p.getDefaultAPVTSState(),dir);
    require(files.savePreset("First take"),"fixture save");
    auto path=dir.getChildFile("First take.suzeq");
    auto original=path.loadFileAsString();
    PresetManager blocked(p.getAPVTS(),p.getDefaultAPVTSState(),path);
    require(!blocked.savePreset("New take") && original==path.loadFileAsString(),"write error damaged preset");
    require(files.presetExists("First take") && !files.saveSound("First take",juce::ValueTree("Bad"))
            && original==path.loadFileAsString(),"invalid overwrite damaged preset");
    // Two instances can answer prompts for the same path in reverse order.
    // The test uses only generated files below out/.
    PresetManager other(p.getAPVTS(),p.getDefaultAPVTSState(),dir);
    auto label=dir.getNonexistentChildFile("Late prompt",".suzeq").getFileNameWithoutExtension();
    auto file=dir.getChildFile(label+".suzeq");
    auto absent=files.inspect(label);
    auto sound=p.getDefaultAPVTSState().createCopy();
    auto control=sound.getChildWithProperty("id","b11_gain");
    require(control.isValid(),"missing gain");
    control.setProperty("value",3,nullptr);
    require(absent && !absent->exists && other.saveConfirmed(*absent,sound)
            && !files.saveConfirmed(*absent,sound),"stale create replaced a newer file");
    auto first=files.inspect(label);
    require(first && first->exists && first->bytes.getSize()>0,"read preset revision");
    control.setProperty("value",6,nullptr);
    require(other.saveConfirmed(*first,sound),"confirmed overwrite");
    auto second=other.inspect(label);
    require(second && first->bytes!=second->bytes && first->bytes.getSize()==second->bytes.getSize()
            && !files.saveConfirmed(*first,p.getDefaultAPVTSState()) && !files.deleteConfirmed(*first)
            && file.loadFileAsString().contains("b11_gain"),"changed preset was overwritten or deleted");
    auto kept=files.inspect(label);
    require(kept && kept->bytes==second->bytes && files.deleteConfirmed(*second)
            && !file.exists() && !files.saveConfirmed(*second,sound) && !other.deleteConfirmed(*second)
            && !file.exists(),"stale prompt restored a deleted file");
    require(file.create().wasOk() && !files.saveConfirmed(*absent,sound),"empty file treated as absent");
    auto empty=files.inspect(label);
    require(empty && empty->exists && empty->bytes.getSize()==0 && other.deleteConfirmed(*empty),
            "empty preset could not be moved");
    require(!files.inspect("../Late prompt") && !files.inspect("Flat"),"unsafe inspection path");
    std::cout<<"PASS competing preset saves, same-size edits, stale removal, missing and empty files\n";
    std::cout<<"PASS 4 rejected roots, 4 protected recoveries, autosave, editor reopen, Esc, stale dialog, explicit edit, failed preset writes\n";
}
}
