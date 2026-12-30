#pragma once
#include <chrono>

// Experiment only. No plugin parameter, project data or DSP is changed.
// Drive the same processors from preallocated buffers, without a host/editor.
namespace RapidSat
{
enum Mode { Direct, Dual, Bridge, Burst };
constexpr const char* names[] = {"direct","dual","bridge","burst"};
constexpr double tau=juce::MathConstants<double>::twoPi;

struct Blend
{
    std::vector<float> table;
    int position=0;
    Blend(int samples,bool pre):table(size_t(samples+1)),position(pre?samples:0)
    {
        for (int i=0;i<=samples;++i)
            table[size_t(i)]=float(.5-.5*std::cos(.5*tau*i/samples));
    }

    // Reverse the trip in progress, without starting from either end.
    void mix(Buffer& post,const Buffer& before,bool pre) noexcept
    {
        const int end=int(table.size())-1;
        if (position==(pre?end:0))
        {
            if (pre) for (int c=0;c<2;++c) post.copyFrom(c,0,before,c,0,post.getNumSamples());
            return;
        }
        auto out=post.getArrayOfWritePointers();
        auto in=before.getArrayOfReadPointers();
        for (int i=0;i<post.getNumSamples();++i)
        {
            position=std::clamp(position+(pre?1:-1),0,end);
            const float w=table[size_t(position)];
            for (int c=0;c<2;++c)
            {
                const float a=out[c][i], b=in[c][i];
                out[c][i]=a==b ? a : (1-w)*a+w*b;
            }
        }
    }
};

struct Config
{
    int order=0, size=120, bands=1, rate=48000;
    float character=0;
    float hz=200, q=1, gain=6;
};

void setupPath(Processor& p,Config cfg,bool pre,bool product=false)
{
    // Preserve the original direct baseline in the comparative studies.
    if (!product)
    {
        auto& a=p.getAPVTS();
        auto state=a.copyState();
        state.removeProperty("satBlend",nullptr);
        a.replaceState(state);
    }
    for (int i=0;i<24;++i)
    {
        const auto id=[i](const char* key){return ParamIDs::bandParam(i,key);};
        set(p,id("on").toRawUTF8(),float(i==11 || cfg.bands==24));
        if (i!=11 && cfg.bands!=24) continue;
        set(p,id("type").toRawUTF8(),0);
        set(p,id("freq").toRawUTF8(),i==11 ? cfg.hz : float(40*std::pow(1.28,i)));
        set(p,id("gain").toRawUTF8(),i==11 ? cfg.gain : (i%2 ? 1.f : -1.f));
        set(p,id("q").toRawUTF8(),i==11 ? cfg.q : 1);
    }
    set(p,"sat_on",1); set(p,"sat_drive",18); set(p,"sat_mix",1);
    set(p,"sat_out",0); set(p,"sat_char",cfg.character); set(p,"sat_pos",float(pre));
    p.setOversamplingOrder(cfg.order);
    p.prepareToPlay(cfg.rate,cfg.size);
}

struct Path
{
    Mode mode;
    Processor main;
    std::unique_ptr<Processor> second;
    Buffer scratch;
    Blend blend;
    juce::MidiBuffer midi;
    std::atomic<float> *on,*placement;
    bool location;
    Processor* sleeping=nullptr;
    int quietSamples=0;
    const int ramp;

    Path(Mode m,Config cfg,int ms=10,bool initial=false,bool product=false)
        :mode(m),scratch(2,cfg.size),blend((cfg.rate*ms+500)/1000,initial),
         location(initial),ramp((cfg.rate+99)/100)
    {
        setupPath(main,cfg,(m==Dual || m==Burst)?false:initial,product);
        if (m==Dual || m==Burst)
        {
            second=std::make_unique<Processor>();
            setupPath(*second,cfg,true);
            require(main.getLatencySamples()==second->getLatencySamples(),"unaligned paths");
        }
        placement=main.getAPVTS().getRawParameterValue("sat_pos");
        on=main.getAPVTS().getRawParameterValue("sat_on");
    }

