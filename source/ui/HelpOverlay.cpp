#include "HelpOverlay.h"
#include <SuzEQLegal.h>
#include "../PluginEditor.h"
#include "BandEditing.h"

namespace
{
using namespace juce;
using SuzEQHelp::articles;

const auto credit = String::fromUTF8("\xc2\xa9 2026 Shaun Wiseman");
constexpr auto rights = "You may use, modify and share SuzEQ under the GNU AGPL version 3 only. SuzEQ comes without warranty.";
const auto pluginFormat = String::fromUTF8("VST\xc2\xae 3 effect \xc2\xb7 Windows x64");
constexpr auto trademark = "VST is a registered trademark of Steinberg Media Technologies GmbH.";
constexpr int compactHeight = 260;
constexpr int normalHeight = 388;

struct GuideLink final : SuzEQ::EditorButton
{
    using EditorButton::EditorButton;
    void focusGained(FocusChangeType cause) override
    {
        EditorButton::focusGained(cause);
        if (cause==focusChangedByTabKey) SuzEQ::revealRow(*this);
    }
};

void text(Graphics& g, Rectangle<int> area, const String& value, Colour colour,
          float height, bool bold = false, int lines = 1, Justification align = Justification::centredLeft)
{
    g.setColour(colour);
    g.setFont(FontOptions(height, bold ? Font::bold : Font::plain));
    g.drawFittedText(value, area, align, lines, .92f);
}

int topicIndex(const String& id)
{
    for (size_t i = 0; i < articles().size(); ++i)
        if (id == articles()[i].id) return int(i);
    jassertfalse;
    return 0;
}
}

HelpOverlay::DiscordLink::DiscordLink() : EditorButton("Discord Channel")
{
    setTitle(getButtonText());
    setTooltip("Open the SuzEQ Discord invite in your browser");
    setDescription(getTooltip());
    setMouseCursor(MouseCursor::PointingHandCursor);
    onClick = [this]
    {
        if (isShowing() && !invite.launchInDefaultBrowser())
            AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Discord Channel",
                "Could not open your browser. You can also find the Discord link on the SuzEQ website.");
    };
}

void HelpOverlay::DiscordLink::paintButton(Graphics& g, bool hover, bool down)
{
    const auto& p = SuzEQLookAndFeel::of(*this);
    const bool focus = hasKeyboardFocus(false);
    const auto ink = p.readable(down ? p.ink : (hover || focus ? p.accent : p.muted), p.surface);
    g.setColour(ink);
    if (focus)
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.f), 4.f, 1.5f);

    Path symbol;
    symbol.startNewSubPath(5.f,1.6f);
    symbol.quadraticTo(7.f,.6f,9.f,.25f);
    symbol.lineTo(9.8f,2.f);
    symbol.quadraticTo(12.f,1.65f,14.2f,2.f);
    symbol.lineTo(15.f,.25f);
    symbol.quadraticTo(17.f,.6f,19.f,1.6f);
    symbol.quadraticTo(23.4f,7.3f,23.5f,14.7f);
    symbol.quadraticTo(20.8f,17.15f,16.8f,18.3f);
    symbol.lineTo(15.4f,16.f);
    symbol.lineTo(17.7f,14.9f);
    symbol.lineTo(17.f,14.4f);
    symbol.quadraticTo(12.f,16.8f,7.f,14.4f);
    symbol.lineTo(6.3f,14.9f);
    symbol.lineTo(8.6f,16.f);
    symbol.lineTo(7.2f,18.3f);
    symbol.quadraticTo(3.f,17.1f,.5f,14.7f);
    symbol.quadraticTo(.7f,7.3f,5.f,1.6f);
    symbol.closeSubPath();
    symbol.setUsingNonZeroWinding(false);
    for (float x : { 6.f,14.f }) symbol.addEllipse(x,7.6f,4.2f,4.8f);
    g.fillPath(symbol, AffineTransform::scale(.8f).translated(6.f,7.f));
    ::text(g, {31,0,105,getHeight()}, getButtonText(), ink, 14.f, true, 1, Justification::centred);
    g.drawLine(142.f,18.f,149.f,11.f,1.5f);
    g.drawLine(142.f,11.f,149.75f,11.f,1.5f);
    g.drawLine(149.f,11.f,149.f,18.f,1.5f);
}

