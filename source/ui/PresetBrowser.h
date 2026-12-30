#pragma once
#include "../PresetManager.h"
#include "ChoicePanel.h"
#include "DisplayCurve.h"
#include <thread>
#include <mutex>
#include <deque>

struct BrowserChecks;
namespace SuzEQ
{
class PresetBrowser final : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
    friend struct ::BrowserChecks;
    using Text=juce::String;
    using Tree=juce::ValueTree;
    using Revision=PresetManager::Revision;
    using Rect=juce::Rectangle<int>;
    struct Preview
    {
        bool valid=false,sat=false;
        Text summary;
        juce::Path mini;
        static Preview make(const Tree& tree,double rate)
        {
            if (!tree.isValid()) return {};
            auto curve=DisplayCurve::fromSound(tree,rate);
            Preview p;
            p.valid=true;
            p.sat=value(tree,"sat_on")>=.5f;
            p.summary=Text(int(curve.bands.size()))+(curve.bands.size()==1?" band   /   ":" bands   /   ")+(p.sat?"SAT on":"SAT off");
            const bool split=BandChannels::read(tree)!=0;
            if(split)p.summary+="   /   M/S";
            for(int lane=1;lane<=(split?2:1);++lane)
            {
                if(split)curve=DisplayCurve::fromSound(tree,rate,lane);
                curve.sample(56,true);
                for(size_t i=0;i<curve.x.size();++i)
                {
                    const auto y=juce::jlimit(-13.f,13.f,float(-curve.db[i]*1.3));
                    if (!i) p.mini.startNewSubPath(0,y);
                    else p.mini.lineTo(curve.x[i],y);
                }
            }
            return p;
        }
    };
    struct Result
    {
        int index;
        Preview preview;
        std::optional<Revision> file;
        Tree tree;
    };
    static float value(const Tree& tree,const char* id)
    {
        return float(tree.getChildWithProperty("id",id)["value"]);
    }

    // The worker never owns an editor or touches live parameter values.
    // Only selected rows retain file data, bounded to one MiB per revision.
    struct Reader
    {
        std::mutex guard;
        juce::WaitableEvent wake;
        juce::StringArray found;
        std::deque<int> requests;
        std::deque<Result> ready;
        int selected=-1;
        bool indexed=false;
        std::jthread thread;
        Reader(PresetManager& files,double rate)
            : thread([this,&files,rate](std::stop_token stop)
        {
            auto names=files.getPresetNames();
            {
                std::lock_guard lock(guard);
                found=names;
                indexed=true;
            }
            while(!stop.stop_requested())
            {
                int index=-1;
                bool full=false;
                {
                    std::lock_guard lock(guard);
                    if (selected>0) { index=std::exchange(selected,-1); full=true; }
                    else if (!requests.empty() && ready.size()<32)
                    {
                        index=requests.front();
                        requests.pop_front();
                    }
                }
                if (index<1) { wake.wait(); continue; }
                auto file=files.inspect(names[index]);
                auto tree=file?files.decode(*file):Tree{};
                Result result{index,Preview::make(tree,rate),{},{}};
                if (full) { result.file=std::move(file); result.tree=tree; }
                std::lock_guard lock(guard);
                ready.push_back(std::move(result));
            }
        }) {}
        void cancel() { thread.request_stop(); wake.signal(); }
        ~Reader() { cancel(); }
    };
    struct Search final : juce::TextEditor
    {
        bool keyPressed(const juce::KeyPress& k) override
        {
            if (k==juce::KeyPress::upKey || k==juce::KeyPress::downKey) return false;
            return TextEditor::keyPressed(k);
        }
    } search;
    EditorButton close{"x"},satOnly{"SAT on"},difference{"EQ difference"},add,load{"Load into..."},more{"..."};
    juce::ListBox list{"Preset files",this};
    std::unique_ptr<Reader> reader;
    juce::StringArray names;
    std::vector<std::optional<Preview>> previews;
    std::vector<int> filtered;
    int selected=-1;
    bool indexed=false,filtering=false;
    int sharedFactor=1;
    Tree flat,sound;
    std::optional<Revision> revision;
    Text reference,status,details,params,shared;
    DisplayCurve original,comparison,originalSide,comparisonSide;
    std::vector<double> baselineSide;
    bool splitOriginal=false,splitPreview=false;
    std::vector<double> baseline;
    double rate=0;
    char freeId=0;
    std::function<void()> dismiss;
    std::function<void(int,const Revision&,const Tree&)> commit;

