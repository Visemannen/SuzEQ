#include "PluginEditor.h"
#include "ui/CopyConfirmation.h"
#include "ui/MenuArt.h"
#include "ui/PresetBrowser.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace
{
using View = SuzEQ::EditorView;
constexpr int fitId = 1, resetId = 2, restoreId = 3, sizeId = 10;
constexpr View sizes[] { {912,380}, {}, {1200,650}, {1600,900} };
constexpr int percentages[] { 75, 85, 90, 100, 110, 125, 150, 175, 200 };
}

//==============================================================================
SuzEQAudioProcessorEditor::SuzEQAudioProcessorEditor(SuzEQAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      eqGraph(p),
      controlPanel(p),
      changes(p),
      match(p),
      outputNotice(p.getEQProcessor().outputProtection(),p.getExportAlert())
{
    // Keep the look local to this editor and its children.
    setLookAndFeel(&laf);

    aboutShortcut.setComponentID("aboutShortcut");
    aboutShortcut.setTitle("About SuzEQ");
    aboutShortcut.setTooltip("About SuzEQ, Discord and licences");
    aboutShortcut.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    aboutShortcut.onClick = [this]
    {
        if (!help || !help->isVisible()) aboutButton.onClick();
        help->showArticle("about", true);
    };
    addAndMakeVisible(aboutShortcut);

    skinMenu.setName("Skin");
    skinMenu.setComponentID("skin");
    for (int i = 0; i < SuzEQLookAndFeel::Count; ++i)
        skinMenu.addItem(SuzEQLookAndFeel::palette(i).name,i+1);
    skinMenu.setSelectedId(juce::jlimit(0,int(SuzEQLookAndFeel::Count)-1,p.editorSkin)+1,
                           juce::dontSendNotification);
    skinMenu.open=[this]{ showSkins(); };
    eqGraph.showTypes=[this](auto& node,int band){ showFilterChoices(node,band,false); };
    controlPanel.slopeCombo.open=[this]{ showFilterChoices(controlPanel.slopeCombo,controlPanel.getSelectedBand(),true); };
    skinMenu.onChange = [this] { applySkin(); };
    addAndMakeVisible(skinMenu);
    skinMenu.setTooltip("Choose a colour theme for this instance");
    settings.setComponentID("settings");
    settings.setName("Settings");
    settings.setTooltip("Settings, band detail, SAT timing, hover tips and User Guide");
    settings.onClick = [this]{ showSettings(); };
    addAndMakeVisible(settings);
    analyzerPreButton.setTooltip("Show the input spectrum before EQ and saturation.");
    analyzerPostButton.setTooltip("Show the spectrum after EQ and saturation, before the final Output control.");
    changesButton.setTooltip("Compare input and final output. Analysis starts only when you choose Measure 3 s.");
    changesButton.onClick=[this]{ showChanges(!changes.isVisible()); };
    addAndMakeVisible(changesButton);
    addChildComponent(changes);
    matchButton.setName("Match level");
    matchButton.setTooltip("Match level: compare input and processed audio by lowering the louder side. Preview only.");
    matchButton.onClick=[this]{ showMatch(!match.isVisible()); };
    addAndMakeVisible(matchButton);
    addChildComponent(match);
    slotMenu.setTooltip("Rename, lock, copy or remove a snapshot");
    grid.close.setTooltip("Close the list without changing the sound");
    outputGainSlider.setTooltip("Adjust the final output level in dB");
    saveButton.setTooltip("Save this sound as a preset for other projects");

    // ── Add components ────────────────────────────────────────────────────────
    addAndMakeVisible(eqGraph);
    eqGraph.setBandDetail(p.bandDetail);
    addAndMakeVisible(controlPanel);

    // ── Header controls ───────────────────────────────────────────────────────
    analyzerPreButton.setClickingTogglesState(true);
    analyzerPostButton.setClickingTogglesState(true);
    addAndMakeVisible(analyzerPreButton);
    addAndMakeVisible(analyzerPostButton);

    // Freeze button — pauses spectrum FFT updates
    freezeButton.setClickingTogglesState(true);
    freezeButton.setTooltip("Pause the spectrum. Audio keeps playing.");
    freezeButton.onClick = [this]()
    {
        eqGraph.setSpectrumFrozen(freezeButton.getToggleState() || (library && library->isVisible()));
    };
    addAndMakeVisible(freezeButton);

    // Oversampling remains shared between comparison slots.
    // The button shows the current multiplier.
    osButton.setClickingTogglesState(false);
    osButton.setTooltip("Choose the oversampling factor and filter. Check the latency before playback.");
    osButton.onClick = [this]
    {
        if (protectEdits()) return;
        showGrid(-1);
        osPanel.open();
    };
    osPanel.dismiss=[this]
    {
        osPanel.setVisible(false);
        if (osButton.isShowing() && getPeer()) osButton.grabKeyboardFocus();
    };
    osPanel.changed=[this]
    {
        updateOSButton(audioProcessor.getOversamplingOrder());
        if (snapshots.isVisible()) refreshSlots();
    };
    addChildComponent(osPanel);
    addAndMakeVisible(osButton);

    osButton.setComponentID("osStatus");

    // Keep the legacy state key even though the narrow range is 12 dB.
    gainLimitButton.setClickingTogglesState(false);
    gainLimitButton.setTooltip("Switch the graph and Gain editing range between +/-12 and +/-30 dB. Existing gains stay unchanged.");
    gainLimitButton.onClick = [this]()
    {
        if (protectEdits()) return;
        narrowScale = !narrowScale;
        audioProcessor.getAPVTS().state.setProperty("gainLimit18",
                                                     narrowScale ? 1 : 0, nullptr);
        updateGainLimitButton();
    };
    addAndMakeVisible(gainLimitButton);

    // Restore persisted gain limit state (saved as ValueTree property, same mechanism as OS order)
    narrowScale = (int(audioProcessor.getAPVTS().state.getProperty("gainLimit18", 1)) != 0);
    updateGainLimitButton();

    updateOSButton(audioProcessor.getOversamplingOrder());
    startTimerHz(10);

    addChildComponent(choices);
    addAndMakeVisible(undoButton);
    addAndMakeVisible(redoButton);
    addAndMakeVisible(historyButton);
    undoButton.onStateChange=redoButton.onStateChange=[this]{ updateEditHint(); };
    undoButton.setName("Undo");
    redoButton.setName("Redo");
    historyButton.setName("Edit history");
    historyButton.setTitle("Edit history");
    historyButton.setComponentID("slotHistory");
    historyButton.setTooltip("Jump to an edit in this instance. History lasts until the project reloads.");
    undoButton.onClick=[this]{ audioProcessor.finishEdit(); const auto h=audioProcessor.editHistory(); navigate(h.position-1,h.version); };
    redoButton.onClick=[this]{ audioProcessor.finishEdit(); const auto h=audioProcessor.editHistory(); navigate(h.position+1,h.version); };
    historyButton.onClick=[this]
    {
        audioProcessor.finishEdit();
        const auto h=audioProcessor.editHistory(true);
        choices.begin(historyButton,"Edit history",322,[this,v=h.version,epoch=session,rev=edits](int target)
        {
            if (session==epoch && rev==audioProcessor.getEditEpoch()) navigate(target,v);
        });
        for (int i=0;i<=h.total;++i)
            choices.add(i,(i>h.position?"Redo   ":"")+h.labels[i],i!=h.position,i==h.position);
        choices.show(h.position>0?h.position-1:0);
    };
    addChildComponent(grid);
    grid.setWantsKeyboardFocus(true);
    grid.addAndMakeVisible(grid.close);
    grid.close.onClick=[this]{ showGrid(-1); };
    for (auto& b : grid.buttons)
    {
        grid.addChildComponent(b);
        b.onClick=[this,&b]{ assignSlot(choosing,char(b.getComponentID()[0])); };
    }
    for (int i=0;i<2;++i)
    {
        auto& b=letters[size_t(i)];
        addAndMakeVisible(b);
        b.setComponentID("listen"+juce::String(i+1));
        b.onClick=[this,i]{ chooseSlot(char(comparison[i])); };
        b.onStateChange=[this,i,&b]{ previewComparison(b.isOver() && !b.isDown()?i:-1); };
        auto& selector=pick[size_t(i)];
        addAndMakeVisible(selector);
        selector.setComponentID("slot"+juce::String(i+1));
        selector.onClick=[this,i]{ showGrid(choosing==i?-1:i); };
    }
    for (int i=0;i<3;++i)
    {
        auto& b=shortcuts[size_t(i)];
        addAndMakeVisible(b);
        b.setComponentID("pin"+juce::String(i+1));
        b.onClick=[this,i]
        {
            auto k=pins[size_t(i)];
            if (k.isEmpty()) showPairs();
            else if (k==comparison) compare.onClick();
            else recallPair(k);
        };
        b.move=[this,i](int delta)
        {
            int target=i+delta;
            if (target>=0 && target<3 && target!=i && pins[size_t(i)].isNotEmpty())
                perform([=](Slots& bank){return bank.movePin(i,target);},false);
        };
        b.drag=[this,i](juce::Point<int> position,bool drop)
        {
            if (drop && dragSource!=i) return;
            dragSource=i;
            dropTarget=-1;
            for (int j=0;j<3;++j)
                if (i!=j && shortcuts[size_t(j)].getBounds().contains(position))
                    dropTarget=j;
            if (!drop) { repaint(0,0,getWidth(),HEADER_HEIGHT); return; }
            const int target=dropTarget;
            endPinDrag();
            if (target>=0) shortcuts[size_t(i)].move(target-i);
        };
    }
    for (auto* b : {&addSlot,&compare,&overview,&slotMenu,&openPairs,&savePair}) addAndMakeVisible(*b);
    openPairs.setName("Saved pairs");
    openPairs.setTooltip("Open saved pairs");
    overview.setTooltip("View all snapshots");
    openPairs.onClick=[this]{ toggleList(true); };
    savePair.setComponentID("savePair");
    savePair.onClick=[this]{ saveComparison(); };
    snapshots.assign=[this](int i,char id){ showGrid(-1); assignSlot(i,id); };
    snapshots.move=[this](char id,int direction)
    {
        return perform([=](Slots& b){ return b.moveSlot(id,direction); },false,false);
    };
    snapshots.changeColor=[this](juce::String ids,Slots::Tag tag)
    {
        perform([&](Slots& b){ return b.setTag(ids,tag); },false,false);
    };
    snapshots.openActions=[this](SnapshotActions& menu,const juce::String& ids)
    {
        if (protectEdits()) return;
        auto view=audioProcessor.snapshotView();
        if (edits!=audioProcessor.getEditEpoch() || session!=audioProcessor.getRestoreEpoch())
        {
            refreshSlots();
            return;
        }
        menu.open(view,ids,edits);
    };
    snapshots.editGroup=[this](juce::String ids,Slots::Group op,unsigned revision)
    {
        return perform([&](Slots& b)
        {
            return audioProcessor.getEditEpoch()==revision && b.editGroup(ids,op);
        },false,op==Slots::Group::duplicate);
    };
    snapshots.save.onClick=[this]{ saveComparison(); };
    snapshots.recallPair=[this](auto k){ recallPair(k); };
    snapshots.pinPair=[this](auto k){ pinPair(k); };
    snapshots.replacePin=[this](auto key,int i)
    {
        perform([&](Slots& b){return pins==b.toolbar() && b.pinPair(key,i);},false);
    };
    snapshots.removePair=[this](auto k){ removePair(k); };
    snapshots.renamePair=[this](auto k)
    {
        cancelSave();
        pairRename=k;
        renaming=false;
        handleSaveClicked();
    };
    addSlot.onClick = [this]
    {
        if (perform([](Slots& bank) { return bank.duplicate(bank.active()); })
            && (!snapshots.isVisible() || snapshots.showingPairs()))
        {
            snapshots.showPairs(false);
            showSnapshots(true);
        }
    };
    compare.setButtonText(juce::String::charToString(0x2194));
    compare.setTooltip("Switch between slots 1 and 2");
    compare.onClick = [this] { chooseSlot(char(comparison[current==char(comparison[0])?1:0])); };
    slotMenu.setName("Snapshot actions");
    slotMenu.onClick = [this] { actions(slotMenu,false); };
    addChildComponent(snapshots);
    overview.onClick = [this] { toggleList(false); };
    snapshots.close.onClick = [this] { showSnapshots(false); };
    snapshots.select = [this](char id) { chooseSlot(id); };
    snapshots.more.onClick = [this] { actions(snapshots.more,false); };
    snapshots.copy.onClick = [this] { actions(snapshots.copy,true); };
    snapshots.lock.onClick = [this]
    {
        perform([](Slots& bank) { return bank.lock(bank.active(),!bank.locked(bank.active())); },false);
    };

    aboutButton.setName("Help");
    aboutButton.setTitle("Help");
    aboutButton.setTooltip("Quick Help, User Guide and Show me");
    aboutButton.onClick = [this]
    {
        showGrid(-1);
        if (!help)
        {
            help = std::make_unique<HelpOverlay>(*this);
            addChildComponent(*help);
        }
        if (help->isVisible()) help->close();
        else help->open();
    };
    addAndMakeVisible(aboutButton);

    // Enable keyboard focus for Ctrl+Z / Delete shortcuts
    setWantsKeyboardFocus(true);

    outputGainSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    outputGainSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 24);
    addAndMakeVisible(outputGainSlider);

    outputGainLabel.setText("Output", juce::dontSendNotification);
    outputGainLabel.setTooltip(outputGainSlider.getTooltip());

    outputGainLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(outputGainLabel);

    // ── APVTS attachments ─────────────────────────────────────────────────────
    auto& apvts = p.getAPVTS();

    outputGainAttachment = std::make_unique<SliderAttachment>(
        apvts, ParamIDs::OUTPUT_GAIN, outputGainSlider);
    outputGainSlider.onDragStart = outputGainSlider.onDragEnd = [&p]{ p.finishEdit(); };

    outputGainSlider.textFromValueFunction = [](double db) {
        return juce::String(std::abs(db) < .005 ? 0. : db, 2) + " dB";
    };
    outputGainSlider.updateText();

    analyzerPreAttachment = std::make_unique<ButtonAttachment>(
        apvts, ParamIDs::ANALYZER_PRE, analyzerPreButton);

    analyzerPostAttachment = std::make_unique<ButtonAttachment>(
        apvts, ParamIDs::ANALYZER_POST, analyzerPostButton);

    // ── SAT button ────────────────────────────────────────────────────────────
    satButton.setClickingTogglesState(true);
    // Two accessible targets in one visual control. Automation and bypass
    // must never open the panel or take space from another view.
    satButton.setComponentID("satPower");
    satButton.setTooltip("Turn saturation on or off. The panel stays where it is.");
    editSat.setComponentID("satControls");
    editSat.setTitle("Saturation controls");
    editSat.setTooltip("Show or hide saturation controls without changing the sound");
    editSat.onClick = [this] { showSaturation(!satPanelOpen); };
    addAndMakeVisible(editSat);
    addAndMakeVisible(satButton);

    satOnAttachment = std::make_unique<ButtonAttachment>(
        apvts, ParamIDs::Saturation::ON, satButton);
    satButton.onClick=[this]{ audioProcessor.finishEdit(); updateSatStatus(); };
    analyzerPreButton.onClick = analyzerPostButton.onClick = [&p]{ p.finishEdit(); };
    updateSatStatus();

    // ── Sync band selection between graph and control panel ───────────────────
    // Whenever the user clicks a node or creates a band on the graph, the
    // bottom control panel immediately shows that band's parameters.
    eqGraph.onActiveBandChanged = [this](int bandIdx)
    {
        controlPanel.setSelectedBand(bandIdx);
    };

    controlPanel.onKnobGesture=[this](int band,bool q)
    {
        if(band<0) eqGraph.clearReference();
        else eqGraph.beginReference(band,q);
    };
    controlPanel.onBandChosen = [this](int i) { eqGraph.setActiveBand(i); };
    controlPanel.onBandTools = [this](int i) { eqGraph.toggleTools(i); };
    syncAfterLoad();

    presetManager = std::make_unique<PresetManager>(p.getAPVTS(), p.getDefaultAPVTSState());

    zoomButton.setComponentID("zoom");
    zoomButton.setName("UI zoom and window size");
    zoomButton.onClick = [this] { showViewMenu(); };
    addAndMakeVisible(zoomButton);

    presetCombo.onClick = [this] { showPresets(); };
    addAndMakeVisible(presetCombo);
    saveButton.onClick = [this] { if (!presetNameEditor) renaming = false; handleSaveClicked(); };
    addAndMakeVisible(saveButton);
    presetCombo.setComponentID("preset");
    addSlot.setComponentID("duplicate");
    compare.setComponentID("compare");
    initPatchButton.onClick = [this] { resetSlot(); };
    addAndMakeVisible(initPatchButton);
    session = p.getRestoreEpoch();
    addChildComponent(outputNotice);
    addChildComponent(recoveryPrompt);
    recoveryPrompt.attempted=[this]{ protectEdits(); };
    recoveryPrompt.allow=[this](unsigned epoch)
    {
        audioProcessor.allowRecoveryEdits(epoch);
        refreshSlots();
        syncAfterLoad();
    };
    recoveryPrompt.coversEdit=[this](juce::Point<int> point)
    {
        // Shield attached parameters before a mouse gesture reaches the host.
        // Leave the guide, panel navigation and the emergency controls usable.
        if (help && help->isVisible()) return false;
        auto over=[point](const juce::Component& c){ return c.isVisible() && c.getBounds().contains(point); };
        if (over(outputNotice) || over(grid) || over(editSat) || over(osButton)
            || over(gainLimitButton) || over(initPatchButton)) return false;
        return over(eqGraph) || over(controlPanel) || over(analyzerPreButton)
            || over(analyzerPostButton) || (satPanel && over(*satPanel));
    };
    outputGainLabel.setComponentID("outputStatus");
    lastWarning=p.getEQProcessor().outputProtection().warnings();
    refreshSlots();

    // ── Window setup ─────────────────────────────────────────────────────────
    setResizable(true, true);
    setResizeLimits(View::minW, View::minH, View::maxW, View::maxH);
    applyView(p.editorView, 1.f);
    enableTips(p.hoverTips);
    applySkin();
    updateOutputStatus();
}

