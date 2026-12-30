#pragma once
#include "SnapshotSet.h"

#include <cstring>

static void loadArchive(Processor& proc, int scene)
{
    juce::MemoryBlock wrapper, component;
    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(
        "tests/reference/v1-scene-" + juce::String(scene) + ".bin");
    require(file.loadFileAsData(wrapper), "missing original scene");
    auto outer = Processor::getXmlFromBinary(wrapper.getData(), int(wrapper.getSize()));
    require(outer && outer->getChildByName("IComponent")
            && component.fromBase64Encoding(outer->getChildByName("IComponent")->getAllSubText()),
            "archived state");
    proc.setStateInformation(component.getData(), int(component.getSize()));
}

// Exercise the real DSP with each historical component and a copy that has
// passed through the proposed project representation. Keep global OS identical.
void snapshotAudio(bool integrated = false)
{
    for (int scene=0; scene<4; ++scene)
    {
        Processor reference, copy;
        loadArchive(reference,scene);
        if (integrated)
        {
            Processor session;
            loadArchive(session,scene);
            auto view=session.snapshotView();
            require(view.active()=='A' && view.size()==2 && !view.modified('A')
                    && view.sound('A').isEquivalentTo(view.sound('B')),"1.0 import mismatch");
            require(session.editSnapshots([](auto& bank){return bank.duplicate('A');},
                                          session.getRestoreEpoch()),"copy to C");
            juce::MemoryBlock state;
            session.getStateInformation(state);
            copy.setStateInformation(state.getData(),int(state.getSize()));
            require(copy.snapshotView().active()=='C' && copy.getOversamplingOrder()==reference.getOversamplingOrder(),
                    "integrated state");
        }
        else
        {
            SuzEQ::SnapshotSet working(copy.getAPVTS());
            require(working.addPreset(reference.getAPVTS().copyState(),"Old") && working.select('A'),
                    "old sound into inactive slot");
            auto xml = juce::parseXML(working.project().createXml()->toString());
            require(xml && working.restore(juce::ValueTree::fromXml(*xml)) && working.select('C'),
                    "read old snapshot");
            copy.getAPVTS().replaceState(working.sound('C'));
        }
        copy.setOversamplingOrder(reference.getOversamplingOrder());
        require(copy.getEQProcessor().usesLegacyDSP(), "old sound switched DSP");
        for (auto* p : {&reference,&copy}) p->prepareToPlay(48000, 257);
        juce::MidiBuffer midi;
        for (int block=0; block<64; ++block)
        {
            Buffer a(2,257);
            for (int i=0; i<257; ++i)
            {
                const double t = (block*257+i)/48000.;
                a.setSample(0,i,float(.17*std::sin(juce::MathConstants<double>::twoPi*230*t)));
                a.setSample(1,i,float(.11*std::cos(juce::MathConstants<double>::twoPi*4800*t)));
            }
            Buffer b(a);
            reference.processBlock(a,midi);
            copy.processBlock(b,midi);
            for (int channel=0; channel<2; ++channel)
                require(std::memcmp(a.getReadPointer(channel),b.getReadPointer(channel),
                                    257*sizeof(float)) == 0, "snapshot audio differs");
        }
    }
    std::cout << "PASS 4 historical scenes after " << (integrated ? "integrated" : "detached") << " snapshot round trip, 131584 bit-identical samples\n";
}