HelpOverlay::HelpOverlay(SuzEQAudioProcessorEditor& owner) : editor(owner)
{
    setComponentID("help");
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus(true);
    for (auto* b : {&exitButton, &dismiss, &pin, &manual, &show, &quickButton, &back, &next})
        addChildComponent(*b);
    exitButton.setName("Exit help");
    dismiss.setName("Close help");
    exitButton.setTitle(exitButton.getName());
    dismiss.setTitle(dismiss.getName());
    exitButton.setToggleState(true, juce::dontSendNotification);
    exitButton.onClick = dismiss.onClick = [this] { close(); };
    manual.onClick = [this] { openGuide(); };
    pin.onClick = [this] { inspect(active, !pinned); };
    quickButton.onClick = [this] { inspect(active, false); focus(*this); };
    show.onClick = [this] { tour(0); };
    next.onClick = [this] { tour(step + 1); };
    back.onClick = [this]
    {
        if (mode == Mode::document) returnFromDocument();
        else tour(step - 1);
    };
    article.addChildComponent(discord);
    article.addChildComponent(licence);
    article.addChildComponent(notices);
    licence.onClick = [this] { openDocument(false); };
    notices.onClick = [this] { openDocument(true); };
    addChildComponent(document);
    document.setMultiLine(true, true);
    document.setReadOnly(true);
    document.setCaretVisible(false);
    document.setScrollbarsShown(true);
    document.setPopupMenuEnabled(false);
    document.setFont(juce::FontOptions(15.f));
    document.setIndents(12, 9);
    search.setName("Search the guide");
    search.setTitle(search.getName());
    search.setComponentID("help-search");
    search.setInputRestrictions(96);
    search.setJustification(juce::Justification::centredLeft);
    search.setFont(juce::FontOptions(15.f));
    search.setEscapeAndReturnKeysConsumed(true);
    search.onTextChange = [this] { if (mode == Mode::guide) filter(); };
    search.onEscapeKey = [this] { if (isVisible()) cancel(); };
    search.onReturnKey = [this] { if (mode == Mode::guide && index >= 0) focus(show); };
    demo.setName("Try Q in the illustration");
    demo.setComponentID("help-demo");
    demo.setSliderStyle(juce::Slider::LinearHorizontal);
    demo.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    demo.setRange(.4, 4.5, .01);
    demo.setValue(2.2, juce::dontSendNotification);
    demo.onValueChange = [this] { repaint(card); };
    for (auto* v : {&reader, &sidebar})
    {
        addChildComponent(*v);
        v->setScrollBarsShown(true, false);
        v->setScrollBarThickness(9);
    }
    reader.setViewedComponent(&article, false);
    sidebar.setViewedComponent(&contents, false);
    article.draw = [this](juce::Graphics& g) { drawArticle(g); };
    contents.draw = [this](juce::Graphics& g)
    {
        String group;
        for (int i = 0; i < links.size(); ++i)
            if (links[i]->isVisible() && group != articles()[size_t(i)].group)
            {
                group = articles()[size_t(i)].group;
                text(g, {12,links[i]->getY()-24,204,21}, group.toUpperCase(),
                     editor.laf.colours().muted, 12, true);
            }
    };
    addChildComponent(search);
    addChildComponent(demo);
    for (const auto& t : articles())
    {
        const auto i = links.size();
        auto* button = links.add(new GuideLink(t.title));
        button->setComponentID("topic-" + String(t.id));
        button->onClick = [this,i] { selectArticle(i, false); };
        contents.addChildComponent(button);
        String words = String(t.title)+" "+t.id+" "+t.group+" "+t.intro+" "+t.tip+" "+t.tags;
        for (const auto& s : t.steps) words += " " + String(s.title) + " " + s.body;
        keywords.push_back(words.toLowerCase());
    }
    lookAndFeelChanged();
}

const HelpOverlay::Topic& HelpOverlay::topic() const
{
    return articles()[size_t(index)];
}

void HelpOverlay::focus(juce::Component& c)
{
    if (c.isShowing() && c.getPeer() != nullptr) c.grabKeyboardFocus();
}

void HelpOverlay::open()
{
    editor.eqGraph.hideTools();
    restoreSat = editor.satPanelOpen;
    restoreChanges = editor.changes.isVisible();
    editor.changes.cancel();
    editor.showMatch(false);
    restoreSlots = editor.snapshots.isVisible();
    restorePairs = editor.snapshots.showingPairs();
    setBounds(editor.getLocalBounds());
    setVisible(true);
    toFront(false);
    collectTargets();
    editor.controlPanel.refreshFromAPVTS();
    const auto type = int(editor.controlPanel.lastValues[3]);
    inspect(editor.locked ? "menu" : restoreSlots ? (restorePairs ? "pairs" : "overview") : restoreSat ? "drive"
            : BandEditing::cut(type) ? "slope" : "q", false);
    focus(*this);
}

void HelpOverlay::refreshContext()
{
    auto& p = editor.controlPanel;
    if (mode!=Mode::guide && mode!=Mode::document && (displayedBand!=p.getSelectedBand() || displayedFilter!=int(p.pType->load())
        || displayedSlots!=editor.slotCount || displayedLock!=editor.locked))
    {
        // The panel and editor timers may run in either order. Sample the filter
        // and the visibility of its controls together on the message thread.
        p.refreshFromAPVTS();
        resized();
    }
}

void HelpOverlay::restorePanels()
{
    editor.osPanel.setVisible(false);
    if (editor.match.isVisible()) editor.showMatch(false);
    if (editor.snapshots.isVisible()!=restoreSlots || editor.snapshots.showingPairs()!=restorePairs)
    {
        editor.snapshots.showPairs(restorePairs);
        editor.showSnapshots(restoreSlots);
    }
    if (editor.satPanelOpen != restoreSat) editor.showSaturation(restoreSat);
    if (editor.changes.isVisible()!=restoreChanges) editor.showChanges(restoreChanges);
}