//==============================================================================
SuzEQAudioProcessorEditor::~SuzEQAudioProcessorEditor()
{
    stopTimer();
    audioProcessor.editorView = currentView();
    copyDialog.reset();
    tips.reset();
    help.reset();

    // Detach APVTS attachments before destroying components
    satOnAttachment.reset();
    satPanel.reset();
    outputGainAttachment.reset();
    analyzerPreAttachment.reset();
    analyzerPostAttachment.reset();

    // Tear down inline name editor if it was open
    if (presetNameEditor)
        removeChildComponent(presetNameEditor.get());
    presetNameEditor.reset();
    library.reset();
    presetManager.reset();

    setLookAndFeel(nullptr);
}

//==============================================================================
View SuzEQAudioProcessorEditor::currentView() const
{
    return {getWidth(), getHeight(), zoom};
}

void SuzEQAudioProcessorEditor::setScaleFactor(float scale)
{
    if (scale <= 0 || scale > 16) return;
    hostScale = scale;
    eqGraph.finishDrag();
    AudioProcessorEditor::setScaleFactor(currentView().scale(hostScale));
}

void SuzEQAudioProcessorEditor::applyView(View view, float host)
{
    zoom = view.percent;
    zoomButton.setButtonText(juce::String(zoom) + "% " + juce::String::charToString(0x25be));
    zoomButton.setTooltip("UI zoom, window size and Fit to screen");
    setScaleFactor(host);
    setSize(view.width, view.height);
}

