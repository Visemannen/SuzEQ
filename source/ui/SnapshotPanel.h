#pragma once
#include "LookAndFeel.h"
#include "../SnapshotSet.h"
#include "DisplayCurve.h"

#include "KeyboardNavigation.h"
#include "SnapshotActions.h"

class SnapshotPanel final : public juce::Component
{
    using Tag = SuzEQ::SnapshotSet::Tag;
    static juce::String colorName(Tag tag)
    {
        static constexpr const char* names[] = {"None","Coral","Gold","Mint","Blue","Violet"};
        return names[int(tag)];
    }
    static juce::Colour color(Tag tag)
    {
        static constexpr juce::uint32 colors[] = {0,0xfffc796e,0xffedb441,0xff35c49b,0xff599df6,0xffb18bf1};
        return juce::Colour(colors[int(tag)]);
    }
    struct Swatch final : SuzEQ::EditorButton
    {
        Tag tag=Tag::none;
        void paintButton(juce::Graphics& g,bool hover,bool down) override
        {
            const auto& p=SuzEQLookAndFeel::of(*this);
            g.setColour(color(tag));
            g.fillEllipse(getLocalBounds().toFloat().reduced(5));
            if (hover || down || hasKeyboardFocus(false))
            {
                g.setColour(p.ink);
                g.drawEllipse(getLocalBounds().toFloat().reduced(2),1.6f);
            }
        }
    };
    struct List final : juce::Viewport
    {
        void focusGained(FocusChangeType cause) override { Viewport::focusGained(cause); repaint(); }
        void focusLost(FocusChangeType cause) override { Viewport::focusLost(cause); repaint(); }
        void paintOverChildren(juce::Graphics& g) override
        {
            Viewport::paintOverChildren(g);
            if (hasKeyboardFocus(false))
            {
                g.setColour(SuzEQLookAndFeel::of(*this).accent);
                g.drawRect(getLocalBounds(),2);
            }
        }
    };
    struct Row final : SuzEQ::EditorButton
    {
        void focusOfChildComponentChanged(FocusChangeType cause) override
        {
            TextButton::focusOfChildComponentChanged(cause);
            if (cause==focusChangedByTabKey && hasKeyboardFocus(true)) SuzEQ::revealRow(*this);
        }
        struct Action final : SuzEQ::EditorButton
        {
            int direction=0;
            void paintButton(juce::Graphics& g,bool hover,bool down) override
            {
                if (!direction) { TextButton::paintButton(g,hover,down); return; }
                getLookAndFeel().drawButtonBackground(g,*this,findColour(buttonColourId),hover,down);
                const auto& p=SuzEQLookAndFeel::of(*this);
                g.setColour(p.ink.withAlpha(isEnabled()?1.f:.32f));
                const auto c=getLocalBounds().toFloat().getCentre();
                const float end=c.y+6.f*direction;
                juce::Path arrow;
                arrow.startNewSubPath(c.x,c.y-6.f*direction);
                arrow.lineTo(c.x,end);
                arrow.startNewSubPath(c.x-5.f,c.y+direction);
                arrow.lineTo(c.x,end);
                arrow.lineTo(c.x+5.f,c.y+direction);
                g.strokePath(arrow,juce::PathStrokeType(1.7f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
            }
        };
        std::array<Action,2> assign;
        Row()
        {
            for (int i=0;i<2;++i)
            {
                assign[size_t(i)].setButtonText(juce::String(i+1));
                addAndMakeVisible(assign[size_t(i)]);
            }
        }
        void resized() override
        {
            for (int i=0;i<2;++i) assign[size_t(i)].setBounds(getWidth()-60+i*31,12,28,28);
        }
        juce::String title, origin;
        juce::Path curve;
        bool locked = false, playing = false, managing = false;
        Tag tag=Tag::none;
        int position=0;
        char id() const { return char(getButtonText()[0]); }
        void configure(bool edit, bool marked, int count)
        {
            managing=edit;
            setToggleState(edit ? marked : playing,juce::dontSendNotification);
            auto description=getName()+(playing ? ", active" : "")+(locked ? ", locked" : "");
            if (tag!=Tag::none) description+=", "+colorName(tag);
            setTitle(edit ? (marked ? "Deselect " : "Select ")+description : description);
            setTooltip(edit ? getTitle() : title+" / "+origin);
            for (int i=0;i<2;++i)
            {
                auto& b=assign[size_t(i)];
                const auto action=edit ? "Move "+getButtonText()+(i==0?" up":" down")
                                       : "Assign "+getButtonText()+" to slot "+juce::String(i+1);
                b.direction=edit ? (i==0?-1:1) : 0;
                b.setButtonText(edit ? juce::String(i==0?"Up":"Down") : juce::String(i+1));
                b.setToggleState(!edit && assigned[size_t(i)],juce::dontSendNotification);
                b.setEnabled(edit ? (i==0 ? position>0 : position<count-1) : !assigned[size_t(1-i)]);
                b.setName(action);
                b.setTitle(action);
                b.setTooltip(edit || b.isEnabled() ? action : "Already in the other slot");
            }
            repaint();
        }
        std::array<bool,2> assigned{};
        void plot(const juce::ValueTree& sound, double rate)
        {
            curve.clear();
            const int lanes=SuzEQ::BandChannels::read(sound)?2:1;
            for (int lane=1;lane<=lanes;++lane)
            {
                auto response=SuzEQ::DisplayCurve::fromSound(sound,rate,lane);
                response.sample(63.f,true);
                for (size_t i=0;i<response.x.size();++i)
                {
                    const float y=juce::jlimit(-17.f,17.f,float(-response.db[i]*2.2));
                    if (i==0) curve.startNewSubPath(0,y);
                    else curve.lineTo(response.x[i],y);
                }
            }
        }

        void paintButton(juce::Graphics& g, bool hover, bool down) override
        {
            const auto& p = SuzEQLookAndFeel::of(*this);
            const auto colour = getToggleState() ? p.accent : p.ink;
            const int w = getWidth();
            g.setColour(p.edge);
            g.fillRect(0,0,w,1);
            if (hover || down || hasKeyboardFocus(false))
            {
                g.setColour(colour.withAlpha(.10f));
                g.fillAll();
            }
            if (hasKeyboardFocus(false))
            {
                g.setColour(p.accent);
                g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.f),4.f,2.f);
            }
            if (managing)
            {
                if (getToggleState())
                {
                    g.setColour(p.accent.withAlpha(.09f));
                    g.fillRect(0,1,w,getHeight()-1);
                    g.setColour(p.accent);
                    g.fillRoundedRectangle(3,17,18,18,4);
                    g.setColour(p.selected);
                    g.drawLine(7,26,11,30,2);
                    g.drawLine(11,30,17,22,2);
                }
                else
                {
                    g.setColour(p.muted);
                    g.drawRoundedRectangle(3,17,18,18,4,1.3f);
                }
            }
            const int x=managing ? 28 : 1;
            g.setColour(playing ? p.accent : p.panel);
            g.fillRoundedRectangle(float(x),11,30,30,4);
            g.setColour(playing ? p.selected : p.ink);
            g.setFont(juce::FontOptions(15.f,juce::Font::bold));
            g.drawText(getButtonText(),x,11,30,30,juce::Justification::centred);
            if (tag!=Tag::none)
            {
                g.setColour(color(tag));
                g.fillRoundedRectangle(float(x),43,30,4,2);
            }
            g.setColour(p.ink);
            if (managing)
            {
                g.drawText(title,65,6,w-129,21,juce::Justification::centredLeft);
                g.setFont(juce::FontOptions(12.f));
                const auto bg=hover || down || hasKeyboardFocus(false) ? p.surface.overlaidWith(colour.withAlpha(.1f)) : p.surface;
                g.setColour(p.readable(playing ? p.accent : p.muted,bg));
                juce::String detail=playing ? "Playing" : "";
                if (locked) detail+=playing ? "  /  Locked" : "Locked";
                if (tag!=Tag::none) detail+=(detail.isEmpty()?juce::String():"  /  ")+colorName(tag);
                g.drawText(detail.isEmpty()?origin:detail,65,26,w-129,19,juce::Justification::centredLeft);
                return;
            }
            g.drawText(title,37,6,w-149,21,juce::Justification::centredLeft);
            g.strokePath(curve,juce::PathStrokeType(1.5f),
                         juce::AffineTransform::scale(.7f,1.f).translated(float(w-110),26.f));
            g.setColour(p.muted);
            g.setFont(juce::FontOptions(12.f));
            g.drawText((locked ? "Locked  " : "") + origin,37,26,w-149,19,juce::Justification::centredLeft);
        }
    };
    juce::Component rows;
    std::array<Row,26> entries;
    List list;
    struct PairButton : SuzEQ::EditorButton
    {
        juce::String subtitle;
        void paintButton(juce::Graphics& g,bool hover,bool down) override
        {
            const auto& p=SuzEQLookAndFeel::of(*this);
            getLookAndFeel().drawButtonBackground(g,*this,findColour(buttonColourId),hover,down);
            g.setColour(getToggleState()?p.selected:p.ink);
            g.setFont(juce::FontOptions(13.f,juce::Font::bold));
            g.drawText(getButtonText(),8,1,getWidth()-15,18,juce::Justification::centredLeft);
            g.setColour(getToggleState()?p.selected:p.muted);
            g.setFont(juce::FontOptions(12.f));
            g.drawText(subtitle,8,18,getWidth()-15,17,juce::Justification::centredLeft);
        }
    };
    struct PairRow : juce::Component
    {
        void focusOfChildComponentChanged(FocusChangeType cause) override
        {
            if (cause==focusChangedByTabKey && hasKeyboardFocus(true)) SuzEQ::revealRow(*this);
        }
        PairButton recall;
        SuzEQ::EditorButton pin, rename{"Edit"}, remove{"x"};
        juce::String key;
        PairRow()
        {
            addAndMakeVisible(recall);
            for (auto* b : {&pin,&rename,&remove}) addAndMakeVisible(*b);
        }
        void resized() override
        {
            auto area=getLocalBounds().reduced(0,3);
            pin.setBounds(area.removeFromRight(55));
            if (rename.isVisible())
            {
                remove.setBounds(area.removeFromRight(29).reduced(2,0));
                rename.setBounds(area.removeFromRight(42).reduced(2,0));
            }
            recall.setBounds(area.withTrimmedRight(4));
        }
    };
    juce::Component pairRows;
    std::vector<std::unique_ptr<PairRow>> pairs;
    List pairList;
    juce::Label question;
    SuzEQ::EditorButton cancel{"Cancel"};
    std::array<SuzEQ::EditorButton,3> replace;
    juce::String pending;
    std::array<juce::String,3> previousPins;
    int pairCount=0, pinCount=0;
    bool pairsOpen=false;
    juce::String currentPair;
    bool editing=false;
    int count = 0;
    bool organizing=false, choosingColor=false;
    juce::String selection;
    SuzEQ::EditorButton actions{"Actions..."}, clearSelection{"Clear"}, none{"None"}, back{"Back"};
    SnapshotActions flyout;
    std::array<Swatch,5> swatches;
    void updateTools()
    {
        const bool picking=organizing && choosingColor;
        actions.setVisible(organizing && !picking);
        clearSelection.setVisible(organizing && !picking);
        clearSelection.setEnabled(selection.isNotEmpty());
        actions.setEnabled(selection.isNotEmpty());
        none.setVisible(picking);
        back.setVisible(picking);
        for (auto& b:swatches) b.setVisible(picking);
        repaint();
    }
    void setManaging(bool enabled)
    {
        flyout.setVisible(false);
        actions.setToggleState(false,juce::dontSendNotification);
        organizing=enabled;
        choosingColor=false;
        selection.clear();
        organize.setButtonText(enabled?"Done":"Manage");
        organize.setTitle(enabled?"Done managing snapshots":"Manage snapshots");
        organize.setTooltip(enabled?"Return to listening":"Select, move or color snapshots without switching sounds");
        for (auto& r:entries) if (r.isVisible()) r.configure(enabled,false,count);
        updateVisibility();
    }
    void pickColor(bool enable)
    {
        choosingColor=enable;
        updateTools();
        if (getPeer() && isShowing())
        {
            if (enable) swatches.front().grabKeyboardFocus();
            else if (actions.isEnabled()) actions.grabKeyboardFocus();
        }
    }
    void applyColor(Tag tag)
    {
        const auto ids=selection;
        pickColor(false);
        if (ids.isNotEmpty()) changeColor(ids,tag);
    }
    void rowClicked(Row& row)
    {
        if (!organizing) { select(row.id()); return; }
        if (choosingColor) pickColor(false);
        const bool marked=selection.containsChar(row.id());
        if (marked) selection=selection.removeCharacters(row.getButtonText());
        else selection+=row.getButtonText();
        row.configure(true,!marked,count);
        updateTools();
    }
    void rowAction(Row& row,int i)
    {
        if (!organizing) { assign(i,row.id()); return; }
        if (choosingColor) pickColor(false);
        if (!move(row.id(),i==0?-1:1)) return;
        if (getPeer() && isShowing())
        {
            auto& target=row.assign[size_t(i)];
            if (target.isEnabled()) target.grabKeyboardFocus();
            else row.grabKeyboardFocus();
        }
        SuzEQ::revealRow(row);
    }
public:
    SuzEQ::EditorButton organize{"Manage"};
    std::function<void(SnapshotActions&,const juce::String&)> openActions;
    std::function<bool(juce::String,SuzEQ::SnapshotSet::Group,unsigned)> editGroup;
    std::function<bool(char,int)> move;
    std::function<void(juce::String,Tag)> changeColor;
    bool isManaging() const { return organizing; }
    void endManaging() { if (organizing) setManaging(false); }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (!organizing || key!=juce::KeyPress::escapeKey) return false;
        if (flyout.isVisible()) flyout.dismiss();
        else if (choosingColor) pickColor(false);
        else { endManaging(); organize.grabKeyboardFocus(); }
        return true;
    }
    SuzEQ::EditorButton manage{"Manage pairs"}, save{"Save pair"};
    std::function<void(int,char)> assign;
    std::function<void(juce::String)> recallPair, pinPair, renamePair, removePair;
    std::function<void(juce::String,int)> replacePin;
    void chooseReplacement(const juce::String& key,const std::array<juce::String,3>& pins)
    {
        previousPins=pins;
        pending=key;
        auto name=[](const auto& k){return k.substring(0,1)+" "+juce::String::charToString(0x2194)+" "+k.substring(1);};
        question.setText("Replace a shortcut with "+name(key)+"?\nBoth pairs will stay saved.",juce::dontSendNotification);
        for (size_t i=0;i<3;++i) replace[i].setButtonText(name(pins[i]));
        updateVisibility();
    }
    void cancelReplacement() { pending.clear(); updateVisibility(); }
    bool showingPairs() const { return pairsOpen; }
    void showPairs(bool open)
    {
        if (open) endManaging();
        pairsOpen=open;
        cancelReplacement();
        if (!open) { editing=false; manage.setButtonText("Manage pairs"); }
        resized();
        repaint();
    }
    void updateVisibility()
    {
        const bool open=showingPairs(), replacing=open && pending.isNotEmpty();
        list.setVisible(!open);
        pairList.setVisible(open && !replacing && pairCount>0);
        organize.setVisible(!open);
        for (auto* b : {&copy,&lock,&more}) b->setVisible(!open && !organizing);
        updateTools();
        manage.setVisible(open && !replacing && pairCount>0);
        save.setVisible(open && !replacing);
        question.setVisible(replacing);
        cancel.setVisible(replacing);
        for (auto& b : replace) b.setVisible(replacing);
    }
    SuzEQ::EditorButton close { "x" }, copy { "Copy to..." }, lock { "Lock" }, more { "..." };
    std::function<void(char)> select;
    SnapshotPanel()
    {
        for (auto& row : entries)
        {
            rows.addChildComponent(row);
            row.onClick = [this, &row] { rowClicked(row); };
            for (int i=0;i<2;++i)
                row.assign[size_t(i)].onClick=[this,&row,i]{ rowAction(row,i); };
        }
        list.setViewedComponent(&rows, false);
        list.setScrollBarsShown(true,false);
        list.setScrollBarThickness(9);
        addAndMakeVisible(list);
        pairList.setViewedComponent(&pairRows,false);
        pairList.setScrollBarsShown(true,false);
        pairList.setScrollBarThickness(9);
        addChildComponent(pairList);
        question.setJustificationType(juce::Justification::centred);
        addChildComponent(question);
        addChildComponent(cancel);
        cancel.onClick=[this]{ cancelReplacement(); };
        for (int i=0;i<3;++i)
        {
            auto& b=replace[size_t(i)];
            addChildComponent(b);
            b.setComponentID("replace"+juce::String(i+1));
            b.onClick=[this,i]
            {
                auto key=pending;
                cancelReplacement();
                if (key.isNotEmpty()) replacePin(key,i);
            };
        }
        for (auto* b : {&close,&copy,&lock,&more,&manage,&save,&organize,&actions,&clearSelection,&none,&back})
            addAndMakeVisible(*b);
        organize.setComponentID("organize");
        organize.onClick=[this]{ setManaging(!organizing); };
        clearSelection.setTitle("Clear selection");
        clearSelection.onClick=[this]{ setManaging(true); if (getPeer()) organize.grabKeyboardFocus(); };
        addChildComponent(flyout);
        actions.setTooltip("Set color, duplicate, lock or remove selected snapshots");
        actions.onClick=[this]
        {
            if (flyout.isVisible()) flyout.dismiss();
            else if (organizing && openActions) openActions(flyout,selection);
            actions.setToggleState(flyout.isVisible(),juce::dontSendNotification);
        };
        flyout.dismiss=[this]
        {
            flyout.setVisible(false);
            actions.setToggleState(false,juce::dontSendNotification);
            if (getPeer() && isShowing()) actions.grabKeyboardFocus();
        };
        flyout.color=[this]{ pickColor(true); };
        flyout.apply=[this](auto ids,auto op,unsigned revision)
        {
            if (!organizing || !editGroup(ids,op,revision)) return;
            if (op==SuzEQ::SnapshotSet::Group::remove)
            {
                setManaging(true);
                if (getPeer() && isShowing()) organize.grabKeyboardFocus();
            }
        };
        back.onClick=[this]{ pickColor(false); };
        none.setTitle("Remove color");
        none.onClick=[this]{ applyColor(Tag::none); };
        for (size_t i=0;i<swatches.size();++i)
        {
            auto& b=swatches[i];
            b.tag=Tag(int(i)+1);
            b.setTitle(colorName(b.tag));
            b.setName(b.getTitle());
            b.setTooltip(b.getTitle());
            b.onClick=[this,&b]{ applyColor(b.tag); };
            addChildComponent(b);
        }
        setManaging(false);
        manage.onClick=[this]{ editing=!editing;manage.setButtonText(editing?"Done":"Manage pairs");resized(); };
        showPairs(false);
        close.setTooltip("Close the side panel");
        more.setTooltip("Rename, lock or remove a snapshot");
        copy.setTooltip("Copy the current sound to another snapshot");
        lock.setTooltip("Lock or unlock editing of the current snapshot");
        save.setTooltip("Save the current comparison pair");
        manage.setTooltip("Rename or remove saved pairs");
        close.setName("Close snapshots");
        more.setName("Snapshot actions");
    }
    void refresh(const SuzEQ::SnapshotSet& state, double rate, bool reveal)
    {
        if (flyout.isVisible()) flyout.dismiss();
        if (pending.isNotEmpty() && (previousPins!=state.toolbar() || !state.saved(pending))) cancelReplacement();
        pairCount=int(state.pairs().size());
        if (pairCount==0) { editing=false; manage.setButtonText("Manage pairs"); }
        pinCount=int(std::count_if(state.toolbar().begin(),state.toolbar().end(),[](const auto& k){return k.isNotEmpty();}));
        const auto key=state.comparison();
        currentPair=key.substring(0,1)+" "+juce::String::charToString(0x2194)+" "+key.substring(1);
        while (int(pairs.size())<pairCount)
        {
            auto* r=pairs.emplace_back(std::make_unique<PairRow>()).get();
            pairRows.addChildComponent(*r);
            r->recall.onClick=[this,r]{ recallPair(r->key); };
            r->pin.onClick=[this,r]{ pinPair(r->key); };
            r->rename.onClick=[this,r]{ renamePair(r->key); };
            r->remove.onClick=[this,r]{ removePair(r->key); };
        }
        for (size_t i=0;i<pairs.size();++i)
        {
            auto& row=*pairs[i];
            row.setVisible(int(i)<pairCount);
            if (!row.isVisible()) continue;
            row.key=state.pairs()[i].key;
            const auto& pins=state.toolbar();
            const bool pinned=std::find(pins.begin(),pins.end(),row.key)!=pins.end();
            const auto desc=row.key.substring(0,1)+" "+juce::String::charToString(0x2194)+" "+row.key.substring(1);
            row.recall.setButtonText(desc);
            row.recall.subtitle=state.pairTitle(row.key);
            row.recall.setTooltip(desc+"   "+row.recall.subtitle);
            row.recall.setToggleState(row.key==state.comparison(),juce::dontSendNotification);
            row.pin.setButtonText(pinned?"Unpin":"Pin");
            row.pin.setToggleState(pinned,juce::dontSendNotification);
            row.pin.setName(row.pin.getButtonText()+" "+row.key);
            row.pin.setTooltip(row.pin.getButtonText()+" this pair in the header");
            row.remove.setTooltip("Remove this pair without deleting its snapshots");
            row.rename.setTooltip("Rename this pair");
            row.remove.setName("Remove pair "+row.key);
            row.rename.setName("Rename pair "+row.key);
        }
        save.setEnabled(!state.saved(state.comparison()));
        save.setButtonText(pairCount==0 ? "Save "+currentPair : juce::String(save.isEnabled()?"Save pair":"Saved"));
        count = state.size();
        for (auto c:selection)
            if (!state.contains(char(c))) { endManaging(); break; }
        updateVisibility();
        int selected = 0;
        // Keep the same component, curve and keyboard focus attached to a letter.
        for (int i=0;i<26;++i)
            entries[size_t(i)].setVisible(state.contains(char('A'+i)));
        for (int i=0; i<count; ++i)
        {
            const char id = state.idAt(i);
            auto& row=entries[size_t(id-'A')];
            row.position=i;
            row.setButtonText(juce::String::charToString(id));
            const bool active = state.active()==id;
            row.playing=active;
            row.assigned={state.side(0)==id,state.side(1)==id};
            row.tag=state.tag(id);
            if (active) selected = i;
            row.locked = state.locked(id);
            row.origin = state.origin(id);
            if (row.origin.isEmpty()) row.origin = "Project";
            if (state.modified(id)) row.origin += " *";
            row.title = state.name(id);
            if (row.title.isEmpty()) row.title = state.origin(id);
            if (row.title.isEmpty()) row.title = "Snapshot " + row.getButtonText();
            row.setName(row.getButtonText() + " " + row.title);
            row.configure(organizing,selection.containsChar(id),count);
            if (reveal || active) row.plot(state.sound(id), rate > 0 ? rate : 44100.);
        }
        lock.setButtonText(state.locked(state.active()) ? "Unlock" : "Lock");
        resized();
        if (organizing && list.hasKeyboardFocus(true))
        {
            for (auto& row:entries)
                if (row.isVisible() && row.hasKeyboardFocus(true)) SuzEQ::revealRow(row);
        }
        if (reveal && !organizing && list.getHeight()>=52)
        {
            int y = list.getViewPositionY();
            list.setViewPosition(0, juce::jlimit((selected+1)*52-list.getHeight(), selected*52, y));
        }
        repaint();
    }
    void resized() override
    {
        int w=getWidth(), h=getHeight();
        if (w<150 || h<130) return;
        close.setBounds(w-35,5,28,25);
        organize.setBounds(w-124,5,83,25);
        clearSelection.setBounds(w-175,h-35,61,27);
        actions.setBounds(w-108,h-35,100,27);
        flyout.setBounds(8,35,w-16,h-75);
        for (int i=0;i<int(swatches.size());++i) swatches[size_t(i)].setBounds(8+i*31,h-35,28,28);
        none.setBounds(164,h-35,52,27);
        back.setBounds(221,h-35,55,27);
        // Remember the keyboard target before JUCE clips the viewport. Without
        // row focus, preserve the current sound only if it was already in view.
        auto& view=showingPairs() ? pairList : list;
        juce::Component* anchor=nullptr;
        if (view.isVisible() && h-79 < view.getHeight())
        {
            for (auto* row : view.getViewedComponent()->getChildren())
            {
                if (row->isVisible() && row->hasKeyboardFocus(true)) { anchor=row; break; }
            }
            if (!anchor && !showingPairs())
                for (auto& row : entries)
                    if (row.isVisible() && row.playing && view.getViewArea().contains(row.getBounds()))
                        { anchor=&row; break; }
        }
        list.setBounds(8,36,w-13,h-79);
        pairList.setBounds(list.getBounds());
        const int cy=juce::jmax(82,h/2);
        question.setBounds(8,cy-47,w-16,46);
        for (int i=0;i<3;++i) replace[size_t(i)].setBounds(9+i*(w-14)/3,cy,(w-14)/3-5,28);
        cancel.setBounds(w/2-48,cy+35,96,26);
        pairRows.setSize(w-24,pairCount*44);
        for (int i=0;i<pairCount;++i)
        {
            auto& r=*pairs[size_t(i)];
            r.rename.setVisible(editing);
            r.remove.setVisible(editing);
            r.setBounds(0,i*44,w-24,44);
            r.resized();
        }
        manage.setBounds(8,h-35,132,27);
        if (pairCount==0) save.setBounds((w-144)/2,juce::jmin(124,h-40),144,29);
        else save.setBounds(146,h-35,w-154,27);
        rows.setSize(w-24, count*52);
        for (auto& row:entries)
            if (row.isVisible()) row.setBounds(0,row.position*52,w-24,52);
        if (anchor) SuzEQ::revealRow(*anchor);
        copy.setBounds(8,h-35,94,27);
        lock.setBounds(108,h-35,69,27);
        more.setBounds(183,h-35,w-191,27);
    }
    void paint(juce::Graphics& g) override
    {
        const auto& p = SuzEQLookAndFeel::of(*this);
        g.setColour(p.surface);
        g.fillRoundedRectangle(getLocalBounds().toFloat(),5);
        const bool empty=showingPairs() && pairCount==0;
        const auto summary=showingPairs()
            ? (empty ? juce::String("No saved pairs yet") : juce::String(pairCount)+" saved  /  "+juce::String(pinCount)+" pinned")
            : juce::String(count)+" of 26 slots used";
        g.setColour(p.muted);
        g.setFont(juce::FontOptions(14.f,juce::Font::bold));
        if (organizing)
        {
            for (auto& row:entries)
                if (row.isVisible() && row.playing)
                    g.drawText("Playing "+row.getButtonText(),12,5,144,25,juce::Justification::centredLeft);
            if (!choosingColor)
                g.drawText(juce::String(selection.length())+" selected",12,getHeight()-35,95,27,juce::Justification::centredLeft);
        }
        else g.drawText(summary,12,5,getWidth()-(showingPairs()?55:140),25,juce::Justification::centredLeft);
        if (empty)
        {
            g.setColour(p.ink);
            g.setFont(juce::FontOptions(15.f));
            g.drawFittedText("Save "+currentPair+" for quick access.\nYou can pin it to the top bar.",
                             10,43,getWidth()-20,save.getY()-49,juce::Justification::centred,3);
        }
    }
};
