#pragma once

namespace BandDrag
{
using namespace juce;
struct Fixture
{
    Processor p;
    Component host;
    std::unique_ptr<AudioProcessorEditor> editor;
    EQGraphComponent& graph;
    BandControlPanel& strip;

    Fixture() : editor(open()), graph(child<EQGraphComponent>(*editor)), strip(child<BandControlPanel>(*editor))
    {
        host.setSize(5200,3100);
        host.setVisible(true);
        host.addAndMakeVisible(*editor);
        editor->setSize(912,380);
        click(*editor,"Snapshots");
    }

    AudioProcessorEditor* open()
    {
        p.prepareToPlay(48000,64);
        set(p,"b11_freq",1000);
        return p.createEditor();
    }

    BandNode& node(int index)
    {
        for (auto* c:graph.getChildren())
            if (auto* b=dynamic_cast<BandNode*>(c); b && b->getBandIndex()==index && b->isVisible()) return *b;
        throw std::runtime_error("missing drag target");
    }

    BandNode& hit(Point<int> pos)
    {
        auto* b=dynamic_cast<BandNode*>(host.getComponentAt(host.getLocalPoint(&graph,pos)));
        require(b!=nullptr,"band missed");
        return *b;
    }

    Point<int> centre(int i) {return node(i).getBounds().getCentre();}