void HelpOverlay::close()
{
    stopTimer();
    pending.clear();
    restorePanels();
    setVisible(false);
    focus(returnToAbout ? static_cast<SuzEQ::EditorButton&>(editor.aboutShortcut) : editor.aboutButton);
    returnToAbout = false;
}

void HelpOverlay::cancel()
{
    if (mode == Mode::document) returnFromDocument();
    else if (mode == Mode::tour) openGuide();
    else if (mode == Mode::guide && search.getText().isNotEmpty())
    {
        search.clear();
        filter();
    }
    else close();
}

void HelpOverlay::collectTargets()
{
    targets.clear();
    auto add = [this](String id, String topicId, juce::Component& control, juce::Component* extra = nullptr)
    {
        if (!control.isVisible()) return;
        auto r = getLocalArea(&control,control.getLocalBounds());
        if (extra && extra->isVisible()) r = r.getUnion(getLocalArea(extra,extra->getLocalBounds()));
        targets.push_back({id,topicId,r});
    };
    auto& e = editor;
    auto& p = e.controlPanel;
    if(mode==Mode::tour)
    {
        const auto place=e.eqGraph.getBounds();
        const String id=topic().steps[size_t(step)].target;
        if(id.startsWith("example"))
            targets.push_back({id,topic().id,{place.getX()+32,place.getY()+46,264,39}});
    }
    add("about","about",e.aboutShortcut);
    add("skin","skin",e.skinMenu);
    add("settings","skin",e.settings);
    add("zoom","skin",e.zoomButton);
    add("preset","load",e.presetCombo);
    add("save","save",e.saveButton);
    add("letters","slots",e.pick[0],&e.letters[0]);
    add("second","slots",e.pick[1],&e.letters[1]);
    juce::Component* lastPin=nullptr;
    for (auto& pinButton : e.shortcuts) if (pinButton.isVisible()) lastPin=&pinButton;
    add("pairs","slots",e.openPairs,lastPin);
    add("savePair","slots",e.savePair);
    add("plus","compare",e.addSlot);
    add("swap","compare",e.compare);
    add("overview","slots",e.overview);
    add("menu","manage",e.slotMenu);
    add("freeze","analyzer",e.freezeButton);
    add("pre","analyzer",e.analyzerPreButton);
    add("post","analyzer",e.analyzerPostButton);
    add("match","match",e.matchButton);
    add("changes","changes",e.changesButton);
    if (e.match.isVisible())
    {
        add("measureMatch","match",e.match.measure);
        add("previewMatch","match",e.match.preview);
        add("compareMatch","match",e.match.compare);
    }
    add("graph","graph",e.eqGraph);
    add("bands","bands",p.bandButtons.front(),&p.bandButtons.back());
    add("os","os",e.osButton);
    add("history","keys",e.undoButton,&e.historyButton);
    if (e.osPanel.isVisible())
    {
        auto& os=e.osPanel;
        add("osRates","os",os.buttons[0],&os.buttons[4]);
        add("osLow","os",os.buttons[5]);
        add("osLinear","os",os.buttons[6]);
        targets.push_back({"osDelay","os",getLocalArea(&os,os.box().withTrimmedTop(154).withHeight(29).reduced(12,0))});
    }
    add("range","gain",e.gainLimitButton);
    add("flat","flat",e.initPatchButton);
    add("on","bands",p.enableButton);
    const char* ids[] = {"bell","loCut","hiCut","low","high","notch","bp","tilt"};
    const char* kinds[] = {"bell","cuts","cuts","shelf","shelf","notch","bp","tilt"};
    for (size_t i=0; i<p.typeButtons.size(); ++i) add(ids[i],kinds[i],p.typeButtons[i]);
    add("freq","freq",p.knobs[0],&p.freqValue);
    add("gain","gain",p.knobs[1],&p.gainValue);
    if (p.gainValue.isVisible() && !p.knobs[1].isVisible()) add("peak","bp",p.gainValue,&p.gainLabel);
    add("q","q",p.knobs[2],&p.qValue);
    add("slope","cuts",p.slopeCombo,&p.slopeLabel);
    add("sat","sat",e.satButton);
    add("edit","sat",e.editSat);
    add("out","out",e.outputGainSlider,&e.outputGainLabel);
    if (e.satPanelOpen && e.satPanel)
    {
        auto& sat = *e.satPanel;
        add("order","order",sat.posButton);
        add("drive","drive",sat.driveSlider,&sat.driveLabel);
        add("char","drive",sat.charSlider,&sat.charLabel);
        add("mix","mix",sat.mixSlider,&sat.mixLabel);
        add("trim","mix",sat.outSlider,&sat.outLabel);
    }
    if (e.snapshots.isVisible())
    {
        add("organize","manage",e.snapshots.organize);
        add("copy","manage",e.snapshots.copy);
        add("lock","manage",e.snapshots.lock);
        add("more","manage",e.snapshots.more);
        add("rows","slots",e.snapshots);
    }
    targets.push_back({"size","skin",{getWidth()-16,getHeight()-16,16,16}});
}

