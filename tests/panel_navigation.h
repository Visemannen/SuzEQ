#pragma once

// Exercise the same header controls in an empty, saved and pinned project.
namespace PanelNavigation
{
using namespace juce;
int run()
{
    int cases=0,stuck=0,wrongState=0;
    for (int count:{0,1,2}) // new instance, one saved pair, one pinned pair
    {
        Processor p;
        p.prepareToPlay(48000,64);
        if (count) require(LiveChecks::edit(p,[&](auto& b)
        {
            return b.savePair() && (count==1 || b.pinPair("AB",0));
        }),"panel fixture");
        Component host;
        host.setSize(5200,3100);
        host.setVisible(true);
        std::unique_ptr<AudioProcessorEditor> e(p.createEditor());
        host.addAndMakeVisible(*e);
        auto& pane=child<SnapshotPanel>(*e);
        auto& pairs=LiveChecks::pairControl(*e,"Saved pairs");
        auto& snapshots=LiveChecks::pairControl(*e,"Snapshots");
        auto& graph=child<EQGraphComponent>(*e);
        MemoryBlock before,after;
        p.getStateInformation(before);
        GestureCounter events;
        for (auto* param:p.getParameters()) param->addListener(&events);
        auto press=[&](TextButton& b)
        {
            auto pos=host.getLocalPoint(&b,b.getLocalBounds().getCentre());
            require(host.getComponentAt(pos)==&b && b.isEnabled() && b.onClick,"panel button unreachable");
            b.onClick();
        };
        for (int id=1;id<=6;++id)
        for (Point<int> size:{Point<int>{912,380},{940,520},{1600,900}})
        for (float scale:{1.f,2.f})
        {
            e->setScaleFactor(scale);
            e->setSize(size.x,size.y);
            child<ComboBox>(*e,"skin").setSelectedId(id,sendNotificationSync);
            auto full=graph.getBounds();
            press(pairs);
            require(pane.isVisible() && pane.showingPairs() && graph.getWidth()==full.getWidth()-292,
                    "Saved pairs did not open the correct list");
            if (!pairs.getToggleState() || snapshots.getToggleState()) ++wrongState;
            for (auto* c:pane.getChildren())
                if (auto* b=dynamic_cast<TextButton*>(c))
                    require(!b->isVisible() || (b->getButtonText()!="Pairs" && b->getButtonText()!="Snapshots"),
                            "duplicate navigation in the panel");
            if (!count) require(!pane.manage.isVisible() && pane.save.isVisible() && pane.save.isEnabled()
                    && pane.save.getButtonText()==String::fromUTF8("Save A ↔ B")
                    && pane.getLocalBounds().contains(pane.save.getBounds()),"missing first pair action");
            if (count)
            {
                auto& pin=LiveChecks::pairControl(pane,count==1?"Pin AB":"Unpin AB");
                auto centre=host.getLocalPoint(&pin,pin.getLocalBounds().getCentre());
                require(host.getComponentAt(centre)==&pin,"pair missing");
            }
            press(pairs);
            if (pane.isVisible()) { ++stuck; press(pane.close); }
            require(!pane.isVisible() && graph.getBounds()==full && !pairs.getToggleState() && !snapshots.getToggleState(),
                    "panel close lost graph space or selection");
            press(snapshots);
            require(pane.isVisible() && !pane.showingPairs() && snapshots.getToggleState() && !pairs.getToggleState(),"wrong snapshot list");
            press(pairs);
            require(pane.isVisible() && pane.showingPairs() && !snapshots.getToggleState() && pairs.getToggleState(),"switch to pairs failed");
            press(snapshots);
            require(pane.isVisible() && !pane.showingPairs(),"switch to snapshots failed");
            press(snapshots);
            require(!pane.isVisible() && graph.getBounds()==full,"second Snapshots click failed");
            press(pairs);
            press(pane.close);
            require(!pane.isVisible() && !pairs.getToggleState() && !snapshots.getToggleState() && graph.getBounds()==full,
                    "X did not clear the selection");
            ++cases;
        }
        p.getStateInformation(after);
        for (auto* param:p.getParameters()) param->removeListener(&events);
        require(before==after && !events.starts && !events.ends && !events.changes,"panel navigation wrote to host");
        if (!count)
        {
            press(pairs);
            press(pane.save);
            require(p.snapshotView().saved("AB") && pane.isVisible() && pane.showingPairs() && !pane.save.isEnabled()
                    && pane.manage.isVisible() && pairs.getToggleState(),"saving first pair closed or lost list");
            press(LiveChecks::pairControl(pane,"Pin AB"));
            press(pairs);
            require(!pane.isVisible() && p.snapshotView().toolbar()[0]=="AB","lost pin on close");
        }
    }
    std::cout<<"PANEL cases="<<cases<<" second click left open="<<stuck<<" wrong header selection="<<wrongState
             <<" project unchanged, no parameter notifications or gestures\n";
    require(cases==108,"incomplete navigation matrix");
    return stuck || wrongState ? 2 : 0;
}
}