juce::Point<int> SuzEQAudioProcessorEditor::availableArea() const
{
    // rcWork already excludes taskbars. Measure the host frame only for a
    // floating window, never subtract a whole docked DAW workspace.
   #if JUCE_WINDOWS
    if (auto* peer = getPeer(); peer && audioProcessor.wrapperType == juce::AudioProcessor::wrapperType_VST3)
    {
        auto hwnd = static_cast<HWND>(peer->getNativeHandle());
        MONITORINFO info {};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info))
        {
            const auto& work = info.rcWork;
            int marginX = juce::roundToInt(16 * hostScale);
            int marginY = juce::roundToInt(88 * hostScale);
            RECT frame {}, child {};
            if (GetWindowRect(GetAncestor(hwnd, GA_ROOT), &frame) && GetWindowRect(hwnd, &child))
            {
                const int dx = (frame.right-frame.left) - (child.right-child.left);
                const int dy = (frame.bottom-frame.top) - (child.bottom-child.top);
                if (dx >= 0 && dx <= 100*hostScale && dy > 0 && dy <= 250*hostScale)
                {
                    marginX = dx + 2;
                    marginY = dy + 2;
                }
            }
            return { int(work.right-work.left)-marginX, int(work.bottom-work.top)-marginY };
        }
    }
   #endif
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    if (auto* screen = displays.getDisplayForRect(getScreenBounds()))
        return {screen->userArea.getWidth()-16, screen->userArea.getHeight()-88};
    return currentView().pixels(hostScale);
}

void SuzEQAudioProcessorEditor::AboutShortcut::paintButton(juce::Graphics& g, bool hover, bool down)
{
    const auto& p = SuzEQLookAndFeel::of(*this);
    const auto ink = p.readable(down || hover ? p.ink : p.accent, p.panel);
    g.setColour(ink);
    for (float x : { 7.f, 20.f })
    {
        g.drawEllipse(x, 5.f, 13.f, 13.f, 2.f);
        g.fillEllipse(x+5.f, 10.f, 3.f, 3.f);
    }
    g.drawLine(6.f,22.f,34.f,22.f,2.f);
    g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    g.drawFittedText(getButtonText(), 2,24,36,15,juce::Justification::centred,1,.9f);
    if (hasKeyboardFocus(false))
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.f),4.f,2.f);
}

void SuzEQAudioProcessorEditor::showSkins()
{
    choices.begin(skinMenu,"Skins     /     This instance",610,[this](int id)
    {
        skinMenu.setSelectedId(id,juce::sendNotificationSync);
    });
    for(int i=0;i<SuzEQLookAndFeel::Count;++i)
    {
        auto& row=choices.add(i+1,skinMenu.getItemText(i),true,i==skinMenu.getSelectedItemIndex(),{},3,i%3,139);
        row.card=true;
        row.icon=[i](auto& g,auto r){ SuzEQ::paintSkin(g,r,i); };
    }
    choices.show(skinMenu.getSelectedItemIndex());
}

void SuzEQAudioProcessorEditor::showFilterChoices(juce::Component& anchor,int band,bool slope)
{
    if (locked || protectEdits() || session!=audioProcessor.getRestoreEpoch()) return;
    auto read=[&](const char* suffix)
    {
        return int(audioProcessor.getAPVTS().getRawParameterValue(ParamIDs::bandParam(band,suffix))->load());
    };
    const int type=read("type"),selected=slope?read("slope"):type;
    if (slope && type!=1 && type!=2) return;
    const auto rev=audioProcessor.getEditEpoch();
    auto title=juce::String(slope?"Slope":"Filter type")+"     /     Band "+juce::String(band+1);
    choices.begin(anchor,title,358,[this,band,slope,epoch=session,rev,type](int id)
    {
        if (locked || audioProcessor.editsProtected() || session!=epoch || epoch!=audioProcessor.getRestoreEpoch()
            || rev!=audioProcessor.getEditEpoch() || band!=controlPanel.getSelectedBand()
            || type!=int(audioProcessor.getAPVTS().getRawParameterValue(ParamIDs::bandParam(band,"type"))->load())) return;
        if (slope) controlPanel.setParam(ParamIDs::bandParam(band,"slope"),float(id));
        else if (id==8) eqGraph.bandNodeEnabled(band,false);
        else eqGraph.bandNodeTypeChanged(band,id);
    });
    static constexpr const char* names[]={"Bell","Low Cut","High Cut","Low Shelf","High Shelf","Notch","Band Pass","Tilt Shelf"};
    for (int i=0;i<8;++i)
    {
        auto& row=choices.add(i,slope?controlPanel.slopeCombo.getItemText(i):juce::String(names[i]),true,i==selected,{},2,i%2,42);
        row.icon=[this,slope,type,i](auto& g,auto r){ SuzEQ::paintFilter(g,r,slope?type:i,slope?i:1,laf.colours().accent); };
    }
    if (!slope) choices.add(8,"Disable band");
    choices.show(selected);
}

void SuzEQAudioProcessorEditor::enableTips(bool enabled)
{
    hideFocusHelp();
    audioProcessor.hoverTips = enabled;
    tips.reset();
    if (!enabled) return;
    tips = std::make_unique<juce::TooltipWindow>(this,650);
    tips->setInterceptsMouseClicks(false,false);
    tips->setOpaque(false);
}

void SuzEQAudioProcessorEditor::showSettings()
{
    choices.begin(settings,"Settings",348,[this,epoch=session](int id)
    {
        if (epoch!=audioProcessor.getRestoreEpoch()) return;
        if (id==306) showViewMenu();
        else chooseSetting(id);
    });
    choices.add(301,"Hover tips",true,audioProcessor.hoverTips,"Show help when pointing or using the keyboard.").toggle=true;
    choices.add(304,"Band detail",true,audioProcessor.bandDetail,"Inspect the curve around the selected band.").toggle=true;
    choices.add(305,"Use exact SAT timing",!audioProcessor.editsProtected(),audioProcessor.exactSatTiming(),
                "Follow timed Before / After EQ automation.").toggle=true;
    choices.add(306,"Window & zoom     /     "+juce::String(zoom)+"%");
    choices.add(302,"User Guide");
    choices.add(303,"About SuzEQ  " SUZEQ_DISPLAY_VERSION);
    choices.show();
}

void SuzEQAudioProcessorEditor::chooseSetting(int id)
{
    if (id==301) enableTips(!audioProcessor.hoverTips);
    else if (id==305)
        audioProcessor.setExactSatTiming(!audioProcessor.exactSatTiming(),audioProcessor.getRestoreEpoch());
    else if (id==304)
    {
        audioProcessor.bandDetail=!audioProcessor.bandDetail;
        eqGraph.setBandDetail(audioProcessor.bandDetail);
    }
    else if (id==302 || id==303)
    {
        if (!help || !help->isVisible()) aboutButton.onClick();
        help->showArticle(id==303 ? "about" : "compare");
    }
    else chooseView(id,availableArea());
}

void SuzEQAudioProcessorEditor::showViewMenu()
{
    const auto area=availableArea();
    const auto now=currentView();
    auto label=[this](View v)
    {
        auto px=v.pixels(hostScale);
        return juce::String(px.x)+" x "+juce::String(px.y)+" px";
    };
    choices.begin(zoomButton,"Window & zoom     /     "+label(now),356,
        [this](int id){ chooseView(id,availableArea()); if (declined) showViewMenu(); });
    if (declined) choices.add(0,"Host declined the resize",false);
    choices.add(0,"UI zoom     /     "+juce::String(zoom)+"%",false);
    int index=0;
    for (auto percent:percentages)
    {
        auto v=now;
        v.percent=percent;
        bool fits=v.fits(area,hostScale);
        auto& row=choices.add(percent,juce::String(percent)+"%",fits,percent==zoom,{},3,index++%3);
        row.centred=true;
        row.setTooltip(label(v)+(fits?"":"   Too large for this screen"));
    }
    choices.add(0,"Window size at this zoom",false);
    for (int i=0;i<int(std::size(sizes));++i)
    {
        auto v=sizes[i];
        v.percent=zoom;
        choices.add(sizeId+i,label(v),v.fits(area,hostScale),v==now,{},2,i%2).centred=true;
    }
    auto fit=now.fitted(area,hostScale);
    choices.add(fitId,"Fit to screen",fit!=now && fit.fits(area,hostScale),false,{},2).centred=true;
    choices.add(resetId,"Reset view",true,false,{},2,1).centred=true;
    if (beforeFit) choices.add(restoreId,"Restore previous view     /     "+label(*beforeFit),beforeFit->fits(area,hostScale));
    choices.show();
}