HelpOverlay::Target* HelpOverlay::locate(const String& id)
{
    for (auto& t : targets) if (t.id == id) return &t;
    return nullptr;
}

HelpOverlay::String HelpOverlay::at(juce::Point<int> point) const
{
    if (!card.contains(point))
        for (const auto& t : targets) if (t.box.contains(point)) return t.id;
    return {};
}

void HelpOverlay::mouseMove(const juce::MouseEvent& event)
{
    if (mode != Mode::quick || pinned) return;
    auto id = at(event.getPosition());
    if (id == pending) return;
    pending = id;
    stopTimer();
    // Crossing the graph on the way to the help card must not replace the card.
    if (pending.isNotEmpty() && pending != active) startTimer(pending=="graph" ? 700 : 280);
}

void HelpOverlay::mouseExit(const juce::MouseEvent&)
{
    pending.clear();
    stopTimer();
}

void HelpOverlay::timerCallback()
{
    stopTimer();
    if (isVisible() && !pinned && mode == Mode::quick && pending.isNotEmpty()) inspect(pending,false);
}

void HelpOverlay::mouseDown(const juce::MouseEvent& event)
{
    if (mode != Mode::quick) return;
    const auto id = at(event.getPosition());
    if (id.isNotEmpty()) inspect(id, !pinned || id!=active);
}

bool HelpOverlay::keyPressed(const juce::KeyPress& key)
{
    // The overlay initially owns focus for arrow navigation. JUCE would
    // otherwise Tab to a sibling behind it instead of entering its controls.
    if (mode==Mode::quick && hasKeyboardFocus(false) && key.isKeyCode(juce::KeyPress::tabKey)
        && !key.getModifiers().isCtrlDown() && !key.getModifiers().isAltDown() && !key.getModifiers().isCommandDown())
    {
        focus(key.getModifiers().isShiftDown() ? exitButton : manual);
        return true;
    }
    if (key == juce::KeyPress::escapeKey) { cancel(); return true; }
    if (mode == Mode::document)
    {
        // A read-only JUCE TextEditor passes navigation keys to its parent.
        if (key == juce::KeyPress::pageDownKey) return document.pageDown(false);
        if (key == juce::KeyPress::pageUpKey) return document.pageUp(false);
        if (key == juce::KeyPress::downKey) return document.moveCaretDown(false);
        if (key == juce::KeyPress::upKey) return document.moveCaretUp(false);
        if (key == juce::KeyPress::homeKey) return document.moveCaretToTop(false);
        if (key == juce::KeyPress::endKey) return document.moveCaretToEnd(false);
        return false;
    }
    const int dir = key == juce::KeyPress::rightKey ? 1 : key == juce::KeyPress::leftKey ? -1 : 0;
    if (dir && mode == Mode::tour) { tour(juce::jmax(0,step+dir)); return true; }
    if (dir && mode == Mode::quick && !demo.hasKeyboardFocus(true))
    {
        if (auto* target = locate(active))
        {
            const int count = int(targets.size());
            inspect(targets[size_t((int(target-targets.data())+dir+count)%count)].id, false);
        }
        return true;
    }
    if (mode == Mode::guide && (key == juce::KeyPress::downKey || key == juce::KeyPress::upKey))
    {
        const int delta = key == juce::KeyPress::downKey ? 1 : -1;
        for (int i=index+delta; i>=0 && i<links.size(); i+=delta)
            if (links[i]->isVisible()) { selectArticle(i,true); break; }
        return true;
    }
    return false;
}

void HelpOverlay::describe(const Target& t)
{
    const auto& id = t.id;
    const auto& page = topic();
    title = page.title;
    explanation = page.intro;
    tip = page.tip;
    caption = "QUICK HELP";
    auto& p = editor.controlPanel;
    const int type = displayedFilter;
    if (id != t.topic)
        for (auto& s : page.steps)
            if (id == s.target) { title = s.title; explanation = s.body; break; }
    if (id=="freq" || id=="gain" || id=="q" || id=="slope" || id=="peak" || id=="on")
        caption += "   /   BAND " + String(p.getSelectedBand()+1) + "   " + p.TYPE_NAMES[type].toUpperCase();
    if (id=="q" && type!=ParamIDs::Bell)
    {
        title = p.qLabel.getText();
        explanation = p.qLabel.getTooltip();
        tip = "Scroll over the band point to adjust Q. Double-click the value to type a number.";
    }
    if (id=="peak") { title="Centre gain"; explanation=page.tip; tip="Centre gain follows Q. It cannot be edited directly."; }
    if (id=="slope") { title="Cut slope"; explanation="Choose a slope in dB per octave. A larger value cuts more steeply beyond the cutoff."; }
    if (id=="plus" && editor.slotCount==26)
    {
        title="All 26 slots are in use";
        explanation="Save a sound as a preset first. Then remove an unlocked snapshot from the snapshot menu to free a letter.";
    }
    if (id=="pre" || id=="post") tip="These switches only change the display. Open Saturation and choose Before EQ or After EQ to change the processing order.";
    if (id=="edit") { title="Saturation controls"; explanation="Click Saturation to open or close the panel. Use ON/OFF below it to switch the effect."; }
    if (id=="sat") explanation="Click OFF to enable saturation or ON to bypass it. Pre and Post show its position relative to EQ. The percentage is Mix.";
    if (id=="os") explanation=editor.osButton.getTooltip();
    if (id=="sat" || id=="edit") tip=editor.editSat.getTooltip();
    if (id=="history") { title="Edit history"; explanation="Undo or redo one change, or open the arrow to jump between edits."; }
    if (editor.locked && id!="history" && id!="plus" && id!="skin" && id!="about" && id!="os" && id!="size" && id!="zoom" && id!="settings"
        && id!="match" && id!="changes")
        tip = editor.slotCount<26 ? "Snapshot locked. Use + New snapshot for an editable copy or choose Unlock in the snapshot menu."
                                  : "Snapshot locked. Choose Unlock in the snapshot menu to edit it.";
}