    // Resolve the target once, like mouse capture. Recompute local coordinates
    // for every event because the node itself moves under the cursor.
    void drag(Point<int> start,std::initializer_list<Point<int>> deltas,bool shift=false,
              std::function<void()> during={}, bool closeEditor=false)
    {
        auto& b=hit(start);
        const auto origin=b.getLocalPoint(&graph,start).toFloat();
        auto now=Time::getCurrentTime();
        auto event=[&](Point<int> delta,bool down)
        {
            auto pos=b.getLocalPoint(&graph,start+delta).toFloat();
            int flags=(down?ModifierKeys::leftButtonModifier:0)|(shift?ModifierKeys::shiftModifier:0);
            return MouseEvent(Desktop::getInstance().getMainMouseSource(),pos,ModifierKeys(flags),
                              1,0,0,0,0,&b,&b,now,origin,now,1,delta!=Point<int>{});
        };
        b.mouseDown(event({},true));
        Point<int> last;
        for (auto delta:deltas)
        {
            last=delta;
            b.mouseDrag(event(delta,true));
            if (during) during();
        }
        if (closeEditor) { editor.reset(); return; }
        b.mouseUp(event(last,false));
    }
};

struct Watch : GestureCounter
{
    RangedAudioParameter* param;
    explicit Watch(Processor& p,const char* id) : param(p.getAPVTS().getParameter(id)) {param->addListener(this);}
    ~Watch() override {param->removeListener(this);}
    bool silent() const {return starts==0 && changes==0 && ends==0;}
    bool gesture() const {return starts==1 && changes>0 && ends==1;}
    float value() const {return param->convertFrom0to1(param->getValue());}
};

void targets()
{
    Fixture f;
    set(f.p,"b12_on",1);
    set(f.p,"b12_freq",1200);
    f.graph.resized();
    int hits=0;
    for (int w : {912,940,1031,1600})
    for (bool panel : {false,true})
    {
        f.editor->setSize(w,380);
        if (child<SnapshotPanel>(*f.editor).isVisible()!=panel) click(*f.editor,"Snapshots");
        for (float scale : {1.f,1.25f,1.5f,1.75f,2.f,2.25f,2.5f,3.f})
        {
            f.editor->setScaleFactor(scale);
            for (int i : {11,12})
            {
                f.graph.setActiveBand(23-i);
                for (int dx : {-4,0,4})
                {
                    require(f.hit(f.centre(i).translated(dx,0)).getBandIndex()==i,"neighbour stole band hit");
                    ++hits;
                }
            }
        }
    }
    f.editor->setScaleFactor(1);
    f.editor->setSize(912,380);
    auto a=f.centre(11), b=f.centre(12);
    require(b.x-a.x==16,"overlap fixture");
    f.graph.setActiveBand(12); // A second click on the selected number toggles bypass.
    for (int i : {11,12})
    {
        click(f.strip,String(i+1));
        require(f.hit(a.translated(8,0)).getBandIndex()==i,"equal distance did not prefer selection");
    }
    Watch left(f.p,"b11_gain"), right(f.p,"b12_gain");
    f.drag(a,{{0,-10}});
    require(left.gesture() && left.value()>0 && right.silent() && f.strip.getSelectedBand()==11,
            "wrong band received gain automation");

    for (int i=0;i<24;++i)
    {
        auto prefix="b"+std::to_string(i)+"_";
        set(f.p,(prefix+"on").c_str(),1);
        set(f.p,(prefix+"freq").c_str(),1000);
        set(f.p,(prefix+"gain").c_str(),0);
    }
    f.graph.resized();
    for (int i=0;i<24;++i)
    {
        click(f.strip,String(i+1));
        require(f.hit(f.centre(i)).getBandIndex()==i,"stacked node stole selection");
    }
    set(f.p,"b23_on",0);
    f.graph.resized();
    require(f.hit(a).getBandIndex()!=23,"hidden band won");
    std::cout<<"PASS "<<hits<<" scaled band hits, nearest centre, midpoint, 24 stacked bands, hidden band and drag\n";
}

void playback()
{
    LiveChecks::Playing head;
    Fixture f;
    set(f.p,"b11_gain",3);
    f.p.setPlayHead(&head);
    MidiBuffer midi;
    Buffer block(2,64);
    block.clear();
    f.p.processBlock(block,midi);
    set(f.p,"b11_gain",24);
    f.graph.resized();
    auto start=f.centre(11);
    start.y=jmax(3,start.y);
    Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
    int step=0;
    f.drag(start,{{-2,0},{-6,0},{-10,0}},false,[&]
    {
        require(std::abs(gain.value()-(24-step))<.001,"drag overwrote incoming gain automation");
        set(f.p,"b11_gain",float(24-++step));
    });
    require(freq.gesture() && freq.value()<1000 && gain.starts==0 && gain.ends==0 && gain.changes==3,
            "unexpected gesture during playback");
    Processor restored;
    LiveChecks::roundTrip(f.p,restored);
    require(std::abs(LiveChecks::gain(restored)-3)<.001 &&
            std::abs(restored.getAPVTS().getRawParameterValue("b11_freq")->load()-freq.value())<.01,
            "saved automation or lost manual frequency");
    f.p.setPlayHead(nullptr);
    std::cout<<"PASS incoming gain automation during frequency drag, saved manual frequency and original gain\n";
}

void rangeProtection()
{
    Fixture f;
    LayoutAudit::settle();
    int checks=0;
    for (int type : {0,3,4,7})
    for (float db : {-30.f,-24.f,-12.01f,12.01f,24.f,30.f})
    for (bool fine : {false,true})
    {
        set(f.p,"b11_type",float(type));
        set(f.p,"b11_gain",db);
        set(f.p,"b11_freq",1000);
        f.graph.resized();
        auto pos=f.centre(11);
        pos.y=jlimit(3,f.graph.getHeight()-4,pos.y);
        Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
        auto before=gain.param->getValue();
        int dy=db>0 ? 1 : -1;
        f.drag(pos,{{2,dy},{4,0},{9,-dy},{12,50*dy}},fine,[&]
        {
            require(gain.param->getValue()==before && gain.silent(),"drag clamped an off-scale gain");
        });
        require(freq.gesture() && freq.value()>1000,"protected gain also blocked frequency");
        ++checks;
    }

    // Automation may cross the edge between the last paint and mouse-down,
    // or after a frequency gesture has begun. Never seize that automation.
    for (bool beforeDown : {false,true})
    {
        set(f.p,"b11_gain",0);
        f.graph.resized();
        if (beforeDown) set(f.p,"b11_gain",24);
        Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
        int step=0;
        f.drag(f.centre(11),{{1,0},{3,1},{5,2}},false,[&]
        {
            if (step==0 && !beforeDown) set(f.p,"b11_gain",24);
            if (step==1)
            {
                require(std::abs(gain.value()-24)<.001,"clipped incoming automation");
                set(f.p,"b11_gain",3);
            }
            ++step;
        });
        require(freq.gesture() && !gain.starts && !gain.ends && std::abs(gain.value()-3)<.001,
                "gain protection lost before release");
    }

    // Both endpoints of the visible range must remain editable, including
    // the first drag immediately after widening the display.
    for (int range : {12,30})
    {
        if (range==30) click(*f.editor,juce::String::charToString(0xb1)+"12 dB");
        for (float db : {-float(range),float(range),-24.f,24.f})
        {
            if (std::abs(db)>range) continue;
            set(f.p,"b11_type",0);
            set(f.p,"b11_gain",db);
            f.graph.resized();
            auto pos=f.centre(11);
            pos.y=jlimit(3,f.graph.getHeight()-4,pos.y);
            Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
            f.drag(pos,{{0,db>0?3:-3}});
            require(freq.silent() && gain.gesture() && std::abs(gain.value())<std::abs(db),
                    "visible gain was locked");
        }
    }
    std::cout<<"PASS "<<checks<<" protected off-scale drags, both limits editable, wide range restored\n";
}

void rapidEdits()
{
    Fixture f;
    LayoutAudit::settle();
    set(f.p,"b11_gain",3);
    f.graph.resized();
    Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
    // No timer tick between edits. Each new drag must start from the last
    // parameter value, even if a host edit arrived since the previous paint.
    f.drag(f.centre(11),{{8,-8}});
    auto hz=freq.value(), db=gain.value();
    f.drag(f.centre(11),{{2,-2}});
    require(freq.value()>hz && gain.value()>db,"second drag jumped to an old value");
    set(f.p,"b11_gain",9);
    set(f.p,"b11_freq",2000);
    f.drag(f.centre(11),{{2,-2}});
    require(freq.value()>2000 && gain.value()>9,"drag used stale automation");
    require(freq.starts==3 && freq.ends==3 && gain.starts==3 && gain.ends==3,"rapid gestures");

    set(f.p,"b11_gain",-24);
    f.graph.resized();
    auto pos=f.centre(11);
    pos.y=f.graph.getHeight()-3;
    auto& node=f.hit(pos);
    Watch resetGain(f.p,"b11_gain"), resetFreq(f.p,"b11_freq");
    auto now=Time::getCurrentTime();
    auto local=node.getLocalPoint(&f.graph,pos).toFloat();
    node.mouseDoubleClick(MouseEvent(Desktop::getInstance().getMainMouseSource(),local,ModifierKeys(),
                                     1,0,0,0,0,&node,&node,now,local,now,2,false));
    require(resetFreq.silent() && resetGain.gesture() && std::abs(resetGain.value())<.001,"explicit reset");
    f.drag(f.centre(11),{{0,-2}});
    require(resetFreq.silent() && resetGain.value()>0 && resetGain.value()<1,"drag after reset");
    std::cout<<"PASS consecutive drags, latest host values, off-scale reset and immediate edit\n";
}

void lifetime()
{
    Fixture f;
    set(f.p,"b11_gain",-24);
    f.graph.resized();
    auto start=f.centre(11);
    start.y=jmin(f.graph.getHeight()-3,start.y);
    f.drag(start,{{-1,0},{-12,0}});
    require(f.p.getAPVTS().getRawParameterValue("b11_freq")->load()<1000,"missing frequency edit");
    f.editor->keyPressed(KeyPress('z',ModifierKeys::commandModifier,0));
    require(std::abs(f.p.getAPVTS().getRawParameterValue("b11_freq")->load()-1000)<.01 &&
            std::abs(LiveChecks::gain(f.p)+24)<.001,"frequency drag undo");
    set(f.p,"b11_gain",0);
    f.graph.resized();
    Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
    f.drag(f.centre(11),{{8,0},{12,0}},false,{},true);
    require(gain.silent() && freq.gesture(),"closing editor left a gesture open");
    std::cout<<"PASS horizontal undo and editor closure mid-drag\n";
}

void axes()
{
    playback();
    lifetime();
    rangeProtection();
    rapidEdits();
    Fixture f;
    int checks=0;
    for (int type=0;type<8;++type)
    for (float db : {-30.f,-24.f,-12.f,-3.f,0.f,3.f,12.f,24.f,30.f})
    for (bool fine : {false,true})
    {
        set(f.p,"b11_type",float(type));
        set(f.p,"b11_freq",1000);
        set(f.p,"b11_gain",db);
        f.graph.resized();
        auto pos=f.centre(11);
        pos.y=jlimit(2,f.graph.getHeight()-3,pos.y);
        Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
        auto before=gain.param->getValue();
        f.drag(pos,{{2,0},{5,0},{10,0}},fine);
        require(gain.param->getValue()==before && gain.silent(),"horizontal drag touched gain");
        require(freq.gesture() && std::abs(freq.value()-1000*std::pow(10.,(fine?1.:10.)*3/f.graph.getWidth()))<.02,
                "frequency drag or Shift precision");
        ++checks;
    }
    set(f.p,"b11_type",0);
    set(f.p,"b11_gain",3);
    set(f.p,"b11_freq",1000);
    f.graph.resized();
    {
        Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
        f.drag(f.centre(11),{});
        require(freq.silent() && gain.silent(),"click wrote automation");
        f.drag(f.centre(11),{{0,-5},{0,-10}});
        require(freq.silent() && gain.gesture() && gain.value()>3,"vertical drag touched frequency");
    }
    f.graph.resized();
    auto old=LiveChecks::gain(f.p);
    Watch gain(f.p,"b11_gain"), freq(f.p,"b11_freq");
    f.drag(f.centre(11),{{4,0},{8,-5},{12,-5},{15,0}});
    require(gain.gesture() && freq.gesture() && gain.value()==old && freq.value()>1000,"two-axis return");
    std::cout<<"PASS "<<checks<<" horizontal drags, 8 types, Shift, click, vertical and diagonal gestures\n";
}
}