void SuzEQAudioProcessorEditor::chooseView(int id, juce::Point<int> area)
{
    const auto now = currentView();
    auto next = now;
    if (id == resetId) next = View{}.fitted(area,hostScale);
    else if (id == fitId) next = now.fitted(area,hostScale);
    else if (id == restoreId && beforeFit) next = *beforeFit;
    else if (id >= sizeId && id < sizeId + int(std::size(sizes)))
    {
        next = sizes[id-sizeId];
        next.percent = zoom;
    }
    else if (std::find(std::begin(percentages),std::end(percentages),id) != std::end(percentages))
        next.percent = id;
    else return;
    if (!next.fits(area,hostScale)) return;
    declined = false;
    if (next != now)
    {
        if (auto* frame = dynamic_cast<SuzEQ::ViewFrame*>(getParentComponent()))
        {
            if (!frame->requestView(next)) { declined = true; return; }
        }
        else applyView(next,hostScale);
        if (id == fitId && !beforeFit) beforeFit = now;
    }
    if (id == resetId || id == restoreId) beforeFit.reset();
}

void SuzEQAudioProcessorEditor::applySkin()
{
    const int id = skinMenu.getSelectedId()-1;
    if (id < 0 || id >= SuzEQLookAndFeel::Count) return;
    audioProcessor.editorSkin = id;
    laf.apply(static_cast<SuzEQLookAndFeel::Skin>(id));
    const auto& p = laf.colours();
    const bool classic = laf.currentSkin() == SuzEQLookAndFeel::Classic;
    for (auto& b : shortcuts)
        b.setColour(juce::TextButton::buttonOnColourId, classic ? p.pre : p.accent);
    savePair.setColour(juce::TextButton::buttonOnColourId,classic ? p.pre : p.accent);
    openPairs.setColour(juce::TextButton::textColourOffId,classic ? p.pre : p.ink);
    outputGainLabel.setColour(juce::Label::textColourId,p.muted);
    sendLookAndFeelChange();
}

void SuzEQAudioProcessorEditor::showMatch(bool open)
{
    if (open==match.isVisible()) return;
    if (open)
    {
        showGrid(-1);
        if (snapshots.isVisible()) showSnapshots(false);
        showChanges(false);
        if (satPanelOpen) showSaturation(false);
        if (satPanel) satPanel->setVisible(false);
    }
    match.setVisible(open);
    matchButton.setToggleState(open,juce::dontSendNotification);
    resized();
    repaint();
}

void SuzEQAudioProcessorEditor::showChanges(bool open)
{
    if (open==changes.isVisible()) return;
    if (open) showMatch(false);
    if (open)
    {
        showGrid(-1);
        if (snapshots.isVisible()) showSnapshots(false);
        if (satPanelOpen) showSaturation(false);
        if (satPanel) satPanel->setVisible(false);
    }
    changes.setVisible(open);
    changesButton.setToggleState(open,juce::dontSendNotification);
    resized();
    repaint();
}

void SuzEQAudioProcessorEditor::showSaturation(bool open)
{
    if (open == satPanelOpen || getWidth() == 0) return;
    showGrid(-1);
    if (open && snapshots.isVisible()) showSnapshots(false);
    if (open) showChanges(false);
    if (open) showMatch(false);
    satPanelOpen = open;
    repaint();
    editSat.setToggleState(open,juce::dontSendNotification);
    if (open)
    {
        if (!satPanel)
        {
            satPanel = std::make_unique<SaturationPanel>(audioProcessor);
            addChildComponent(*satPanel);
            // The slider value labels were created before the panel inherited this editor's skin.
            satPanel->sendLookAndFeelChange();
            satPanel->setEnabled(!locked && !audioProcessor.editsProtected());
        }
        resized();
        satPanel->startShow();
        if (help && help->isVisible()) help->toFront(false);
    }
    else
    {
        satPanel->startHide();
        resized();
    }
}

void SuzEQAudioProcessorEditor::paint(juce::Graphics& g)
{
    const auto& p = laf.colours();
    g.fillAll(p.panel);
    g.setColour(p.graph);
    g.fillRoundedRectangle(eqGraph.getBounds().expanded(0,1).toFloat(),5.f);
    g.fillRoundedRectangle(10.f,float(HEADER_HEIGHT-1),float(getWidth()-20),float(COMPARE_HEIGHT+1),5.f);
    g.setColour(p.axis);
    g.setFont(juce::Font(juce::FontOptions(12.f)).boldened());
    const bool recovered=audioProcessor.recoveredSnapshots();
    if (recovered) g.setColour(p.graph.getPerceivedBrightness()>.55f ? juce::Colour(0xff823800)
                                                                   : juce::Colour(0xffffc476));
    if (recovered && audioProcessor.editsProtected())
        g.drawText("Recovered",16,HEADER_HEIGHT,115,COMPARE_HEIGHT,juce::Justification::centredLeft);
    g.setColour(p.axis);
    if (matchButton.getX()>=616)
        g.drawFittedText("ANALYZER",matchButton.getX()-63,HEADER_HEIGHT,59,COMPARE_HEIGHT,
                     juce::Justification::centredRight,1);
}

void SuzEQAudioProcessorEditor::endPinDrag()
{
    if (dragSource<0) return;
    shortcuts[size_t(dragSource)].cancelled=true;
    dragSource=dropTarget=-1;
    repaint(0,0,getWidth(),HEADER_HEIGHT);
}

void SuzEQAudioProcessorEditor::hideFocusHelp()
{
    if (!focusBox.isEmpty()) repaint(focusBox);
    focusBox={};
    focusText.clear();
}