void HelpOverlay::inspect(const String& id, bool lock)
{
    const String requested = id;
    active = requested;
    pending.clear();
    stopTimer();
    mode = Mode::quick;
    pinned = lock;
    resized();
}

void HelpOverlay::showArticle(const juce::String& id, bool fromShortcut)
{
    returnToAbout = fromShortcut;
    openGuide();
    selectArticle(topicIndex(id),true);
}

void HelpOverlay::openGuide()
{
    stopTimer();
    if (mode==Mode::tour) restorePanels();
    mode = Mode::guide;
    search.setText({},false);
    resized();
    focus(search);
}

void HelpOverlay::openDocument(bool thirdParty)
{
    readingNotices = thirdParty;
    mode = Mode::document;
    document.setTitle(thirdParty ? "Third-party notices" : "GNU AGPL v3.0");
    resized();
    using namespace SuzEQLegal;
    document.setText(thirdParty ? String::fromUTF8(Notices_txt, Notices_txtSize)
                                : String::fromUTF8(AGPL_txt, AGPL_txtSize), false);
    document.setCaretPosition(0);
    // Leave room for the first line and its inset when reopening a scrolled document.
    document.scrollEditorToPositionCaret(0, document.getHeight() / 2);
    focus(document);
}

void HelpOverlay::returnFromDocument()
{
    mode = Mode::guide;
    resized(); // Keep the search and selected topic.
    focus(readingNotices ? notices : licence);
}

void HelpOverlay::tour(int n)
{
    if (index<0 || n<0) return;
    if (n>=int(topic().steps.size())) { openGuide(); return; }
    stopTimer();
    mode = Mode::tour;
    step = n;
    const String id = topic().steps[size_t(n)].target;
    editor.osPanel.setVisible(false);
    if (id=="osRates" || id=="osLow" || id=="osLinear" || id=="osDelay")
        editor.osPanel.open(true);
    else if (id=="measureMatch" || id=="previewMatch" || id=="compareMatch")
        editor.showMatch(true);
    else if (id=="drive" || id=="order" || id=="char" || id=="mix" || id=="trim")
        editor.showSaturation(true);
    else if (id=="copy" || id=="lock" || id=="more" || id=="organize")
    {
        if (id!="organize") editor.snapshots.endManaging();
        editor.snapshots.showPairs(false);
        editor.showSnapshots(true);
    }
    else restorePanels();
    toFront(false);
    resized();
    focus(next);
}

void HelpOverlay::filter()
{
    auto words = juce::StringArray::fromTokens(search.getText().toLowerCase(), " \t", "");
    words.removeEmptyStrings();
    int y=5, first=-1;
    String group;
    for (int i=0; i<links.size(); ++i)
    {
        auto& b = *links[i];
        bool match = true;
        for (auto& w : words) if (!keywords[size_t(i)].contains(w)) { match=false; break; }
        b.setVisible(match);
        if (!match) continue;
        if (first<0) first=i;
        if (group!=articles()[size_t(i)].group) { group=articles()[size_t(i)].group; y+=30; }
        b.setBounds(9,y,sidebar.getWidth()-28,29);
        y+=33;
    }
    contents.setSize(sidebar.getWidth()-10,y+8);
    contents.repaint();
    selectArticle(index>=0 && links[index]->isVisible() ? index : first, true);
}

