#pragma once
#ifndef SUZEQ_FORK_PROBE
#include "sat_fork.h"
#endif

namespace SatBlendChecks
{
using namespace SatTiming;

void envelope(int rate,bool start)
{
    Processor current,direct,held;
    for (auto* p:{&current,&direct,&held})
    {
        SatPosition::init(*p,0,start,200,127);
        if (p!=&current)
        {
            auto state=xml(*p);
            state->removeAttribute("satBlend");
            restore(*p,*state,true);
        }
        p->prepareToPlay(rate,127);
        p->setNonRealtime(true);
    }
    const int span=int(std::round(.002*rate));
    constexpr int at=251;
    Points points{{{at,double(!start)}}};
    SuzEQ::SatQueue queue;
    queue.bind(&points,start);
    Buffer x(2,at+span+257);
    RapidSat::fill(x,0,rate,true);
    Buffer a(x),b(x);
    juce::MidiBuffer midi;
    held.processBlock(a,midi);
    {
        SuzEQ::SatQueue::Scope scope(queue);
        current.processBlock(x,midi);
        direct.processBlock(b,midi);
    }
    double change=0;
    for (int c=0;c<2;++c)
    for (int i=0;i<x.getNumSamples();++i)
    {
        const double w=std::pow(std::sin(.25*RapidSat::tau*std::clamp(i-at+1,0,span)/span),2);
        const double v=x.getSample(c,i), from=a.getSample(c,i), to=b.getSample(c,i);
        require(std::abs(v-((1-w)*from+w*to))<2.e-7,"wrong 2 ms envelope");
        if (i<at || i>=at+span-1) require(v==to,"incorrect SAT endpoint");
        change=std::max(change,std::abs(v-to));
    }
    require(change>1.e-4,"missing SAT blend");
}

// Compare one block with sample-offset events to explicit manual changes.
// Movement spans buffer boundaries and reverses before a full round trip.
void reversals(int order,bool dense,bool clean)
{
    Processor p,ref;
    for (auto* q:{&p,&ref})
    {
        SatPosition::init(*q,order,false,90,127);
        if(!clean)
        {
            auto state=xml(*q);
            state->removeAttribute("cleanStart");
            restore(*q,*state,true);
            q->prepareToPlay(48000,127);
        }
        q->setNonRealtime(true);
    }
    const int latency=p.getLatencySamples();
    Points events;
    if (dense)
        for (int i=0;i<513;++i) events.events.emplace_back(i,double((i+1)%2));
    else events.events={{32,1},{63,0},{76,1},{127,0},{128,1},{286,0},{294,1},{510,0}};
    SuzEQ::SatQueue queue;
    queue.bind(&events,false);
    juce::MidiBuffer midi;
    Buffer x(2,769);
    RapidSat::fill(x,0,48000,true);
    Buffer y(x);
    SatPosition::automate(p,dense);
    {
        SuzEQ::SatQueue::Scope scope(queue);
        p.processBlock(x,midi);
    }
    int begin=0;
    auto until=[&](int end)
    {
        if (begin==end) return;
        Buffer part(y.getArrayOfWritePointers(),2,begin,end-begin);
        ref.processBlock(part,midi);
        begin=end;
    };
    for (auto [at,val]:events.events)
    {
        until(at);
        SatPosition::automate(ref,val!=0);
    }
    until(y.getNumSamples());
    // At higher rates the up/down IIR must see exactly the original block
    // boundaries (JUCE snaps tiny states after each call). Compare against
    // the separate music prototype, manually routed inside those boundaries.
    if (order>0)
    {
        RapidSat::fill(y,0,48000,true);
        const int factor=1<<order;
        using OS=juce::dsp::Oversampling<float>;
        OS os(2,size_t(order),OS::filterHalfBandPolyphaseIIR);
        os.initProcessing(127);
        auto& params=ref.getAPVTS();
        SuzEQ::SatFork trial(48000,127,factor,dense);
        SuzEQ::SatFork::Bank bank;
        SuzEQ::SaturationProcessor sat;
        sat.prepare(params,48000*factor,127*factor);
        sat.applySettings(sat.readSettings(),false,true,clean);
        SuzEQ::FilterParams bell;
        bell.sampleRate=48000*factor;
        bell.freqHz=params.getRawParameterValue("b11_freq")->load();
        bell.gainDb=params.getRawParameterValue("b11_gain")->load();
        bell.q=params.getRawParameterValue("b11_q")->load();
        bell.type=SuzEQ::FilterType::Bell;
        bank[11].prepare(bell.sampleRate,127*factor);
        bank[11].update(bell,true,3,false,true,true);
        bool pre=false;
        size_t next=0;
        for (int base=0;base<y.getNumSamples();base+=127)
        {
            const int count=std::min(127,y.getNumSamples()-base);
            Buffer part(y.getArrayOfWritePointers(),2,base,count);
            juce::dsp::AudioBlock<float> input(part);
            auto up=os.processSamplesUp(input);
            for (int j=0;j<count;++j)
            {
                if (next<events.events.size() && events.events[next].first==base+j)
                    pre=events.events[next++].second!=0;
                double l[16],r[16];
                auto* a=up.getChannelPointer(0)+j*factor;
                auto* b=up.getChannelPointer(1)+j*factor;
                std::copy_n(a,factor,l);
                std::copy_n(b,factor,r);
                trial.run(bank,sat,pre,l,r,1,factor);
                for (int k=0;k<factor;++k) {a[k]=float(l[k]); b[k]=float(r[k]);}
            }
            os.processSamplesDown(input);
        }
    }
    for (int c=0;c<2;++c)
        for (int i=0;i<x.getNumSamples();++i)
            if (x.getSample(c,i)!=y.getSample(c,i))
            {
                std::cerr<<"OS "<<order<<" dense "<<dense<<" sample "<<i<<" "<<std::hexfloat
                         <<x.getSample(c,i)<<" vs "<<y.getSample(c,i)<<"\n";
                require(false,"reversed SAT differs from manual changes");
            }
    require(p.getLatencySamples()==latency && !p.getEQProcessor().outputProtection().status().muted(),
            "SAT reversal muted or changed latency");
}

void edits()
{
    Processor p,saved;
    SatPosition::init(p,2,false,200,32);
    auto state=xml(p);
    state->setAttribute("satBlend",2);
    restore(p,*state,false);
    auto old=p.getAPVTS().copyState();
    old.removeProperty("satBlend",nullptr);
    require(LiveChecks::edit(p,[&](auto& b){return b.addPreset(old,"Earlier");}),"add old preset");
    LiveChecks::roundTrip(p,saved);
    auto view=saved.snapshotView();
    require(!view.sound(view.active()).hasProperty("satBlend") && view.sound('A').hasProperty("satBlend"),
            "mixed SAT modes lost");
    LiveChecks::choose(saved,'A');
    require(xml(saved)->getIntAttribute("satBlend")==1,"missed new sound");
    saved.prepareToPlay(48000,32);
    juce::MidiBuffer midi;
    Buffer x(2,32);
    for (int k=0;k<200;++k)
    {
        if (k==3 || k==7 || k==11 || k==18) set(saved,"sat_pos",1);
        if (k==4 || k==10 || k==17) set(saved,"sat_pos",0);
        if (k==4) {set(saved,"b11_gain",3);set(saved,"b11_type",1);set(saved,"sat_drive",7);}
        if (k==8) set(saved,"sat_on",0);
        if (k==10) set(saved,"sat_on",1);
        if (k==12) saved.setOversamplingOrder(4);
        if (k==19) LiveChecks::choose(saved,view.active());
        if (k==24) LiveChecks::choose(saved,'A');
        if (k==25) set(saved,"sat_pos",0);
        if (k==26) x.clear();
        else RapidSat::fill(x,k*32,48000,true);
        if (k==26) x.setSample(0,0,0x1p41f);
        saved.processBlock(x,midi);
        for (int c=0;c<2;++c)
            for (int i=0;i<32;++i)
                require(std::isfinite(x.getSample(c,i)) && (k<26 || x.getSample(c,i)==0),
                        "unsafe output during SAT edit");
    }
    require(saved.getEQProcessor().outputProtection().status().numerical(),"missed numerical stop");
}

void run()
{
    for (int rate:{44100,48000,96000,192000})
        for (bool start:{false,true}) envelope(rate,start);
    for (int order=0;order<=4;++order)
        for (bool dense:{false,true}) for(bool clean:{false,true}) reversals(order,dense,clean);
    edits();
    std::cout<<"PASS 2 ms SAT envelopes, reversals, mixed snapshots, live edits, OS and protection\n";
}
}