void SuzEQAudioProcessorEditor::updateFocusHelp()
{
    auto* target=juce::Component::getCurrentlyFocusedComponent();
    if (target && (!isParentOf(target) || (help && help->isVisible()) ||
                   dynamic_cast<juce::TextEditor*>(target))) target=nullptr;
    const bool changed=target!=tipTarget.getComponent();
    if (!target || (!changed && focusBox.isEmpty()))
    {
        tipTarget=target;
        if (!focusBox.isEmpty()) hideFocusHelp();
        return;
    }
    const auto mouse=juce::Desktop::getMousePosition();
    tipTarget=target;
    if ((!changed && mouse!=tipMouse) || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        return hideFocusHelp();
    tipMouse=mouse;
    juce::String text;
    for (auto* c=target;c && c!=this && text.isEmpty();c=c->getParentComponent())
        if (auto* tc=dynamic_cast<juce::TooltipClient*>(c)) text=tc->getTooltip();
    if (text.isEmpty()) return hideFocusHelp();
    if (!changed && text==focusText) return;
    hideFocusHelp();
    focusText=text;
    auto r=getLocalArea(target,target->getLocalBounds());
    focusBox=laf.getTooltipBounds(text,r.getCentre(),getLocalBounds());
    focusBox.setY(r.getY()>focusBox.getHeight()+6 ? r.getY()-focusBox.getHeight()-4 : r.getBottom()+4);
    focusBox=focusBox.constrainedWithin(getLocalBounds().reduced(3));
    repaint(focusBox);
}

void SuzEQAudioProcessorEditor::paintOverChildren(juce::Graphics& g)
{
    if (!focusBox.isEmpty() && !(help && help->isVisible()) && !outputNotice.isVisible()
        && !recoveryPrompt.showing() && tips && !tips->isVisible())
    {
        juce::Graphics::ScopedSaveState save(g);
        g.setOrigin(focusBox.getPosition());
        laf.drawTooltip(g,focusText,focusBox.getWidth(),focusBox.getHeight());
    }
    if (dragSource<0) return;
    const auto& p=laf.colours();
    g.setFont(juce::FontOptions(13.f,juce::Font::bold));
    for (int i=0;i<3;++i)
    {
        const bool target=i==dropTarget;
        if (i==dragSource || (!target && pins[size_t(i)].isNotEmpty())) continue;
        auto bounds=shortcuts[size_t(i)].getBounds().toFloat();
        const auto edge=target ? (p.id==SuzEQLookAndFeel::Classic?p.pre:p.accent) : p.muted;
        g.setColour(p.panel);
        g.fillRect(bounds);
        bounds.reduce(.8f,.8f);
        g.setColour(edge.withAlpha(target?.17f:.05f));
        g.fillRoundedRectangle(bounds,4.f);
        g.setColour(edge);
        g.drawRoundedRectangle(bounds,4.f,1.f);
        if (target && (p.id==SuzEQLookAndFeel::Walnut || p.id==SuzEQLookAndFeel::Tape))
            g.setColour(p.ink);
        g.drawText(target?juce::String("Drop"):"Slot "+juce::String(i+1),bounds,juce::Justification::centred);
    }
}

void SuzEQAudioProcessorEditor::resized()
{
    if (!focusBox.isEmpty()) { hideFocusHelp(); tipTarget=nullptr; }
    endPinDrag();
    const int w = getWidth(), h = getHeight();
    choices.setBounds(getLocalBounds());
    if (library) library->setBounds(10,73,w-20,h-171);
    undoButton.setBounds(10,45,59,26);
    redoButton.setBounds(72,45,59,26);
    historyButton.setBounds(135,45,26,26);
    aboutShortcut.setBounds(5,1,40,41);
    skinMenu.setBounds(45,1,95,41);
    settings.setBounds(144,7,29,29);
    zoomButton.setBounds(179,7,56,29);
    const int end=w-151;
    const int pairStart=juce::jmax(528,end-261);
    presetCombo.setBounds(241,7,pairStart-447,29);
    if (presetNameEditor) presetNameEditor->setBounds(presetCombo.getBounds());
    saveButton.setBounds(pairStart-200,7,84,29);
    addSlot.setBounds(pairStart-110,7,104,29);
    openPairs.setBounds(pairStart,7,end-pairStart-(hasPins()?184:0),29);
    for (int i=0;i<3;++i) shortcuts[size_t(i)].setBounds(end-178+i*61,7,56,29);
    for (int i=0;i<2;++i)
    {
        const int x=167+i*148;
        letters[size_t(i)].setBounds(x,HEADER_HEIGHT+2,77,26);
        pick[size_t(i)].setBounds(x+79,HEADER_HEIGHT+2,29,26);
    }
    compare.setBounds(279,HEADER_HEIGHT+2,32,26);
    overview.setBounds(w-145,7,94,29);
    aboutButton.setBounds(w-44,7,32,29);

    const int panelY = h-CONTROL_PANEL_HEIGHT;
    const int right = w-10-(snapshots.isVisible() || changes.isVisible() || match.isVisible() ? 292 : satPanelOpen ? 227 : 0);
    const int graphY=HEADER_HEIGHT+COMPARE_HEIGHT;
    savePair.setBounds(433,HEADER_HEIGHT+2,78,26);
    slotMenu.setBounds(savePair.getRight()+5,HEADER_HEIGHT+2,32,26);
    updatePairLabel();
    if (snapshots.isVisible()) snapshots.setBounds(w-294,graphY,284,panelY-graphY);
    if (changes.isVisible()) changes.setBounds(w-294,graphY,284,panelY-graphY);
    if (match.isVisible()) match.setBounds(w-294,graphY,284,panelY-graphY);
    grid.setBounds(12,HEADER_HEIGHT+COMPARE_HEIGHT,juce::jmin(610,right-14),
                   juce::jmin(36+37*((slotCount+3)/4),panelY-HEADER_HEIGHT-COMPARE_HEIGHT-2));
    changesButton.setBounds(w-91,HEADER_HEIGHT+2,78,26);
    analyzerPostButton.setBounds(w-178,HEADER_HEIGHT+2,79,26);
    analyzerPreButton.setBounds(w-235,HEADER_HEIGHT+2,53,26);
    freezeButton.setBounds(w-297,HEADER_HEIGHT+2,58,26);
    const int width=w>=948 ? 91 : 57;
    matchButton.setButtonText(w>=948 ? "Match level" : "Match");
    matchButton.setBounds(w-302-width,HEADER_HEIGHT+2,width,26);
    eqGraph.setBounds(10,HEADER_HEIGHT+COMPARE_HEIGHT,right-10,panelY-HEADER_HEIGHT-COMPARE_HEIGHT);
    if (satPanel && !satPanelOpen && !getLocalBounds().contains(satPanel->getBounds()))
        satPanel->setVisible(false);
    if (satPanel && satPanelOpen)
    {
        satPanel->targetBounds = {w-229,graphY,219,panelY-graphY};
        satPanel->setBounds(satPanel->targetBounds);
    }

    controlPanel.setBounds(0,panelY,w,CONTROL_PANEL_HEIGHT);
    osPanel.setBounds(getLocalBounds());
    osButton.setBounds(w-272,panelY+3,119,25);
    gainLimitButton.setBounds(w-148,panelY+3,57,25);
    initPatchButton.setBounds(w-86,panelY+3,75,25);
    const int cy = panelY + (CONTROL_PANEL_HEIGHT+32)/2;
    const int satX=w-BandControlPanel::rightReserve+1;
    const int satTop=cy-BandControlPanel::topOffset;
    editSat.setBounds(satX,satTop,92,BandControlPanel::rowHeight);
    satButton.setBounds(satX,satTop+BandControlPanel::rowPitch,92,BandControlPanel::rowHeight);
    // Leave the entire 18 px resize handle outside the slider at every scale.
    outputGainLabel.setBounds(w-110,cy-33,92,15);
    outputGainSlider.setBounds(w-110,cy-18,92,45);
    outputNotice.setGraphArea(eqGraph.getBounds());
    recoveryPrompt.setBounds(getLocalBounds());
    if (help) help->setBounds(getLocalBounds());
}

void SuzEQAudioProcessorEditor::syncAfterLoad()
{
    eqGraph.hideTools();
    eqGraph.clearReference();
    updateSatStatus();
    updateOSButton(audioProcessor.getOversamplingOrder());
    auto& state = audioProcessor.getAPVTS();
    const bool limit = int(state.state.getProperty("gainLimit18", 1)) != 0;
    if (limit != narrowScale)
    {
        narrowScale = limit;
        updateGainLimitButton();
    }
    int selected = 11;
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
        if (state.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED))->load() >= .5f)
        {
            selected = i;
            break;
        }
    eqGraph.setActiveBand(selected);
}

void SuzEQAudioProcessorEditor::updateOutputStatus()
{
    outputNotice.update();
    const auto& protection=audioProcessor.getEQProcessor().outputProtection();
    const auto count=protection.warnings();
    const auto now=juce::Time::getMillisecondCounterHiRes();
    if (count!=lastWarning) showWarningUntil=now+2000;
    lastWarning=count;
    const bool muted=protection.status().muted();
    const bool warn=now<showWarningUntil && !muted;
    const auto& colours=laf.colours();
    const auto amber=colours.panel.getPerceivedBrightness()>.55f ? juce::Colour(0xff823800)
                                                                 : juce::Colour(0xffffc476);
    const auto colour=(warn || muted) ? amber : colours.muted;
    if (outputGainLabel.findColour(juce::Label::textColourId)!=colour)
        outputGainLabel.setColour(juce::Label::textColourId,colour);
    outputGainLabel.setText(muted ? "MUTED" : warn ? "OUT > 0 dB" : "Output",juce::dontSendNotification);
}

void SuzEQAudioProcessorEditor::timerCallback()
{
    updateOutputStatus();
    if (library && library->isVisible() && (audioProcessor.getEditEpoch()!=edits ||
        !library->matches(audioProcessor.getEQProcessor().getDisplayRate(),1<<audioProcessor.getOversamplingOrder())))
        closePresets();
    updateSatStatus();
    if (tips) updateFocusHelp();
    if (session != audioProcessor.getRestoreEpoch())
    {
        cancelSave();
        refreshSlots();
        syncAfterLoad();
    }
    else if (edits != audioProcessor.getEditEpoch()) refreshSlots(false);
    updateOSButton(audioProcessor.getOversamplingOrder());
    osPanel.refresh();
    refreshHistory();
    if (help && help->isVisible()) help->refreshContext();
}

//==============================================================================
bool SuzEQAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    if (choices.isVisible()) return choices.keyPressed(key);
    if (library && library->isVisible()) return library->keyPressed(key);
    if (osPanel.isVisible()) return osPanel.keyPressed(key);
    if (recoveryPrompt.showing()) return recoveryPrompt.keyPressed(key);
    if ((help && help->isVisible()) || presetNameEditor
        || dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()))
        return false;
    if (choosing>=0)
    {
        if (key==juce::KeyPress::escapeKey) { showGrid(-1); return true; }
        if (key.getModifiers().isAnyModifierKeyDown()) return false;
        const auto code=key.getKeyCode();
        if (code=='1' || code=='2') { showGrid(code-'1'); return true; }
        if (code>='A' && code<='Z') { assignSlot(choosing,char(code)); return true; }
        return false;
    }
    if (key==juce::KeyPress::escapeKey)
    {
        if (eqGraph.hideTools()) return true;
        if (!focusBox.isEmpty() || (tips && tips->isVisible()))
        {
            hideFocusHelp();
            if (tips) tips->hideTip();
            return true;
        }
        if (changes.isVisible()) { showChanges(false); return true; }
        if (match.isVisible()) { showMatch(false); return true; }
    }
    const int ctrl=juce::ModifierKeys::commandModifier;
    const bool back=key==juce::KeyPress('z',ctrl,0);
    if (back || key==juce::KeyPress('y',ctrl,0) || key==juce::KeyPress('z',ctrl|juce::ModifierKeys::shiftModifier,0))
    {
        audioProcessor.finishEdit();
        const auto h=audioProcessor.editHistory();
        navigate(h.position+(back?-1:1),h.version);
        return true; // Keep an empty local shortcut out of the host's undo stack.
    }

    // Delete / Backspace — disable the currently selected band
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        if (snapshots.isManaging() && snapshots.hasKeyboardFocus(true)) return true;
        if (protectEdits() || locked) return true;
        const int band = eqGraph.getActiveBand();
        if (band >= 0) eqGraph.bandNodeEnabled(band, false);
        return true;
    }

    return false;
}

//==============================================================================
void SuzEQAudioProcessorEditor::updateOSButton(int order)
{
    static constexpr const char* labels[] = { "1x", "2x", "4x", "8x", "16x" };
    const bool linear=audioProcessor.usesLinearPhase();
    const int display=order+(linear?8:0);
    auto& eq=audioProcessor.getEQProcessor();
    const double rate=eq.getSpectrumAnalyzer().getSampleRate();
    if (displayedOS==display && displayedRate==rate) return;
    displayedOS=display;
    displayedRate=rate;
    osButton.setButtonText(labels[juce::jlimit(0, 4, order)]);
    osButton.setToggleState(order!=0,juce::dontSendNotification);
    const auto phase=juce::String(linear?"Linear Phase":"Low Latency");
    const auto title="Oversampling "+osButton.getButtonText()+" / "+phase+(order?"":" saved, inactive");
    osButton.setTitle(title);
    auto info=juce::String(order?"Higher rates can soften harsh SAT tones and use more CPU.":
                                "1x uses the least CPU. Try 2x for strong saturation.")+
        "\n"+title+"\n"+OversamplingPanel::delayText(eq,order,linear,rate)+
        "\nShared by all snapshots. Stop playback to change.";
    osButton.setTooltip(info);
    osButton.setDescription(info);
}