void HelpOverlay::selectArticle(int i, bool scroll)
{
    index = i;
    for (int j=0; j<links.size(); ++j)
        links[j]->setToggleState(i==j,juce::dontSendNotification);
    show.setVisible(i>=0);
    if (i>=0 && scroll)
    {
        auto y = links[i]->getY();
        sidebar.setViewPosition(0,juce::jmax(0,y-36));
    }
    String description;
    int height=128;
    if (i>=0)
    {
        auto& t=topic();
        description = String(t.title)+". "+t.intro;
        for (auto& s : t.steps) description += " "+String(s.title)+". "+s.body;
        description += " "+String(t.tip);
        height = 151+int(t.steps.size())*58;
    }
    else description="No matching topics. Try another word or clear your search.";
    const bool about = i >= 0 && String(topic().id) == "about";
    discord.setVisible(about);
    licence.setVisible(about);
    notices.setVisible(about);
    if (about)
    {
        if (!vstMark.isValid())
            vstMark = juce::ImageCache::getFromMemory(SuzEQLegal::VST_png, SuzEQLegal::VST_pngSize);
        description += " " + credit + ". " + rights + " " + pluginFormat + ". " + trademark;
        const bool compact = reader.getHeight() < normalHeight;
        height = compact ? compactHeight : normalHeight;
        const int x = compact ? reader.getWidth() - 318 : 22;
        const int y = compact ? 164 : 297;
        discord.setBounds(reader.getWidth() - 182, compact ? 19 : 30, 156, 29);
        licence.setBounds(x, y, 120, 29);
        notices.setBounds(x + 128, y, 158, 29);
    }
    article.setTitle(i>=0 ? topic().title : "No matching topics");
    article.setDescription(description);
    article.setHelpText(description);
    article.setSize(reader.getWidth()-10,juce::jmax(reader.getHeight(),height));
    reader.setViewPosition(0,0);
    article.repaint();
    repaint();
}

void HelpOverlay::layoutGuide()
{
    card = getLocalBounds().reduced(10).withTop(49);
    mark = {};
    const int split=248;
    search.setBounds(235,card.getY()+12,juce::jmin(450,getWidth()-550),32);
    quickButton.setBounds(card.getRight()-168,card.getY()+12,112,32);
    dismiss.setBounds(card.getRight()-43,card.getY()+12,30,32);
    sidebar.setBounds(card.getX()+1,card.getY()+57,split-1,card.getHeight()-60);
    reader.setBounds(card.getX()+split+2,card.getY()+57,card.getWidth()-split-4,card.getHeight()-60);
    show.setBounds(card.getRight()-284,card.getY()+12,106,32);
    filter();
    // Filtering reveals the selected article. Tab may be browsing another one.
    if (auto* focused=getCurrentlyFocusedComponent())
        if (focused->getParentComponent()==&contents) SuzEQ::revealRow(*focused);
}

void HelpOverlay::layoutCard()
{
    collectTargets();
    displayedBand=editor.controlPanel.getSelectedBand();
    displayedFilter=int(editor.controlPanel.lastValues[3]);
    displayedSlots=editor.slotCount;
    displayedLock=editor.locked;
    const bool guided = mode==Mode::tour;
    if (guided)
    {
        auto& t=topic();
        const auto& s=t.steps[size_t(step)];
        const String id=s.target;
        auto* target=locate(id);
        tip=id.startsWith("example") ? "Example only. Close help and click a band point to try this."
                                    : "Guide only. Close help to try this in your mix.";
        if (!target && (id=="gain" || id=="q" || id=="slope"))
        {
            target=locate(id=="slope" ? "loCut":"bell");
            tip=id=="slope" ? "Choose Low Cut or High Cut to reveal Slope." : "Choose Bell to reveal this control.";
        }
        if (id=="plus" && editor.slotCount==26) tip="All slots are in use. Free a letter before making a copy.";
        jassert(target);
        mark=target ? target->box : Rect{};
        caption=String(t.title).toUpperCase()+"   /   "+String(step+1)+" OF "+String(int(t.steps.size()));
        title=s.title;
        explanation=s.body;
        back.setEnabled(step>0);
        next.setButtonText(step+1==int(t.steps.size()) ? "Finish" : "Next");
    }
    else
    {
        auto* target=locate(active);
        if (!target)
        {
            active=locate("slope") ? "slope" : locate("q") ? "q" : "freq";
            target=locate(active);
        }
        if (!target) return;
        mark=target->box;
        index=topicIndex(target->topic);
        describe(*target);
        pin.setButtonText(pinned ? "Unpin" : "Pin");
        pin.setToggleState(pinned,juce::dontSendNotification);
    }
    const bool illustration=!guided && active=="q" && displayedFilter==ParamIDs::Bell;
    const int w=378, h=illustration ? 294 : 222;
    const int x=juce::jlimit(14,getWidth()-w-14,mark.getCentreX()-w/2);
    int y=mark.getY()-h-15;
    if (y>=6 && mark.getY()>=editor.controlPanel.getY())
        y=juce::jmin(y,editor.controlPanel.getY()-h-4);
    if (y<6) y=mark.getBottom()+15;
    if (y+h>getHeight()-6)
    {
        const int right=mark.getRight()+15;
        const int side=right+w<getWidth()-6 ? right : mark.getX()-w-15;
        card={juce::jlimit(12,getWidth()-w-12,side), (getHeight()-h)/2,w,h};
    }
    else card={x,y,w,h};
    if (guided && editor.osPanel.isVisible())
    {
        // Keep both the factor and the delay visible in the smallest editor.
        const auto box=editor.osPanel.box();
        card={box.getX()-w-16,box.getCentreY()-h/2,w,h};
    }
    const int l=card.getX(), r=card.getRight(), top=card.getY(), bottom=card.getBottom();
    dismiss.setBounds(r-41,top+10,27,25);
    pin.setBounds(r-108,top+10,59,25);
    manual.setBounds(l+17,bottom-45,112,31);
    show.setBounds(r-123,bottom-45,106,31);
    back.setBounds(r-179,bottom-45,72,31);
    next.setBounds(r-99,bottom-45,82,31);
    demo.setVisible(illustration);
    demo.setBounds(l+65,top+169,194,24);
    setTitle(title);
    setDescription(explanation);
    setHelpText(tip);
}