    int getNumRows() override { return int(filtered.size()); }
    Text getTooltipForRow(int row) override { return names[filtered.at(size_t(row))]; }
    void paintListBoxItem(int row,juce::Graphics& g,int width,int h,bool active) override
    {
        if (row<0 || row>=getNumRows()) return;
        const auto& p=SuzEQLookAndFeel::of(*this);
        if (active)
        {
            g.setColour(p.accent.withAlpha(.13f));
            g.fillRoundedRectangle(1,1,float(width-2),float(h-2),4);
            g.setColour(p.accent);
            g.drawRoundedRectangle(1,1,float(width-2),float(h-2),4,1);
        }
        auto i=filtered[size_t(row)];
        const auto bg=active?p.surface.overlaidWith(p.accent.withAlpha(.13f)):p.surface;
        g.setColour(p.readable(active?p.accent:p.ink,bg));
        g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        g.drawText(names[i],73,2,width-78,18,juce::Justification::centredLeft);
        const auto& preview=previews[size_t(i)];
        if (preview) g.strokePath(preview->mini,juce::PathStrokeType(1.5f),juce::AffineTransform::translation(9,20));
        g.setFont(juce::FontOptions(12.f));
        g.setColour(p.readable(p.muted,bg));
        g.drawText(!preview?"Reading...":!preview->valid?"Unreadable file":preview->summary,
                   73,19,width-78,17,juce::Justification::centredLeft);
    }
    void requestRows()
    {
        if (!indexed || !reader || !isVisible()) return;
        const int first=std::max(0,list.getRowContainingPosition(1,1));
        std::lock_guard lock(reader->guard);
        auto& queue=reader->requests;
        queue.clear();
        for (int i=first;i<std::min(getNumRows(),first+22);++i)
        {
            const int index=filtered[size_t(i)];
            if (!previews[size_t(index)]) queue.push_back(index);
        }
        if (satOnly.getToggleState())
            for (int i=1;i<names.size();++i)
                if (!previews[size_t(i)] && names[i].containsIgnoreCase(search.getText())) queue.push_back(i);
        if (!queue.empty()) reader->wake.signal();
    }
    void listWasScrolled() override { requestRows(); }
    void filter()
    {
        const auto query=search.getText();
        int match=0;
        filtered.clear();
        for (int i=0;i<names.size();++i)
        {
            if (!names[i].containsIgnoreCase(query)) continue;
            const auto& preview=previews[size_t(i)];
            if (satOnly.getToggleState() && (!preview || !preview->sat)) continue;
            if (selected==i) match=getNumRows();
            filtered.push_back(i);
        }
        filtering=true;
        list.updateContent();
        if (getNumRows()) list.selectRow(match);
        else list.deselectAllRows();
        filtering=false;
        selectedRowsChanged(list.getSelectedRow());
        requestRows();
        repaint();
    }
    void timerCallback() override
    {
        std::deque<Result> batch;
        bool init=false;
        {
            std::lock_guard lock(reader->guard);
            if (!indexed && reader->indexed)
            {
                indexed=init=true;
                names=std::move(reader->found);
                previews.resize(size_t(names.size()));
                previews[0]=Preview::make(flat,rate);
            }
            batch.swap(reader->ready);
        }
        if (init) filter();
        if (batch.empty()) return;
        bool scanned=false;
        for(auto& result:batch)
        {
            auto& cache=previews[size_t(result.index)];
            scanned|=!cache || cache->sat!=result.preview.sat;
            cache=std::move(result.preview);
            if (result.index==selected && result.file)
                showSound(std::move(result.file),result.tree);
            else if (result.index==selected && !cache->valid)
                showSound({},{});
        }
        if (satOnly.getToggleState() && scanned) filter();
        else list.repaint();
        reader->wake.signal();
    }
    void selectedRowsChanged(int row) override
    {
        if (filtering || !reader) return;
        const int next=row<0 || row>=getNumRows()?-1:filtered[size_t(row)];
        if (selected==next) return;
        selected=next;
        if (selected==0) showSound(Revision{"Flat",false,{}},flat);
        else
        {
            showSound({},{});
            if (selected>0)
            {
                status="Reading preset...";
                std::lock_guard lock(reader->guard);
                reader->selected=selected;
                reader->wake.signal();
            }
        }
        repaint();
    }
    void showSound(std::optional<Revision> file,Tree tree)
    {
        revision=std::move(file);
        sound=tree;
        const bool ok=tree.isValid();
        add.setEnabled(ok && freeId);
        load.setEnabled(ok);
        more.setEnabled(revision && revision->exists);
        difference.setEnabled(ok);
        status=selected<0?"No matching presets":"Could not read preset. Audio unchanged.";
        if (ok)
        {
            const auto count=int(DisplayCurve::fromSound(sound,rate).bands.size());
            splitPreview=splitOriginal || BandChannels::read(sound)!=0;
            auto sample=[&](int lane,const DisplayCurve& source,DisplayCurve& chosen,std::vector<double>& base)
            {
                chosen=DisplayCurve::fromSound(sound,rate,lane);
                const auto size=chosen.bands.size();
                chosen.bands.insert(chosen.bands.end(),source.bands.begin(),source.bands.end());
                chosen.sample(1024);
                chosen.bands.resize(size);
                base.resize(chosen.hz.size());
                DisplayCurve::evaluate(source.bands,chosen.hz.data(),base.data(),int(base.size()));
                DisplayCurve::evaluate(chosen.bands,chosen.hz.data(),chosen.db.data(),int(base.size()));
            };
            sample(1,original,comparison,baseline);
            if(splitPreview) sample(2,splitOriginal?originalSide:original,comparisonSide,baselineSide);
            auto db=[&](auto id){auto v=value(sound,id); return Text(std::abs(v)<.005f?0.f:v,2)+" dB";};
            auto pct=[&](auto id){return Text(value(sound,id)*100,1)+"%";};
            const bool on=value(sound,"sat_on")>=.5f;
            details=Text(count)+(count==1?" band":" bands")+"     /     SAT "+(on?"on":"off")+"     /     "+
                (value(sound,"sat_pos")>=.5f?"Before EQ":"After EQ")+"     /     Output "+db("out_gain");
            params="Drive "+db("sat_drive")+"     Mix "+pct("sat_mix")+"     Wet level "+db("sat_out")+"     Asymmetry "+pct("sat_char");
        }
        repaint();
    }
    void choose(int id)
    {
        if (revision && (sound.isValid() || id<0)) commit(id,*revision,sound);
    }
public:
    PresetBrowser()
    {
        setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        setOpaque(true);
        setTitle("Presets / Visual preview");
        for (auto* b:{&close,&satOnly,&difference,&add,&load,&more}) addAndMakeVisible(b);
        close.setTitle("Close presets");
        more.setTitle("Move preset to Deleted");
        satOnly.setClickingTogglesState(true);
        difference.setClickingTogglesState(true);
        satOnly.onClick=[this]{ filter(); };
        difference.onClick=[this]{ repaint(); };
        difference.setTooltip("Preset EQ minus snapshot EQ, in dB. Excludes SAT and Output.");
        add.onClick=[this]{ choose(0); };
        load.onClick=[this]{ choose(1); };
        more.onClick=[this]{ choose(-1); };
        close.onClick=[this]{ dismiss(); };
        addAndMakeVisible(list);
        list.setRowHeight(39);
        addAndMakeVisible(search);
        search.setTitle("Search presets");
        search.onTextChange=[this]{filter();};
        search.onEscapeKey=[this]{dismiss();};
        search.onReturnKey=[this]{list.grabKeyboardFocus();};
        showSound({},{});
    }
    ~PresetBrowser() override { stop(); list.setModel(nullptr); }
    bool matches(double hz,int factor) const
    {
        return rate==hz && sharedFactor==factor;
    }
    void stop()
    {
        stopTimer();
        if (reader) reader->cancel();
        setVisible(false);
        filtered.clear();
        names.clear();
        previews.clear();
        indexed=false;
        list.updateContent();
    }
    void open(PresetManager& files,const SnapshotSet& bank,double hz,int factor,
              std::function<void()> exit,std::function<void(int,const Revision&,const Tree&)> action)
    {
        dismiss=std::move(exit);
        commit=std::move(action);
        rate=hz;
        freeId=bank.nextFree();
        add.setButtonText(freeId?"+ New snapshot "+Text::charToString(freeId):Text("All 26 slots used"));
        const auto id=bank.active();
        reference=bank.title(id);
        if (reference!="Snapshot "+Text::charToString(id)) reference=Text::charToString(id)+"   "+reference;
        if (bank.modified(id)) reference+=" *";
        if (bank.origin(id).isNotEmpty() && bank.name(id).isNotEmpty()) reference+=" / "+bank.origin(id);
        sharedFactor=factor;
        shared="Shared oversampling "+Text(factor)+"x";
        const auto activeSound=bank.sound(id);
        splitOriginal=BandChannels::read(activeSound)!=0;
        original=DisplayCurve::fromSound(activeSound,rate,1);
        if(splitOriginal)originalSide=DisplayCurve::fromSound(activeSound,rate,2);
        flat=files.readPreset("Flat");
        selected=-1;
        indexed=false;
        filtered.clear();
        previews.clear();
        names.clear();
        search.setText({},false);
        satOnly.setToggleState(false,juce::dontSendNotification);
        difference.setToggleState(false,juce::dontSendNotification);
        list.updateContent();
        showSound({},{});
        const auto& p=SuzEQLookAndFeel::of(*this);
        list.setColour(juce::ListBox::backgroundColourId,p.surface);
        search.setTextToShowWhenEmpty("Search presets",p.muted);
        reader=std::make_unique<Reader>(files,rate);
        setVisible(true);
        toFront(false);
        if (isShowing() && getPeer()) search.grabKeyboardFocus();
        startTimer(40);
    }
    void resized() override
    {
        auto r=getLocalBounds().reduced(10);
        close.setBounds(246,8,26,23);
        difference.setBounds(r.getRight()-121,7,121,26);
        search.setBounds(11,38,190,27);
        satOnly.setBounds(206,38,65,27);
        list.setBounds(10,69,262,getHeight()-127);
        add.setBounds(10,r.getBottom()-27,122,27);
        load.setBounds(137,r.getBottom()-27,93,27);
        more.setBounds(235,r.getBottom()-27,36,27);
    }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (k==juce::KeyPress::escapeKey) { dismiss(); return true; }
        if (k==juce::KeyPress::upKey || k==juce::KeyPress::downKey)
        {
            if (getNumRows()) list.selectRow(juce::jlimit(0,getNumRows()-1,list.getSelectedRow()+(k==juce::KeyPress::upKey?-1:1)));
            return true;
        }
        return false;
    }
    void paint(juce::Graphics& g) override
    {
        const auto& p=SuzEQLookAndFeel::of(*this);
        int w=getWidth(),h=getHeight();
        g.fillAll(p.graph);
        g.setColour(p.panel);
        g.fillRoundedRectangle(0,0,282,float(h),6);
        auto line=[&](Text s,int x,int y,int width,juce::Colour ink,bool bold=false)
        {
            g.setColour(ink);
            g.setFont(juce::FontOptions(bold?14.f:13.f,bold?juce::Font::bold:juce::Font::plain));
            g.drawText(s,x,y,width,20,juce::Justification::centredLeft);
        };
        line("Presets",12,9,100,p.ink,true);
        line("Visual preview",130,9,108,p.muted);
        line(indexed?Text(getNumRows())+" of "+Text(names.size())+" presets   /   Arrows to browse":"Scanning presets...",11,h-58,256,p.muted);
        if (!sound.isValid()) { line(indexed?status:"Scanning presets...",310,16,480,p.ink); return; }
        const int half=(w-440)/2;
        const auto alt=p.band(4);
        line(reference,300,10,half,p.readable(p.accent,p.panel),true);
        line(names[selected],305+half,10,half,alt,true);
        auto r=Rect(333,42,w-361,h-139);
        const auto full=r;
        for(int lane=1;lane<=(splitPreview?2:1);++lane)
        {
        const auto& base=lane==1?baseline:baselineSide;
        const auto& trace=lane==1?comparison:comparisonSide;
        if(splitPreview)
        {
            r=full.withHeight((full.getHeight()-12)/2);
            if(lane==2)r.translate(0,r.getHeight()+12);
            line(lane==1?"Mid":"Side",293,r.getCentreY()-10,39,p.axis,true);
        }
        for(int i=0;i<5;++i)
        {
            if(splitPreview && (i==1 || i==3))continue;
            int y=r.getY()+r.getHeight()*i/4;
            g.setColour(i==2?p.edge:p.grid(.24f));
            g.drawHorizontalLine(y,float(r.getX()),float(r.getRight()));
            if(!splitPreview || i!=2)line(Text(12-6*i),298,y-10,32,p.axis);
        }
        for (int freq:{20,50,100,200,500,1000,2000,5000,10000,20000})
        {
            int x=r.getX()+juce::roundToInt(r.getWidth()*std::log10(freq/20.)/3);
            g.setColour(p.grid(.24f));
            g.drawVerticalLine(x,float(r.getY()),float(r.getBottom()));
            if(!splitPreview || lane==2)line(freq<1000?Text(freq):Text(freq/1000)+"k",x-9,r.getBottom()+1,35,p.axis);
        }
        auto plot=[&](bool preset)
        {
            juce::Path path;
            for (size_t i=0;i<base.size();++i)
            {
                double db=preset?trace.db[i]:base[i];
                if (difference.getToggleState()) db-=base[i];
                float x=r.getX()+trace.x[i]*r.getWidth()/1024;
                float y=r.getCentreY()-float(juce::jlimit(-24.,24.,db))*r.getHeight()/24.f;
                if (i==0) path.startNewSubPath(x,y); else path.lineTo(x,y);
            }
            juce::Graphics::ScopedSaveState save(g);
            g.reduceClipRegion(r);
            g.setColour(preset?alt:p.accent);
            juce::PathStrokeType pen(2);
            if (preset && !difference.getToggleState())
            {
                juce::Path dashed;
                const float dashes[]={7,4};
                pen.createDashedStroke(dashed,path,dashes,2);
                g.fillPath(dashed);
            }
            else g.strokePath(path,pen);
        };
        if (!difference.getToggleState()) plot(false);
        plot(true);
        }
        line(details,300,h-73,w-315,p.ink,true);
        line(params,300,h-50,w-315,p.ink);
        line(difference.getToggleState()?"Preset minus snapshot EQ (dB)   /   Audio unchanged":"EQ only   /   Audio unchanged",300,h-26,w-519,p.muted);
        line(shared,w-200,h-26,195,p.readable(p.accent,p.panel));
    }
};
}