void SuzEQAudioProcessorEditor::updateSatStatus()
{
    auto get=[this](auto id){return audioProcessor.getAPVTS().getRawParameterValue(id)->load();};
    const std::array<float,5> now{get("sat_on"),get("sat_pos"),get("sat_mix"),get("sat_drive"),get("sat_out")};
    if (satPanelOpen && satPanel && now[0]!=satDisplay[0]) satPanel->repaint(8,31,203,58);
    if (now==satDisplay) return;
    satDisplay=now;
    const bool on=now[0]>=.5f,dry=now[2]<=0;
    const juce::String order=now[1]>=.5f?"Before EQ":"After EQ";
    const auto mix=now[2]>0 && now[2]<.005f?juce::String("<1%"):juce::String(juce::roundToInt(now[2]*100))+"%";
    const juce::String position=now[1]>=.5f ? "Pre " : "Post ";
    satButton.getProperties().set("blend",position+(dry?juce::String("Dry"):mix));
    satButton.repaint();
    const auto state=juce::String(on?"ON":"OFF")+" / "+order+" / Mix "+mix;
    const auto info=juce::String(!on?"Saturation is off. Turn it on to round peaks and add harmonics.":
        dry?"Saturation is on but dry. Raise Mix to hear it. EQ and oversampling can still affect the sound.":
            "Saturation rounds peaks and adds harmonics. Raise Drive for more colour.")+
        "\n"+state+"\nDrive "+juce::String(now[3],1)+" dB / Wet level "+juce::String(now[4],1)+" dB";
    satButton.setTooltip(info+"\nSwitch the effect on or off.");
    editSat.setTooltip(info+"\nOpen or close controls without changing the sound.");
    satButton.setDescription(satButton.getTooltip());
    editSat.setDescription(editSat.getTooltip());
}

//==============================================================================
void SuzEQAudioProcessorEditor::updateGainLimitButton()
{
    const float limit = narrowScale ? 12.0f : 30.0f;

    gainLimitButton.setButtonText(juce::String::charToString(0xb1)+(narrowScale ? "12 dB" : "30 dB"));
    eqGraph.setNarrowScale(narrowScale);
    eqGraph.setGainLimit(limit);
    controlPanel.setGainLimit(limit);
}

//==============================================================================
namespace
{
juce::String letter(char id) { return juce::String::charToString(id); }

juce::String displayName(char id, const juce::String& name)
{
    return name=="Snapshot "+letter(id) ? name : letter(id)+"   "+name;
}

juce::String pairText(const juce::String& key)
{
    return key.substring(0,1)+" "+juce::String::charToString(0x2194)+" "+key.substring(1);
}
}

void SuzEQAudioProcessorEditor::Grid::paint(juce::Graphics& g)
{
    const auto& p=SuzEQLookAndFeel::of(*this);
    g.setColour(p.surface);
    g.fillRoundedRectangle(getLocalBounds().toFloat(),6);
    g.setColour(p.edge);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),6,1);
    g.setColour(p.ink);
    g.setFont(juce::FontOptions(13.f,juce::Font::bold));
    g.drawText(prompt,12,0,getWidth()-60,32,juce::Justification::centredLeft);
}

void SuzEQAudioProcessorEditor::Grid::resized()
{
    close.setBounds(getWidth()-36,4,28,24);
    int rows=0;
    for (const auto& b:buttons) if (b.isVisible()) ++rows;
    const int cols = (getHeight()-34) < 26*((rows+3)/4) ? 6 : 4;
    const int w=(getWidth()-12)/cols;
    const int h=juce::jmin(37,(getHeight()-34)/juce::jmax(1,(rows+cols-1)/cols));
    for (int i=0;i<26;++i)
        buttons[size_t(i)].setBounds(7+i%cols*w,32+i/cols*h,w-4,h-2);
}

void SuzEQAudioProcessorEditor::showGrid(int index)
{
    choosing=index;
    grid.setVisible(index>=0);
    for (int i=0;i<2;++i) pick[size_t(i)].setToggleState(index==i,juce::dontSendNotification);
    if (index<0) return;
    grid.toFront(false);
    refreshSlots(false);
    if (grid.isShowing()) grid.grabKeyboardFocus();
}

void SuzEQAudioProcessorEditor::assignSlot(int index,char id)
{
    if (index<0 || index>1 || char(comparison[1-index])==id) return;
    perform([=](Slots& b){return b.assign(index,id);});
}

void SuzEQAudioProcessorEditor::toggleList(bool pairs)
{
    const bool close=snapshots.isVisible() && snapshots.showingPairs()==pairs;
    if (!close) snapshots.showPairs(pairs);
    showSnapshots(!close);
}

void SuzEQAudioProcessorEditor::showPairs()
{
    snapshots.showPairs(true);
    showSnapshots(true);
}

void SuzEQAudioProcessorEditor::recallPair(juce::String key)
{
    showGrid(-1);
    perform([&](Slots& b){return b.recallPair(key);});
}

void SuzEQAudioProcessorEditor::saveComparison()
{
    if (protectEdits()) return;
    if (audioProcessor.snapshotView().saved(comparison))
    {
        removePair(comparison);
        return;
    }
    perform([](Slots& b){return b.savePair();},false);
    showPairs();
}

void SuzEQAudioProcessorEditor::removePair(juce::String key)
{
    if (protectEdits()) return;
    choices.begin(savePair,"Remove saved pair?",322,[this,key,epoch=session,revision=edits](int result)
    {
        if (result==1 && epoch==audioProcessor.getRestoreEpoch())
            perform([&](Slots& b){return revision==audioProcessor.getEditEpoch() && b.removePair(key);},false);
    });
    choices.add(0,"Cancel");
    choices.add(1,"Remove pair "+pairText(key),true,false,"Keep both snapshots. Remove its shortcut.");
    choices.show();
}

void SuzEQAudioProcessorEditor::pinPair(juce::String key)
{
    if (protectEdits()) return;
    for (int i=0;i<3;++i)
        if (pins[size_t(i)]==key)
        {
            perform([i](Slots& b){return b.pinPair({},i);},false);
            return;
        }
    for (int i=0;i<3;++i)
        if (pins[size_t(i)].isEmpty())
        {
            perform([&](Slots& b){return b.pinPair(key,i);},false);
            return;
        }
    snapshots.chooseReplacement(key,pins);
}

void SuzEQAudioProcessorEditor::updatePairLabel()
{
    const bool saved=savePair.getToggleState();
    auto label=juce::String::charToString(saved?0x2605:0x2606);
    label+=saved?" Saved":" Save pair";
    savePair.setButtonText(label);
}

void SuzEQAudioProcessorEditor::refreshSlots(bool reveal)
{
    eqGraph.hideSlotPreview();
    const auto epoch = audioProcessor.getRestoreEpoch();
    const auto changed = audioProcessor.getEditEpoch();
    auto view = audioProcessor.snapshotView();
    if (epoch != audioProcessor.getRestoreEpoch()) return;
    refreshHistory();
    if (changed!=edits && library && library->isVisible()) closePresets();
    if (session != epoch) { closePresets(); choices.setVisible(false); changes.clear(); showMatch(false); endPinDrag(); showGrid(-1); snapshots.cancelReplacement(); snapshots.endManaging(); recoveryPrompt.close(); }
    const bool protect=audioProcessor.editsProtected();
    recoveryPrompt.setVisible(protect);
    session=epoch;
    edits=changed;
    current=view.active();
    slotCount=view.size();
    comparison=view.comparison();
    locked=view.locked(current);
    sourceName=view.origin(current);
    const bool pinsChanged=pins!=view.toolbar();
    if (pinsChanged) endPinDrag();
    pins=view.toolbar();
    openPairs.setButtonText(hasPins() ? "Pairs" : "Saved pairs");
    for (int i=0;i<3;++i)
    {
        auto& b=shortcuts[size_t(i)];
        const auto& key=pins[size_t(i)];
        b.setVisible(key.isNotEmpty());
        b.setButtonText(key.isEmpty()?juce::String():pairText(key));
        b.setToggleState(key==comparison,juce::dontSendNotification);
        b.setTooltip(key.isEmpty()?"Open Pairs and pin a shortcut":view.pairTitle(key)
            +(key==comparison?" / Click to switch sides.":" / Click to recall this pair.")+" Drag to move the shortcut.");
    }
    for (int i=0;i<2;++i)
    {
        const auto id=view.side(i);
        auto& selector=pick[size_t(i)];
        auto& b=letters[size_t(i)];
        b.setButtonText(letter(id));
        b.setToggleState(id==current,juce::dontSendNotification);
        auto desc=displayName(id,view.title(id));
        if (view.locked(id)) desc="Locked / "+desc;
        b.setName(desc);
        b.setTitle("Slot "+juce::String(i+1)+", "+desc+(id==current ? ", active" : ""));
        b.setTooltip(id==current ? "Listening to "+desc :
            "Click to listen to "+desc+"\nDashed line shows this snapshot's EQ only. Audio is unchanged.");
        b.repaint();
        selector.setButtonText(juce::String::charToString(0x25be));
        selector.setName("Choose a snapshot for slot "+juce::String(i+1));
        selector.setTitle(selector.getName());
        selector.setTooltip("Choose for slot "+juce::String(i+1)+" / "+desc);
        selector.setToggleState(choosing==i,juce::dontSendNotification);
    }
    const bool saved=view.saved(comparison)!=nullptr;
    savePair.setTooltip((saved?"Remove saved pair ":"Save pair ")+pairText(comparison));
    savePair.setName(savePair.getTooltip());
    savePair.setToggleState(saved,juce::dontSendNotification);
    updatePairLabel();
    if (choosing>=0)
    {
        const char keep=view.side(1-choosing);
        grid.prompt="Choose for slot "+juce::String(choosing+1)+"     /     Slot "+juce::String(2-choosing)+" stays on "+letter(keep);
        for (int i=0;i<26;++i)
        {
            auto& b=grid.buttons[size_t(i)];
            b.setVisible(i<slotCount);
            if (i>=slotCount) continue;
            const auto id=view.idAt(i);
            b.setEnabled(id!=keep);
            b.setComponentID(letter(id));
            b.setButtonText(displayName(id,view.title(id)));
            b.setTooltip(view.title(id));
            b.setToggleState(id==view.side(choosing),juce::dontSendNotification);
        }
        grid.resized();
        grid.repaint();
    }
    auto origin = sourceName.isEmpty() ? juce::String("Presets") : sourceName;
    presetCombo.setButtonText(origin + (view.modified(current) ? " *" : ""));
    presetCombo.setTooltip((sourceName.isEmpty()?juce::String():sourceName+"\n")+"Load a preset into this snapshot, a copy or another slot");
    initPatchButton.setTooltip("Reset snapshot "+letter(current)+" to a flat EQ");
    initPatchButton.setButtonText("Reset " + letter(current));
    addSlot.setEnabled(slotCount<26);
    addSlot.setTooltip(slotCount==26 ? "All 26 slots are used" : "Create snapshot "+letter(view.nextFree())
                       +" as a copy of "+letter(current)+". Listen to the copy and show it in Snapshots.");
    initPatchButton.setEnabled(!locked);
    gainLimitButton.setEnabled(!locked);
    for (juce::Component* c : std::initializer_list<juce::Component*>{&eqGraph,&controlPanel,
         &satButton,&outputGainSlider,&analyzerPreButton,&analyzerPostButton})
        c->setEnabled(!locked && !protect);
    if (satPanel) satPanel->setEnabled(!locked && !protect);
    if (snapshots.isVisible())
        snapshots.refresh(view,audioProcessor.getEQProcessor().getDisplayRate(),reveal);
    if (getWidth()>0 && (reveal || pinsChanged)) resized();
    for (int i=0;i<2;++i)
        if (letters[size_t(i)].isOver() && !letters[size_t(i)].isDown()) previewComparison(i);
    repaint();
}