    // Only the private test processors' control atomics are driven here.
    // These are not gestures and must never be written to a real project.
    void render(Buffer& x,bool pre)
    {
        const int n=x.getNumSamples();
        if (mode==Dual || mode==Burst)
        {
            if (mode==Burst && blend.position==(pre?int(blend.table.size())-1:0))
            {
                sleeping=pre?&main:second.get();
                (pre?*second:main).processBlock(x,midi);
                return;
            }
            if (sleeping)
            {
                // Reset the dormant filters. This cannot recreate the recent
                // input history used by the continuously running reference.
                sleeping->getEQProcessor().reset();
                sleeping=nullptr;
            }
            for (int c=0;c<2;++c) scratch.copyFrom(c,0,x,c,0,n);
            main.processBlock(x,midi);
            second->processBlock(scratch,midi);
            blend.mix(x,scratch,pre);
            return;
        }
        if (mode==Bridge)
        {
            // Existing 10 ms engagement ramp. Move SAT only when the old
            // stage has gone fully dry. A reversal can cancel the move.
            if (quietSamples>=ramp) location=pre;
            const bool enabled=location==pre;
            on->store(float(enabled),std::memory_order_relaxed);
            quietSamples=enabled ? 0 : quietSamples+n;
            pre=location;
        }
        placement->store(float(pre),std::memory_order_relaxed);
        main.processBlock(x,midi);
    }
    void check()
    {
        require(!main.getEQProcessor().outputProtection().status().muted(),"muted test");
        if (second) require(!second->getEQProcessor().outputProtection().status().muted(),"muted PRE");
    }
};

void fill(Buffer& src,int offset,int rate,bool complex=false)
{
    for (int i=0;i<src.getNumSamples();++i)
    {
        const double t=double(offset+i)/rate;
        for (int c=0;c<2;++c)
        {
            const double phase=tau*200*t-c*tau*.25;
            const double v=complex ? .10*std::cos(phase)+.045*std::sin(tau*1571*t+c)
                       +.04*std::cos(tau*57*t)*std::exp(-20*std::fmod(t,.125)) : .2*std::cos(phase);
            src.setSample(c,i,float(v));
        }
    }
}

// Compare every sample to the independent mathematical envelope on separate,
// continuously running PRE and POST references. Use variable request spacing.
void verify()
{
    int count=0;
    for (const Config cfg : {Config{0,64,1,44100},Config{1,127},Config{2,240,1,48000,.75f},
                             Config{3,512},Config{4,73,24,96000,.5f}})
    for (int ms : {5,10,20})
    for (bool initial : {false,true})
    {
        const int span=(cfg.rate*ms+500)/1000;
        int progress=initial?span:0;
        Path dual(Dual,cfg,ms,initial),a(Direct,cfg,ms,false),b(Direct,cfg,ms,true);
        const int latency=a.main.getLatencySamples();
        Buffer x(2,cfg.size),y(2,cfg.size),z(2,cfg.size);
        double difference=0;
        for (int k=0;k<32+span/cfg.size+2;++k)
        {
            const bool target=initial ^ (k>=32 || (k>=4 && (k%7==0 || k%7==1 || k%7==4)));
            fill(x,k*cfg.size,cfg.rate,true);
            y.makeCopyOf(x,true); z.makeCopyOf(x,true);
            dual.render(x,target); a.render(y,false); b.render(z,true);
            require(dual.main.getLatencySamples()==latency && dual.second->getLatencySamples()==latency,
                    "changed SAT routing latency");
            for (int i=0;i<cfg.size;++i)
            {
                progress+=target ? int(progress<span) : -int(progress>0);
                const double w=std::pow(std::sin(tau*.25*progress/span),2.);
                for (int c=0;c<2;++c)
                {
                    const float result=x.getSample(c,i), post=y.getSample(c,i), pre=z.getSample(c,i);
                    difference+=std::abs(pre-post);
                    require(std::isfinite(result) && std::abs(result-((1-w)*post+w*pre))<2.e-7,
                            "invalid interrupted SAT fade");
                    if (progress==0 || progress==span)
                        require(result==(progress?pre:post),"SAT endpoint mismatch");
                }
            }
        }
        dual.check(); a.check(); b.check();
        require(progress==(initial?0:span) && difference>.01,"final SAT target or signal missing");
        ++count;
    }
    Blend same(480,false);
    Buffer x(2,127),y(2,127);
    for (int k=0;k<36;++k)
    {
        fill(x,k*127,48000,true);
        y.makeCopyOf(x,true);
        same.mix(x,y,(k%9)<5);
        for (int c=0;c<2;++c)
            require(std::equal(x.getReadPointer(c),x.getReadPointer(c)+127,y.getReadPointer(c)),
                    "equal SAT paths changed");
    }
    std::cout<<"PASS "<<count<<" interrupted SAT fades, exact endpoints, identical paths and unchanged latency\n";
}

// Repeated reversals every 2.5 ms, followed by enough time to reach each end.
bool event(int k)
{
    if (k<100) return false;
    if (k<144) return true;
    if (k<200) return false;
    if (k<280) return (k%11)<4 || (k%11)==6;
    if (k<320) return true;
    return k<384 && (k%2)==0;
}

void sound()
{
    for (int order=0;order<=4;++order)
    for (auto mode : {Direct,Bridge,Dual,Burst})
    for (int ms : {5,10,20})
    {
        if ((mode==Direct || mode==Bridge) && ms!=10) continue;
        Config cfg{order,120};
        Path p(mode,cfg,ms);
        Buffer x(2,cfg.size);
        std::vector<float> demo;
        float last[2]{},peak=0,isolated=0,rapid=0,steady=0,normalPeak=0;
        for (int k=0;k<440;++k)
        {
            fill(x,k*cfg.size,cfg.rate);
            p.render(x,event(k));
            const bool fixed=(k>=80 && k<100) || (k>=128 && k<144) || k>=424;
            for (int c=0;c<2;++c)
            for (int i=0;i<cfg.size;++i)
            {
                const float v=x.getSample(c,i),step=std::abs(v-last[c]);
                require(std::isfinite(v),"invalid sample");
                last[c]=v;
                if (k<64) continue;
                if (c==0 && order==0) demo.push_back(v);
                if (fixed)
                {
                    steady=std::max(steady,step);
                    normalPeak=std::max(normalPeak,std::abs(v));
                }
                else if (k<200) isolated=std::max(isolated,step);
                else rapid=std::max(rapid,step);
                peak=std::max(peak,std::abs(v));
            }
        }
        p.check();
        require(steady>0 && normalPeak>0 && peak<1,"unexpected SAT test level");
        if (mode==Dual)
            require(peak<=normalPeak+1.e-5 && std::max(rapid,isolated)<1.2*steady,"dual SAT peak or click");
        if (mode==Bridge) require(!p.location && !p.quietSamples,"unfinished single path");
        if (!demo.empty()) CompareProbe::example(juce::String("sat-rapid-")+names[mode]+juce::String(ms),demo);
        std::cout<<"RAPID "<<(1<<order)<<" "<<names[mode]<<" "<<ms<<" "<<steady<<" "<<isolated
                 <<" "<<rapid<<" "<<normalPeak<<" "<<peak<<"\n";
    }
}

// A resonant low bell remembers much more than a typical transition. Also
// switch back after silence to detect stale OS history. The reference
// itself must finish ringing before a residual can be attributed to sleep.
void history(int seconds)
{
    for (int order : {0,2,4})
    for (int ms : {5,10,20})
    {
        Config cfg{order,240,1,48000,0,50,8,12};
        Path warm(Dual,cfg,ms),sleep(Burst,cfg,ms),dry(Bridge,cfg);
        Buffer x(2,cfg.size),y(2,cfg.size),z(2,cfg.size);
        double ref=0,error=0,alt=0;
        const int restart=300+200*seconds;
        float silent=0,warmSilent=0,tail=0;
        for (int k=0;k<restart+10;++k)
        {
            const bool pre=k>=200 && k<restart;
            for (int i=0;i<cfg.size;++i)
            {
                const double a=tau*50*(k*cfg.size+i)/cfg.rate;
                x.setSample(0,i,k<300?float(.12*std::cos(a)):0.f);
                x.setSample(1,i,k<300?float(.12*std::sin(a)):0.f);
            }
            y.makeCopyOf(x,true); z.makeCopyOf(x,true);
            warm.render(x,pre); sleep.render(y,pre); dry.render(z,pre);
            if (k>=200 && k<204)
                for (int c=0;c<2;++c)
                for (int i=0;i<cfg.size;++i)
                {
                    const double v=x.getSample(c,i), diff=v-y.getSample(c,i), d=v-z.getSample(c,i);
                    ref+=v*v; error+=diff*diff; alt+=d*d;
                }
            if (k==500) tail=x.getMagnitude(0,cfg.size);
            if (k>=restart)
            {
                silent=std::max(silent,y.getMagnitude(0,cfg.size));
                warmSilent=std::max(warmSilent,x.getMagnitude(0,cfg.size));
            }
        }
        warm.check(); sleep.check(); dry.check();
        std::cout<<"HISTORY "<<(1<<order)<<" "<<ms<<" "<<std::sqrt(error/ref)
                 <<" "<<std::sqrt(alt/ref)<<" "<<warmSilent<<" "<<silent<<" "<<tail<<"\n";
        require(ref>0 && std::isfinite(error+alt) && warmSilent<1.e-6f,"invalid SAT bass reference");
    }
}

struct Times
{
    std::vector<double> all,edges,held;
    int late=0;
    void print(Config cfg,Mode mode,int ms)
    {
        const auto stats=[](std::vector<double>& data)
        {
            std::sort(data.begin(),data.end());
            std::cout<<" "<<data.size()<<" "<<data[data.size()/2]<<" "<<data[(data.size()*99-1)/100]<<" "<<data.back();
        };
        std::cout<<"COST "<<(1<<cfg.order)<<" "<<cfg.bands<<" "<<cfg.size<<" "<<names[mode]<<" "<<ms;
        stats(all); stats(edges); stats(held);
        std::cout<<" "<<late<<"\n";
    }
};

void bench(Config cfg,bool shortFades=false)
{
    using Clock=std::chrono::steady_clock;
    constexpr int variants=8;
    const Mode modes[]{Direct,Bridge,Dual,Dual,Dual,Burst,Burst,Burst};
    const int ms[]{10,10,shortFades?1:5,shortFades?2:10,shortFades?5:20,5,10,20};
    Times times[variants];
    std::unique_ptr<Path> paths[variants];
    constexpr int blocks=96;
    std::vector<Buffer> src;
    for (int i=0;i<blocks;++i)
    {
        src.emplace_back(2,cfg.size);
        fill(src.back(),i*cfg.size,cfg.rate,true);
    }
    Buffer x(2,cfg.size);
    for (int v=0;v<variants;++v)
    {
        paths[v]=std::make_unique<Path>(modes[v],cfg,ms[v]);
        for (int k=0;k<48;++k)
        {
            x.makeCopyOf(src[size_t(k)],true);
            paths[v]->render(x,false);
        }
        times[v].all.reserve(variants*blocks);
        times[v].edges.reserve(variants*blocks);
        times[v].held.reserve(variants*blocks);
    }
    // Rotate order across eight rounds. Time only processing, including the
    // extra stereo copy, both processors and blend for the parallel case.
    for (int round=0;round<variants;++round)
    for (int j=0;j<variants;++j)
    {
        const int v=(j+round)%variants;
        auto& path=*paths[v];
        auto& t=times[v];
        bool previous=false;
        for (int k=0;k<blocks;++k)
        {
            const bool target=(k>=20 && k<40) || (k>=48 && k<76 && k%2==0);
            x.makeCopyOf(src[size_t(k)],true);
            const auto start=Clock::now();
            path.render(x,target);
            const auto elapsed=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
            t.all.push_back(elapsed);
            if (previous!=target) t.edges.push_back(elapsed);
            if (k<16 || (k>=36 && k<40) || k>=92) t.held.push_back(elapsed);
            previous=target;
            if (elapsed>1.e6*cfg.size/cfg.rate) ++t.late;
            require(std::isfinite(x.getSample(0,cfg.size-1)),"invalid timed output");
        }
        path.check();
    }
    for (int v=0;v<variants;++v) times[v].print(cfg,modes[v],ms[v]);
    std::cout<<std::flush;
}

void study()
{
    verify();
    sound();
    history(2);
    for (int bands : {1,24})
    for (int os=0;os<=4;++os)
    for (int size : {64,240,512,1024})
        if (os==0 || os==2 || os==4 || size==240)
            bench({os,size,bands});
}
}