void HelpOverlay::resized()
{
    if (!isVisible() || getWidth()<700 || getHeight()<320) return;
    const bool guide = mode==Mode::guide;
    const bool reading = mode==Mode::document;
    document.setVisible(reading);
    exitButton.setBounds(editor.aboutButton.getBounds());
    exitButton.setVisible(true);
    dismiss.setVisible(true);
    quickButton.setVisible(guide);
    search.setVisible(guide);
    sidebar.setVisible(guide);
    reader.setVisible(guide);
    manual.setVisible(!guide && !reading);
    pin.setVisible(mode==Mode::quick);
    back.setVisible(mode==Mode::tour || reading);
    next.setVisible(mode==Mode::tour);
    show.setVisible(mode!=Mode::tour && !reading);
    if (guide) demo.setVisible(false);
    manual.setToggleState(mode==Mode::quick,juce::dontSendNotification);
    show.setToggleState(guide,juce::dontSendNotification);
    next.setToggleState(true,juce::dontSendNotification);
    if (reading)
    {
        card = getLocalBounds().reduced(10).withTop(49);
        mark = {};
        back.setEnabled(true);
        back.setBounds(card.getX()+12, card.getY()+10, 78, 30);
        dismiss.setBounds(card.getRight()-43, card.getY()+10, 30, 30);
        document.setBounds(card.reduced(12).withTop(card.getY()+49));
    }
    else if (guide) layoutGuide();
    else layoutCard();
    repaint();
}

void HelpOverlay::lookAndFeelChanged()
{
    const auto& p=editor.laf.colours();
    search.setTextToShowWhenEmpty("Search a control or task, e.g. ringing",p.muted);
    for (auto* view : {&reader,&sidebar})
        view->getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId,p.muted);
    contents.repaint();
    article.repaint();
    repaint();
}

void HelpOverlay::drawCredits(juce::Graphics& g, int y, bool compact)
{
    const auto& p = editor.laf.colours();
    const int w = article.getWidth() - 44;
    g.setColour(p.edge);
    g.drawHorizontalLine(y, 22.f, float(w+22));
    const int top = y + (compact ? 8 : 10);
    text(g, {22,top,105,22}, "SuzEQ " JucePlugin_VersionString, p.ink, 16, true);
    text(g, {132,top,w-110,22}, credit, p.muted, 14.5f);
    const int logoY = compact ? 214 : 337;
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImageWithin(vstMark, 22, logoY, 70, compact ? 41 : 45, juce::RectanglePlacement::centred);
    text(g, compact ? Rect{22,193,w,21} : Rect{22,top+22,w,34},
         rights, p.ink, compact ? 13.5f : 14.5f, false, compact ? 1 : 2);
    text(g, {104,logoY,w-82,22}, pluginFormat, p.ink, 15.f, true);
    text(g, {104,logoY+22,w-82,19}, trademark, p.muted, 13.5f);
}

void HelpOverlay::drawArticle(juce::Graphics& g)
{
    const auto& p=editor.laf.colours();
    const int w=article.getWidth()-44;
    if (index<0)
    {
        text(g,{22,24,w,30},"No matching topics",p.ink,23,true);
        text(g,{22,60,w,32},"Try a shorter search, or press Escape to clear it.",p.muted,16);
        return;
    }
    auto& t=topic();
    const bool about = String(t.id) == "about";
    const bool compact = about && reader.getHeight() < normalHeight;
    text(g,{22,compact ? 3 : 10,w-120,18},String(t.group).toUpperCase()+"    /    "+String(int(t.steps.size()))+" STEPS",p.readable(p.accent,p.surface),13,true);
    text(g,{22,compact ? 19 : 30,w-(about ? 164 : 120),29},t.title,p.ink,24,true);
    text(g,{22,compact ? 45 : 60,w,compact ? 20 : 39},t.intro,p.ink,15,false,2);
    g.setColour(p.edge);
    g.drawHorizontalLine(compact ? 67 : 104,22.f,float(w+22));
    int y=compact ? 70 : 111, n=0;
    for (auto& s : t.steps)
    {
        g.setColour(p.edge);
        g.drawEllipse(22.f,float(y+9),25,25,1.3f);
        text(g,{22,y+9,25,25},String(++n),p.readable(p.accent,p.surface),14,true,1,juce::Justification::centred);
        text(g,{60,y,w-38,19},s.title,p.ink,16,true);
        text(g,{60,y+18,w-38,compact ? 28 : 36},s.body,p.muted,compact ? 13.5f : 14.5f,false,2,juce::Justification::topLeft);
        y+=compact ? (n==1 ? 40 : 50) : 58;
    }
    if (about) drawCredits(g, y, compact);
    else text(g,{22,y,w,37},"Tip    "+String(t.tip),p.ink,14.5f,false,2);
}