bool SuzEQAudioProcessorEditor::protectEdits()
{
    if (!audioProcessor.editsProtected()) return false;
    if (session!=audioProcessor.getRestoreEpoch()) { refreshSlots(); syncAfterLoad(); return true; }
    if (!recoveryPrompt.showing())
        recoveryPrompt.open(session,audioProcessor.recoveryKind()==SuzEQAudioProcessor::Recovery::pairs);
    return true;
}

bool SuzEQAudioProcessorEditor::perform(const Action& action, bool sync, bool reveal)
{
    if (protectEdits()) return false;
    const bool success = audioProcessor.editSnapshots(action,session);
    const bool restored = session!=audioProcessor.getRestoreEpoch();
    refreshSlots(reveal || restored);
    if ((success && sync) || restored) syncAfterLoad();
    return success && !restored;
}

void SuzEQAudioProcessorEditor::previewComparison(int side)
{
    if(side<0 || side>1 || comparison.length()!=2 || (library && library->isVisible()) ||
       choices.isVisible() || (help && help->isVisible()) || audioProcessor.editsProtected())
        return eqGraph.hideSlotPreview();
    const char id=char(comparison[side]);
    if(id==current) return eqGraph.hideSlotPreview();
    // A drag may have finished more recently than the editor timer.
    // Validate the actual side and guard the lookup itself against a recall.
    const auto revision=audioProcessor.getEditEpoch();
    auto sound=audioProcessor.inactiveSound(side,id);
    if(session!=audioProcessor.getRestoreEpoch() || revision!=audioProcessor.getEditEpoch())
        return eqGraph.hideSlotPreview();
    eqGraph.previewSlot(id,sound);
}

void SuzEQAudioProcessorEditor::updateEditHint()
{
    auto hint=[](auto& b)->juce::String
    {
        return b.isEnabled() && b.isOver() && !b.isDown() ? b.getDescription() : juce::String{};
    };
    auto text=hint(undoButton);
    if (text.isEmpty()) text=hint(redoButton);
    eqGraph.showEditHint(std::move(text));
}

void SuzEQAudioProcessorEditor::refreshHistory()
{
    const bool protect=audioProcessor.editsProtected();
    const auto h=audioProcessor.editHistory();
    if (historyVersion==h.version && historyProtected==protect) return;
    historyVersion=h.version;
    historyProtected=protect;
    auto update=[protect](auto& b,const juce::String& label,const juce::String& shortcut)
    {
        b.setVisible(!protect);
        b.setEnabled(!protect && label.isNotEmpty());
        auto tip=label.isEmpty()?"Nothing to "+b.getName().toLowerCase():b.getName()+" "+label;
        b.setTooltip(tip+" ("+shortcut+")");
        b.setDescription(tip);
    };
    update(undoButton,h.undo,"Ctrl+Z");
    update(redoButton,h.redo,"Ctrl+Y or Ctrl+Shift+Z");
    historyButton.setEnabled(!protect && h.total>0);
    updateEditHint();
}

void SuzEQAudioProcessorEditor::navigate(int target,unsigned version)
{
    bool reload=false;
    if (perform([&](Slots& b){return b.jump(target,version,&reload);},false))
    {
        if (reload) syncAfterLoad();
        else updateSatStatus();
    }
}

void SuzEQAudioProcessorEditor::chooseSlot(char id)
{
    showGrid(-1);
    if (id!=current || session!=audioProcessor.getRestoreEpoch())
        perform([id](Slots& bank) { return bank.select(id); });
}

void SuzEQAudioProcessorEditor::showSnapshots(bool visible)
{
    showGrid(-1);
    if (!visible) { snapshots.cancelReplacement(); snapshots.endManaging(); }
    if (visible) showChanges(false);
    if (visible) showMatch(false);
    if (visible && satPanelOpen) showSaturation(false);
    // The SAT fade may still be in progress. Never leave a second panel
    // intercepting clicks or hanging outside a smaller window.
    if (visible && satPanel) satPanel->setVisible(false);
    snapshots.setVisible(visible);
    if (visible) snapshots.toFront(false);
    if (help && help->isVisible()) help->toFront(false);
    const bool pairs=visible && snapshots.showingPairs();
    const bool sounds=visible && !pairs;
    openPairs.setToggleState(pairs,juce::dontSendNotification);
    overview.setToggleState(sounds,juce::dontSendNotification);
    openPairs.setTooltip(pairs ? "Close saved pairs" : "Open saved pairs");
    overview.setTooltip(sounds ? "Close snapshots" : "View all snapshots");
    resized();
    refreshSlots();
}

void SuzEQAudioProcessorEditor::resetSlot()
{
    perform([this](Slots& bank) { return bank.flat(current,audioProcessor.getDefaultAPVTSState()); });
}

void SuzEQAudioProcessorEditor::actions(juce::Component& anchor, bool copyOnly)
{
    if (protectEdits()) return;
    auto view = audioProcessor.snapshotView();
    const auto linked=std::count_if(view.pairs().begin(),view.pairs().end(),
        [this](const auto& pair){return pair.key.containsChar(current);});
    const auto affected=juce::String(int(linked))+(linked==1?" saved pair":" saved pairs");
    choices.begin(anchor,(copyOnly?"Copy from ":"Snapshot ")+letter(current),330,
        [this,&anchor,id=current,epoch=session,revision=edits,affected](int result)
    {
        if (epoch!=audioProcessor.getRestoreEpoch() || id!=current || revision!=audioProcessor.getEditEpoch()) return;
        if (result==1 || result==3) { renaming=result==1; handleSaveClicked(); }
        else if (result==2) perform([id](Slots& bank){return bank.lock(id,!bank.locked(id));},false);
        else if (result==5) actions(anchor,true);
        else if (result==4)
        {
            choices.begin(anchor,"Remove "+letter(id)+" and "+affected+"?",370,[this,id,epoch,revision](int choice)
            {
                if (choice && epoch==audioProcessor.getRestoreEpoch() && revision==audioProcessor.getEditEpoch())
                    perform([id](Slots& b){return b.remove(id);});
            });
            choices.add(0,"Cancel");
            choices.add(1,"Remove "+letter(id)+" and linked shortcuts",true,false,"Keep other snapshots and all preset files.");
            choices.show();
        }
        else confirmCopy(char(result));
    });
    if (copyOnly)
    {
        for (int i=0;i<view.size();++i)
        {
            auto id=view.idAt(i);
            if (id!=current) choices.add(int(id),letter(id)+"   "+view.title(id)+(view.locked(id)?"   /   Locked":""),!view.locked(id));
        }
    }
    else
    {
        choices.add(1,"Rename...",!locked);
        choices.add(2,locked?"Unlock":"Lock");
        choices.add(5,"Copy to...",true,false,"Keep "+letter(current)+" and copy its sound to another slot.");
        choices.add(3,"Save as preset...");
        choices.add(4,"Remove "+letter(current)+"...",!locked && view.size()>2,false,
                    locked?"Unlock first.":view.size()<=2?"Keep at least two snapshots.":"Also removes "+affected+".");
    }
    choices.show();
}

