#pragma once
#include <juce_data_structures/juce_data_structures.h>

namespace checks
{
// A synthetic component inside a real VST3 state. Preserve JUCE's private
// suffix when changing the size of the test XML.
inline ValueTree componentState(MemoryBlock& state, int count=0, int damage=0)
{
    auto outer=AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    auto* node=outer?outer->getChildByName("IComponent"):nullptr;
    MemoryBlock data;
    require(node && data.fromBase64Encoding(node->getAllSubText()),"component unavailable");
    auto xml=AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    require(xml && xml->hasTagName("SuzEQState"),"missing SuzEQState");
    auto tree=ValueTree::fromXml(*xml);
    if (!count) return tree;
    auto list=tree.getChildWithName("Snapshots");
    require(list.isValid() && list["active"].toString()=="A","missing source snapshots");
    auto other=list.getChild(1).createCopy();
    list.removeChild(1,nullptr);
    list.setProperty("pairs","ABA",nullptr);
    list.setProperty("nameAB","Verse and chorus",nullptr);
    list.setProperty("pin0","AB",nullptr);
    for (int i=1;i<count;++i)
    {
        auto item=other.createCopy();
        item.setProperty("id",String::charToString(juce_wchar('A'+i)),nullptr);
        item.setProperty("name","Take "+String(i),nullptr);
        item.setProperty("locked",i%2,nullptr);
        item.getChild(0).setProperty("dspRevision",i%4,nullptr);
        item.getChild(0).getChildWithProperty("id","b11_gain").setProperty("value",i-12,nullptr);
        list.appendChild(item,nullptr);
    }
    if (damage==1) list.setProperty("version",99,nullptr);
    if (damage==2) list.setProperty("pin2","ZZ",nullptr);
    const size_t end=9+ByteOrder::littleEndianInt(static_cast<char*>(data.getData())+4);
    require(end<=data.getSize(),"invalid component length");
    MemoryBlock next;
    AudioProcessor::copyXmlToBinary(*tree.createXml(),next);
    next.append(static_cast<char*>(data.getData())+end,data.getSize()-end);
    node->deleteAllChildElements();
    node->addTextElement(next.toBase64Encoding());
    AudioProcessor::copyXmlToBinary(*outer,state);
    return tree;
}

inline void protectedBanks(Host& host)
{
    for (int n : {2,6,26}) for (int damage : {1,2})
    {
        MemoryBlock input,output;
        ValueTree expected;
        {
            Fixture t(host,48000,64);
            t.band(0,750,3,.707);
            t.fx->getStateInformation(input);
            expected=componentState(input,n,damage);
            t.fx->setStateInformation(input.getData(),int(input.getSize()));
            t.set("Band 12 Gain",.65f);
            process(t,64);
            runBlock(t);
            require(abs(t.param("Band 12 Gain").getValue()-.65f)<.0001f,"controller not moved");
            t.fx->getStateInformation(output);
            require(expected.isEquivalentTo(componentState(output)),"VST3 autosave overwrote protected bank");
        }
        Fixture reopened(host,48000,64);
        reopened.fx->setStateInformation(output.getData(),int(output.getSize()));
        process(reopened,64);
        runBlock(reopened);
        require(abs(reopened.param("Band 12 Gain").getValue()-.55f)<.0001f,"protected gain lost on reopen");
        MemoryBlock saved;
        reopened.fx->getStateInformation(saved);
        require(expected.isEquivalentTo(componentState(saved)),"second VST3 save lost protected data");
    }
    cout<<"PASS 6 protected VST3 banks, 2/6/26 slots, controller +9, autosave, reopen +3, second save"<<endl;
}

inline void bankRoundTrip(Host& host,const char* dir,bool seed)
{
    auto root=File::getCurrentWorkingDirectory().getChildFile(dir);
    for (int n : {2,6,26})
    {
        auto file=root.getChildFile("bank-"+String(n)+".bin");
        Fixture t(host,48000,64);
        MemoryBlock input,output;
        if (seed)
        {
            require(!file.exists(),"expected an empty fixture directory");
            t.band(0,750,3,.707);
            t.fx->getStateInformation(input);
            componentState(input,n);
        }
        else require(file.loadFileAsData(input),"missing test bank");
        t.fx->setStateInformation(input.getData(),int(input.getSize()));
        process(t,64);
        runBlock(t);
        require(abs(t.param("Band 12 Gain").getValue()-.55f)<.0001f,"wrong active gain");
        t.fx->getStateInformation(output);
        const auto tree=componentState(output);
        auto list=tree.getChildWithName("Snapshots");
        bool matches=list["active"].toString()=="A" && list.getNumChildren()==n
            && list["pairs"].toString()=="ABA" && list["pin0"].toString()=="AB"
            && list["nameAB"].toString()=="Verse and chorus" && int(tree["dspRevision"])==3
            && abs(float(tree.getChildWithProperty("id","b11_gain")["value"])-3)<.001f;
        for (int i=1;i<n && matches;++i)
        {
            const auto item=list.getChild(i);
            matches=item["name"].toString()=="Take "+String(i) && int(item["locked"])==i%2
                && int(item.getChild(0)["dspRevision"])==i%4
                && abs(float(item.getChild(0).getChildWithProperty("id","b11_gain")["value"])-(i-12))<.001f;
        }
        cout<<"bank "<<n<<" active +3 stored "<<list.getNumChildren()<<" metadata "<<matches<<endl;
        auto dest=seed ? file : root.getChildFile("returned-"+String(n)+".bin");
        require(!dest.exists() && dest.replaceWithData(output.getData(),output.getSize()),"cannot save test bank");
    }
}
}
