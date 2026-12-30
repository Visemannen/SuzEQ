#pragma once

namespace FilterSwitch
{
// Compare signed samples with independently clocked paths. A newly activated
// filter starts from silence. A second, continuously warm path quantifies the
// difference between that choice and keeping the target alive permanently.
inline void reference()
{
    using namespace SuzEQ;
    double worst=0, cold[4]{};
    int cases=0;
    for (int sr : {44100,48000,96000,192000})
    for (int factor : {1,2,4,8,16})
    for (int scene=0;scene<4;++scene)
    {
        const int rate=sr*factor, length=rate/100;
        FilterParams a,b;
        a.sampleRate=b.sampleRate=rate;
        a.type=scene==1?FilterType::HighCut:FilterType::Bell;
        b.type=scene==1?FilterType::HighCut:scene==2?FilterType::BandPass:FilterType::LowCut;
        a.freqHz=b.freqHz=scene==1?14000.:scene==2?120.:scene==3?35.:350.;
        a.slopeIndex=0;
        b.slopeIndex=scene==1?7:1;
        b.q=scene==2?40.:.707;
        const bool startOn=scene!=2;
        SwitchingBand live;
        live.prepare(rate,127);
        live.update(a,startOn,3,false,true);
        BandProcessor pathA,pathB,warm;
        pathA.prepare(rate,127); // same initial 20 ms frequency glide as the live path
        for (auto* p : {&pathB,&warm}) p->prepare(rate,127,0.);
        pathA.setParameters(a);
        pathB.setParameters(b);
        warm.setParameters(b);
        int pos=0,offset=0;
        auto play=[&](int size,int direction)
        {
            for(int j=0;j<size;)
            {
                double l[127],r[127],left[127],right[127];
                const int n=std::min(size-j,127);
                for(int i=0;i<n;++i,++offset)
                {
                    const double t=juce::MathConstants<double>::twoPi*offset/rate;
                    double v=.01*std::cos(t*(scene==1?16000.:scene==2?120.:scene==3?33.:187.5));
                    if(scene==3 && offset==length*4+7) v+=.05;
                    l[i]=v;
                    r[i]=scene==2?0.:scene==1?v:-v;
                    double al=v,ar=r[i],bl=0,br=0,wl,wr;
                    if(startOn) pathA.processStereoSample(v,r[i],al,ar);
                    warm.processStereoSample(v,r[i],wl,wr);
                    if(direction) pathB.processStereoSample(v,r[i],bl,br);
                    pos=std::clamp(pos+direction,0,length);
                    const double u=double(pos)/length, w=3*u*u-2*u*u*u;
                    left[i]=(1-w)*al+w*bl;
                    right[i]=(1-w)*ar+w*br;
                    cold[scene]=std::max(cold[scene],w*std::abs(wl-bl));
                }
                if(live.active()) live.processBlock(l,r,n);
                for(int i=0;i<n;++i)
                {
                    require(std::isfinite(l[i]) && std::isfinite(r[i]),"invalid transition");
                    worst=std::max({worst,std::abs(left[i]-l[i]),std::abs(right[i]-r[i])});
                }
                j+=n;
            }
        };
        play(length*4,0);
        live.update(b,true,3,true,true);
        play(length/2,1);
        live.update(a,startOn,3,true,true);
        play(length/3,-1);
        live.update(b,true,3,true,true);
        play(length*3,1);
        ++cases;
    }
    std::cout<<"SWITCH reference "<<cases<<" max error="<<worst<<" warm differences";
    for(auto v:cold) std::cout<<" "<<v;
    std::cout<<std::endl;
    require(worst<1.e-7,"wrong filter fade duration, phase, reversal or channel");
}

// All transitions are measured through the tail, including rapid changes
// to a third topology and a final long hold. The reference runs continuously.
inline void clicks()
{
    bool ok=true;
    for (auto scene : {"type","slope","enable","rapid","bank","queued"})
    {
        const juce::String name(scene);
        Processor p,ref;
        auto settings=[&](Processor& proc, int state)
        {
            const bool cut=name=="slope" || name=="enable" || state==1;
            set(proc,"b11_freq",350);
            set(proc,"b11_type",state==2?2.f:cut?1.f:0.f);
            set(proc,"b11_slope",name=="slope"?(state?7.f:0.f):1.f);
            set(proc,"b11_on",name=="enable" && state==0?0.f:1.f);
            if(name=="bank")
                for(int k=0;k<24;++k)
                    if(k!=11)
                    {
                        const auto par=[&](const char* id,float v){set(proc,ParamIDs::bandParam(k,id).toRawUTF8(),v);};
                        par("freq",float(100+120*k));
                        par("type",state?3.f:0.f);
                        par("on",float(state || k%2));
                        par("gain",k%2?-.25f:.25f);
                    }
        };
        if(name=="bank") { settings(p,1); LiveChecks::choose(p,'B'); }
        settings(p,0);
        settings(ref,name=="queued"?2:1);
        for(auto* proc : {&p,&ref}) proc->prepareToPlay(48000,127);
        Buffer x(2,257), y(2,257);
        juce::MidiBuffer midi;
        double step=0,edge=0,peak=0,error=0,prev=0;
        int offset=0;
        auto play=[&](int count,bool measure,bool settled)
        {
            for(int j=0;j<count;)
            {
                const int n=std::min(count-j,257);
                x.setSize(2,n,false,false,true);
                for(int i=0;i<n;++i)
                {
                    float v=float(.2*std::cos(juce::MathConstants<double>::twoPi*(offset+i)/256));
                    x.setSample(0,i,v); x.setSample(1,i,-v);
                }
                y.makeCopyOf(x,true);
                p.processBlock(x,midi);
                ref.processBlock(y,midi);
                for(int i=0;i<n;++i)
                {
                    const double v=x.getSample(0,i);
                    require(std::isfinite(v) && std::abs(v+x.getSample(1,i))<1.e-6,"invalid stereo transition");
                    if(measure)
                    {
                        step=std::max(step,std::abs(v-prev));
                        if(i+j<5) edge=std::max(edge,std::abs(v-prev));
                        peak=std::max(peak,std::abs(v));
                    }
                    if(settled) error=std::max(error,std::abs(v-y.getSample(0,i)));
                    prev=v;
                }
                j+=n; offset+=n;
            }
        };
        play(8192,false,false);
        for(int i=0;i<9;++i)
        {
            int state=1-i%2;
            if(name=="rapid" && i==3) state=2;
            if(name=="queued" && i==8) state=2;
            if(name=="bank") LiveChecks::choose(p,state?'A':'B');
            else settings(p,state);
            play(name=="rapid" || (name=="queued" && i>=7)?127:2048,true,false);
        }
        play(8192,true,false);
        play(1024,true,true);
        std::cout<<"SWITCH "<<scene<<" edge="<<edge<<" step="<<step<<" peak="<<peak<<" settled="<<error<<std::endl;
        ok &= step<.0055 && peak<.23 && error<1.e-6;
    }
    require(ok,"filter transition step, peak or final response");
}
}