void SuzEQAudioProcessorEditor::confirmCopy(char target)
{
    const auto request = SuzEQ::CopyConfirmation::prepare(audioProcessor,current,target,session);
    if (!request || copyDialog) return;
    copyDialog = request->dialog(this);
    copyDialog->enterModalState(true,juce::ModalCallbackFunction::create(
        [e=juce::Component::SafePointer<SuzEQAudioProcessorEditor>(this),request](int result)
        {
            if (!e) return;
            e->copyDialog.reset();
            if (request->apply(e->audioProcessor,result)) e->refreshSlots();
        }),false);
}

void SuzEQAudioProcessorEditor::closePresets()
{
    if (!library || !library->isVisible()) return;
    library->stop();
    if (!freezeButton.getToggleState()) eqGraph.setSpectrumFrozen(false);
    presetCombo.setToggleState(false,juce::dontSendNotification);
    if (presetCombo.isShowing() && getPeer()) presetCombo.grabKeyboardFocus();
}

void SuzEQAudioProcessorEditor::showPresets()
{
    if (library && library->isVisible()) return closePresets();
    if (protectEdits()) return;
    showGrid(-1);
    audioProcessor.finishEdit();
    refreshSlots(false);
    const auto epoch=session,rev=edits;
    const auto bank=audioProcessor.snapshotView();
    if (!library)
    {
        library=std::make_unique<SuzEQ::PresetBrowser>();
        addChildComponent(*library);
    }
    library->setBounds(10,73,getWidth()-20,getHeight()-171);
    presetCombo.setToggleState(true,juce::dontSendNotification);
    const auto rate=audioProcessor.getEQProcessor().getDisplayRate();
    const int order=audioProcessor.getOversamplingOrder();
    auto valid=[this,rev,epoch,rate,order]
    {
        return library->isVisible() && epoch==audioProcessor.getRestoreEpoch() && rev==audioProcessor.getEditEpoch()
            && rate==audioProcessor.getEQProcessor().getDisplayRate() && order==audioProcessor.getOversamplingOrder()
            && !audioProcessor.editsProtected();
    };
    eqGraph.setSpectrumFrozen(true); // The opaque library covers the entire analyzer.
    library->open(*presetManager,bank,rate,1<<order,[this]{closePresets();},
        [this,valid,next=bank.nextFree()](int action,const PresetManager::Revision& file,const juce::ValueTree& tree)
    {
        auto apply=[this,valid,file,tree,next](int target)
        {
            if (!valid() || (file.name!="Flat" && !presetManager->unchanged(file)))
            {
                closePresets();
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                    "Preset changed","The file or destination changed. Reopen Presets to compare again.");
                return;
            }
            closePresets();
            if (target<0) return handleDeleteClicked(file);
            perform([&](Slots& b)
            {
                if (!target) return next && next==b.nextFree() && b.addPreset(tree,file.name);
                if (b.locked(char(target))) return false;
                return file.name=="Flat"?b.flat(char(target),audioProcessor.getDefaultAPVTSState())
                                        :b.replace(char(target),tree,file.name);
            },!target || target==current);
        };
        if (action!=1) return apply(action);
        auto view=audioProcessor.snapshotView();
        choices.begin(presetCombo,"Load into...",356,apply);
        for(int i=0;i<view.size();++i)
        {
            const auto id=view.idAt(i);
            choices.add(int(id),(view.locked(id)?"Locked ":"Replace ")+letter(id)+"   "+view.title(id)
                +(view.modified(id)?" *":""),!view.locked(id));
        }
        choices.show();
    });
}

void SuzEQAudioProcessorEditor::handleSaveClicked()
{
    closePresets();
    if (protectEdits()) return;
    // If the inline editor is already open, treat a second SAVE click as Enter
    if (presetNameEditor)
    {
        commitSave();
        return;
    }

    namingSlot=current;
    namingSession=session;
    presetCombo.setVisible(false);

    presetNameEditor = std::make_unique<juce::TextEditor>();
    presetNameEditor->setBounds(presetCombo.getBounds());

    auto view = audioProcessor.snapshotView();
    auto text = renaming || view.name(current).isNotEmpty() ? view.name(current) : sourceName;
    if (auto* pair=view.saved(pairRename)) text=pair->label;
    presetNameEditor->setInputRestrictions(255);
    presetNameEditor->setText(text == "Flat" && pairRename.isEmpty() ? "" : text, false);
    presetNameEditor->selectAll();
    presetNameEditor->setEscapeAndReturnKeysConsumed(true);

    // All direct calls — safe because cancelSave() now nullifies the pointer
    // before removeChildComponent(), so any re-entrant onFocusLost call returns early.
    presetNameEditor->onReturnKey = [this]() { commitSave(); };
    presetNameEditor->onEscapeKey = [this]() { cancelSave(); };
    presetNameEditor->onFocusLost = [this,field=juce::Component::SafePointer<juce::TextEditor>(presetNameEditor.get())]()
    {
        // Defer cancel so the SAVE button's onClick fires first if that's what
        // caused the focus loss.  Without this, the synchronous focus-lost event
        // fires before onClick, nulling presetNameEditor so commitSave() is never
        // reached.  callAsync posts after the current event chain; the null guard
        // in cancelSave() makes the deferred call a safe no-op if commitSave()
        // already ran.  SafePointer handles plugin-window destruction.
        juce::MessageManager::callAsync(
            [safeThis = juce::Component::SafePointer<SuzEQAudioProcessorEditor>(this),field]()
            {
                if (safeThis && field && field.getComponent()==safeThis->presetNameEditor.get()
                    && !field->hasKeyboardFocus(true))
                    safeThis->cancelSave();
            });
    };

    addAndMakeVisible(*presetNameEditor);
    presetNameEditor->grabKeyboardFocus();
}

void SuzEQAudioProcessorEditor::cancelSave()
{
    pairRename.clear();
    if (!presetNameEditor)
        return;
    // Move ownership out FIRST so any re-entrant onFocusLost call finds null and returns early.
    // removeChildComponent() can fire onFocusLost synchronously — without this the pointer
    // is still non-null during the re-entrant call, causing a double-remove / corrupted state.
    auto editor = std::move(presetNameEditor);   // presetNameEditor is now null
    presetCombo.setVisible(true);
    removeChildComponent(editor.get());          // editor destroyed at end of scope
}

void SuzEQAudioProcessorEditor::commitSave()
{
    if (!presetNameEditor)
        return;

    const juce::String name = presetNameEditor->getText().trim();
    const auto key=pairRename;
    cancelSave();   // remove editor and re-show combo before any dialogs
    if (namingSession!=audioProcessor.getRestoreEpoch() || namingSlot!=current || audioProcessor.editsProtected()) return;

    if (key.isNotEmpty())
    {
        perform([&](Slots& bank){return bank.renamePair(key,name);},false);
        return;
    }

    if (name.isEmpty())
        return;

    if (session != audioProcessor.getRestoreEpoch()) return;
    if (renaming)
    {
        perform([&](Slots& bank) { return bank.rename(current,name); },false);
        return;
    }
    if (!PresetManager::validName(name))
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
            "Preset not saved", "Enter a valid file name. Flat is reserved for the factory preset.");
        return;
    }

    const auto target=presetManager->inspect(name);
    if (!target)
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
            "Preset not saved", "Could not verify " + name + ". The file was left unchanged.");
        return;
    }
    const auto revision=audioProcessor.getEditEpoch();
    auto sound = audioProcessor.snapshotView().sound(current);
    auto doSave = [editor = juce::Component::SafePointer<SuzEQAudioProcessorEditor>(this),
                   name, sound, epoch=session, id=current, revision, target]()
    {
        if (!editor || editor->audioProcessor.getRestoreEpoch()!=epoch || editor->current!=id
            || editor->audioProcessor.editsProtected() || editor->audioProcessor.getEditEpoch()!=revision) return;
        if (editor->presetManager->saveConfirmed(*target,sound))
        {
            editor->perform([&](Slots& bank)
            {
                return !Slots::differs(bank.sound(id),sound) && bank.markSaved(id,name);
            },false);
        }
        else
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "Preset not saved", "The file changed or could not be written. Check " + name + " and try again.");
    };

    if (target->exists)
    {
        juce::AlertWindow::showAsync(
            juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon)
                .withTitle("Overwrite Preset?")
                .withMessage("A preset named \"" + name + "\" already exists.\nOverwrite it?")
                .withButton("Overwrite")
                .withButton("Cancel"),
            [doSave](int result) { if (result == 1) doSave(); });
    }
    else
    {
        doSave();
    }
}

void SuzEQAudioProcessorEditor::handleDeleteClicked(PresetManager::Revision target)
{
    const auto name=target.name;
    if (!target.exists || !PresetManager::validName(name)) return;
    juce::AlertWindow::showAsync(
        juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle("Remove preset?")
            .withMessage("Move \"" + name + "\" to Presets/Deleted? Project copies stay in place. Move the file back to restore it.")
            .withButton("Move").withButton("Cancel"),
        [editor = juce::Component::SafePointer<SuzEQAudioProcessorEditor>(this), name, target, epoch=session](int result)
        {
            if (!editor || result != 1 || editor->audioProcessor.getRestoreEpoch()!=epoch
                || editor->audioProcessor.editsProtected()) return;
            if (!editor->presetManager->deleteConfirmed(target))
            {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                    "Preset not removed", "Could not move " + name + " to Presets/Deleted.");
                return;
            }
            editor->refreshSlots(false);
        });
}