void HelpOverlay::drawDemo(juce::Graphics& g)
{
    const auto& p=editor.laf.colours();
    const int x=card.getX()+17,y=card.getY()+122;
    g.setColour(p.panel);
    g.fillRoundedRectangle(float(x),float(y),344,74,5);
    for (double q : {1.1,demo.getValue()})
    {
        juce::Path curve;
        for (int i=0;i<=320;++i)
        {
            const double k=(i-160)*q/66.;
            const float px=float(x+i+12), py=float(y+42)-float(33.*std::exp(-k*k));
            if (i==0) curve.startNewSubPath(px,py);
            else curve.lineTo(px,py);
        }
        g.setColour(q==demo.getValue()?p.accent:p.muted.withAlpha(.6f));
        g.strokePath(curve,juce::PathStrokeType(1.8f));
    }
    text(g,{x+7,y+47,42,24},"Wide",p.muted,13);
    text(g,{x+246,y+47,52,24},"Narrow",p.muted,13);
    text(g,{x+294,y+47,49,24},"Q "+String(demo.getValue(),2),p.ink,13,true);
}

void HelpOverlay::paint(juce::Graphics& g)
{
    const auto& p=editor.laf.colours();
    g.setColour(juce::Colours::black.withAlpha(.30f));
    {
        juce::Graphics::ScopedSaveState save(g);
        if (!mark.isEmpty()) g.excludeClipRegion(mark);
        g.fillAll();
    }
    if(mode==Mode::tour)
    {
        const String id=topic().steps[size_t(step)].target;
        if(id.startsWith("example"))
        {
            g.setColour(p.panel);g.fillRoundedRectangle(mark.toFloat(),5);
            auto area=mark.reduced(6);
            const auto ink=p.ink;
            for(String label:{"Stereo","Mid","Side","Solo"})
            {
                auto box=area.removeFromLeft(label=="Stereo"?66:label=="Solo"?area.getWidth():51);
                const bool on=id=="example"+label;
                g.setColour(on?p.accent:p.surface);g.fillRoundedRectangle(box.toFloat(),4);
                text(g,box,label,on?p.selected:ink,13,true,1,juce::Justification::centred);
                area.removeFromLeft(4);
            }
        }
    }
    if (!mark.isEmpty())
    {
        g.setColour(p.accent);
        g.drawRoundedRectangle(mark.toFloat().expanded(2).getIntersection(getLocalBounds().toFloat().reduced(1)),5,2);
    }
    g.setColour(p.surface);
    g.fillRoundedRectangle(card.toFloat(),8);
    g.setColour(p.edge.interpolatedWith(p.ink,.22f));
    g.drawRoundedRectangle(card.toFloat(),8,1);
    const int l=card.getX()+17, y=card.getY(), w=card.getWidth()-34;
    if (mode==Mode::document)
    {
        text(g,{l+87,y+5,w-140,40},document.getTitle(),p.ink,19,true);
        return;
    }
    if (mode==Mode::guide)
    {
        text(g,{l,y+5,158,28},"User Guide",p.ink,20,true);
        text(g,{l,y+31,145,18},String(JucePlugin_Name)=="SuzEQ" ? "SuzEQ  /  v" SUZEQ_DISPLAY_VERSION : JucePlugin_Name,p.muted,12);
        text(g,{177,y+12,55,32},"Search",p.ink,14,true);
        g.setColour(p.edge);
        g.drawHorizontalLine(y+56,float(card.getX()),float(card.getRight()));
        g.drawVerticalLine(card.getX()+248,float(y+56),float(card.getBottom()));
        return;
    }
    if (mode==Mode::tour)
    {
        const auto start=float(l), end=float(l+w), line=float(y+36);
        g.setColour(p.edge);
        g.drawLine(start,line,end,line,2);
        g.setColour(p.accent);
        g.drawLine(start,line,start+float(w*(step+1))/float(topic().steps.size()),line,2);
    }
    text(g,{l,y+10,w-(mode==Mode::tour?32:100),24},caption,p.readable(p.accent,p.surface),13,true);
    text(g,{l,y+39,w,26},title,p.ink,21,true);
    text(g,{l,y+68,w,53},explanation,p.ink,15.5f,false,3,juce::Justification::topLeft);
    if (demo.isVisible()) drawDemo(g);
    text(g,{l,card.getBottom()-94,w,43},tip,p.muted,14,false,3);
}