void snapshotChecks()
{
    snapshotAudio();
    Processor proc;
    auto& params = proc.getAPVTS();
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/preset-fixtures");
    PresetManager presets(params, proc.getDefaultAPVTSState(), folder);
    const auto defaults = params.copyState();
    SuzEQ::SnapshotSet slots(params);
    require(slots.size() == 2 && slots.active() == 'A', "expected A and B");

    // The host fixture contains an actual archived VST3 component, including
    // extra wrapper bytes after the JUCE XML. No preset files from the user.
    loadArchive(proc,1);
    require(proc.getEQProcessor().usesLegacyDSP() && slots.restore(params.copyState()), "v1 restore");
    require(!slots.sound('A').hasProperty("dspRevision")
            && !slots.sound('B').hasProperty("oversamplingOrder"), "unexpected slot properties");
    const auto original = slots.sound('A');
    const auto vocal = juce::String::fromUTF8("S\xc3\xa5ng");
    require(slots.rename('A', vocal) && slots.lock('A', true), "lock A");
    require(!slots.capture(defaults) && !slots.flat('A', defaults), "locked A changed");
    require(slots.duplicate('A') && slots.active() == 'C', "duplicate A");
    require(slots.flat('C', defaults) && !slots.sound('C').hasProperty("dspRevision"),
            "Flat lost old sound mode");
    require(slots.sound('A').isEquivalentTo(original), "Flat leaked across slots");

    // Real .suzeq files generated in presetModes(). Loading into a specific
    // slot does not alter the selected slot. Saving sends only one payload.
    require(presets.loadPreset("Old") && slots.replace('B', params.copyState(), "Old"),
            "load old file into B");
    require(slots.active() == 'C' && slots.origin('B') == "Old", "load into changed selection");
    require(presets.loadPreset("Current") && slots.addPreset(params.copyState(), "Current"),
            "load new file");
    require(slots.active() == 'D' && slots.rename('D', "Air"), "new D");
    auto detached = slots.sound('D');
    detached.removeAllChildren(nullptr);
    require(slots.sound('D').getNumChildren() == 153 && !slots.addPreset(detached,"broken"),
            "payload is not isolated");
    require(!slots.copyTo('D', 'A') && !slots.remove('A') && !slots.select('Z'), "invalid edit");
    require(slots.copyTo('D','B') && slots.origin('B') == "Current" && slots.undo()
            && slots.origin('B') == "Old", "overwrite undo");
    proc.setOversamplingOrder(2);
    for (char id : {'B','D','B','D'})
    {
        params.replaceState(slots.sound(id));
        require(proc.getEQProcessor().usesLegacyDSP() == (id == 'B')
                && proc.getOversamplingOrder() == 2, "wrong DSP or OS");
        require(presets.savePreset("Export") && presets.loadPreset("Export")
                && proc.getEQProcessor().usesLegacyDSP() == (id == 'B'), "preset export");
        auto file = juce::XmlDocument::parse(folder.getChildFile("Export.suzeq"));
        require(file && !file->getChildByName("SuzEQState")->getChildByName("Snapshots"),
                "project metadata in preset");
    }
    require(presets.savePreset("Transient") && slots.replace('C',params.copyState(),"Transient")
            && presets.deletePreset("Transient") && slots.sound('C').isEquivalentTo(params.copyState()),
            "snapshot depended on file");
    set(proc,"b11_gain",7);
    require(slots.capture(params.copyState()) && slots.name('D') == "Air", "capture");
    for (char id = 'E'; id <= 'Z'; ++id)
        require(slots.duplicate(slots.active()) && slots.active() == id, "add A-Z");
    require(slots.size()==26 && !slots.duplicate('Z') && !slots.addPreset(defaults,"Full"), "overflow");
    require(slots.remove('E') && slots.contains('Z') && slots.undo() && slots.contains('E'),
            "undo deletion");
    require(slots.remove('E') && slots.duplicate('A') && slots.active() == 'E', "reuse hole");
    require(slots.select('D'), "select before save");
    const auto project = slots.project();
    auto xml = project.createXml();
    auto saved = xml->toString();
    auto decoded = juce::parseXML(saved);
    SuzEQ::SnapshotSet restored(params);
    require(decoded && restored.restore(juce::ValueTree::fromXml(*decoded)), "snapshot parse");
    require(restored.size()==26 && restored.active()=='D' && restored.name('A')==vocal
            && restored.locked('A') && restored.origin('C')=="Transient"
            && !restored.undo(), "project round trip");
    for (char id='A'; id<='Z'; ++id)
    {
        auto after = restored.sound(id);
        require(after.createXml()->isEquivalentTo(slots.sound(id).createXml().get(), true),
                "slot content changed");
    }
    for (int i=0; i<7; ++i)
    {
        auto bad = project.createCopy();
        auto list = bad.getChildWithName("Snapshots");
        auto first = list.getChild(0);
        switch (i)
        {
            case 0: list.setProperty("version",2,nullptr); break;
            case 1: list.setProperty("active","?",nullptr); break;
            case 2: first.setProperty("id","B",nullptr); break;
            case 3: first.setProperty("locked",9,nullptr); break;
            case 4: first.getChild(0).removeChild(0,nullptr); break;
            case 5: first.getChild(0).getChild(0).setProperty("value","nan",nullptr); break;
            case 6: list.addChild(first.createCopy(),-1,nullptr); break;
        }
        require(!restored.restore(bad) && restored.active()=='D' && restored.size()==26
                && restored.name('A')==vocal, "invalid project changed slots");
    }
    require(restored.restore(original) && restored.size()==2 && !restored.locked('A')
            && !restored.remove('B') && !restored.undo(), "stale session or minimum size");
    std::cout << "PASS detached A-Z, archived state, presets, Flat, delete, undo, 7 invalid collections; "
              << saved.getNumBytesAsUTF8() << " bytes for 26 slots\n";
}
