#pragma once
#include <complex>
// Independent, prewarped analogue prototypes. No production coefficients or graph
// calculations are used to predict the response.
namespace Quality
{
constexpr double pi=juce::MathConstants<double>::pi;
inline double db(double a) { return 20*std::log10(std::max(a,1.e-12)); }
inline double prototype(int type,double r,double gain,double q)
{
    using C=std::complex<double>;
    auto shelf=[&](double u,double g)
    {
        const double a=std::pow(10.,g/40.);
        const auto d=std::sqrt(a*std::max(.04,(a+1/a)*(1/q-1)+2));
        const C z(0,u);
        return std::abs(a*(z*z+d*z+a)/(a*z*z+d*z+1.));
    };
    const double a=std::pow(10.,gain/40.);
    const C z(0,r), b=z*z+1.;
    switch (type)
    {
        case 0: return std::abs((b+z*(a/q))/(b+z/(a*q)));
        case 3: return shelf(r,gain);
        case 4: return shelf(1/r,gain);
        case 5: return std::abs(b/(b+z/q));
        case 6: return std::abs(z/(b+z/q));
        case 7: return shelf(r,-gain/2)*shelf(1/r,gain/2);
        default: throw std::runtime_error("use cutMatrix for Butterworth filters");
    }
}

inline void filters()
{
    double worst=0,display=0,notch=0;
    int count=0;
    constexpr int n=960;
    juce::MidiBuffer midi;
    for (int sr : {44100,48000,96000,192000})
    for (int os=0;os<=4;++os)
    {
        Processor p;
        p.setOversamplingOrder(os);
        p.prepareToPlay(sr,n);
        const double fs=sr*(1<<os), fc=sr/48.;
        set(p,"b11_freq",float(fc));
        const double centre=p.getAPVTS().getRawParameterValue("b11_freq")->load();
        Buffer x(2,n),source(2,n);
        for (auto type : {0,3,4,5,6,7})
        for (float gain : {-12.f,12.f})
        for (float q : {.5f,1.f,4.f})
        {
            set(p,"b11_type",float(type));
            set(p,"b11_gain",gain);
            set(p,"b11_q",q);
            const double actualQ=p.getAPVTS().getRawParameterValue("b11_q")->load();
            const double actualGain=p.getAPVTS().getRawParameterValue("b11_gain")->load();
            for (double ratio : {1.,.5})
            {
                const double hz[] {fc*ratio,fc*(ratio==1.?2.:4.)};
                for(int c=0;c<2;++c)
                    for(int i=0;i<n;++i) source.setSample(c,i,float(.02*std::sin(2*pi*i*hz[c]/sr)));
                // More than 15 time constants even for the highest test Q.
                for (int j=0;j<sr/20000+12;++j) { x.makeCopyOf(source,true); p.processBlock(x,midi); }
                double graph[2];
                p.getEQProcessor().getDisplayFrequencyResponse(hz,graph,2);
                for (int c=0;c<2;++c)
                {
                    const double r=std::tan(pi*hz[c]/fs)/std::tan(pi*centre/fs);
                    const double target=prototype(type,r,actualGain,actualQ);
                    const double output=x.getRMSLevel(c,0,n)/source.getRMSLevel(c,0,n);
                    require(std::isfinite(output)&&std::isfinite(graph[c]),"invalid band response");
                    if (type==5 && hz[c]==fc)
                    {
                        notch=std::max(notch,output);
                        require(output<.0001 && graph[c]<-80,"notch too shallow");
                    }
                    else
                    {
                        display=std::max(display,std::abs(graph[c]-db(target)));
                        worst=std::max(worst,std::abs(db(output)-db(target)));
                    }
                    ++count;
                }
            }
        }
    }
    std::cout<<"QUALITY "<<count<<" EQ points max error audio="<<worst<<" dB graph="<<display<<" dB notch="<<db(notch)<<" dB\n";
    require(worst<.025 && display<.001,"EQ response mismatch");
}

// Excite a filter, leave it off for a second, then re-enable on digital silence.
inline double tail(int revision,int kind)
{
    Processor saved,p;
    auto& a=saved.getAPVTS();
    auto state=a.copyState();
    require(int(state["dspRevision"])==3,"fresh DSP revision");
    if (revision!=3) state.setProperty("dspRevision",revision,nullptr);
    a.replaceState(state);
    LiveChecks::roundTrip(saved,p);
    require(int(p.getAPVTS().state["dspRevision"])==revision,"project changed revision");
    set(p,"b11_freq",120);
    set(p,"b11_gain",12);
    set(p,"b11_q",3);
    set(p,"b11_type",kind==0?0.f:1.f);
    set(p,"b11_slope",kind==2?7.f:0.f);
    p.prepareToPlay(48000,400);
    Buffer x(2,400);
    juce::MidiBuffer midi;
    for (int j=0;j<24;++j)
    {
        x.clear();
        for(int i=0;i<400;++i) x.setSample(0,i,float(.1*std::cos(2*pi*i/400)));
        p.processBlock(x,midi);
    }
    if (kind==0) set(p,"b11_on",0);
    else set(p,"b11_slope",1);
    for (int j=0;j<120;++j) { x.clear(); p.processBlock(x,midi); }
    if (kind==0) set(p,"b11_on",1);
    else set(p,"b11_slope",kind==2?7.f:0.f);
    x.clear();
    p.processBlock(x,midi);
    return x.getMagnitude(0,400);
}

inline void memory()
{
    for(int k=0;k<3;++k)
    {
        const double old=tail(1,k),current=tail(2,k);
        std::cout<<"QUALITY stored tail "<<k<<" rev1="<<old<<" rev2="<<current<<"\n";
        require(old>.01 && current<1.e-10,"unexpected dormant delay after recall");
        require(tail(3,k)<1.e-10,"unexpected tail after smooth recall");
    }
    for (int type : {1,2})
    {
        SuzEQ::FilterParams p;
        p.type=static_cast<SuzEQ::FilterType>(type);
        auto section=SuzEQ::computeSingleSectionBiquad(p);
        require(std::abs(section.magnitudeAt(0)-(type==2))<1.e-8 &&
                std::abs(section.magnitudeAt(pi)-(type==1))<1.e-8,"reversed single-section cut");
        std::cout<<"QUALITY single section "<<type<<" gain DC="<<section.magnitudeAt(0)<<" Nyquist="<<section.magnitudeAt(pi)<<"\n";
    }
}

// Coherent sine. Project every legitimate in-band harmonic away and measure the
// remaining energy against the fundamental (includes round-off and filter noise).
inline void spectrum()
{
    constexpr int n=4800, sr=48000;
    juce::MidiBuffer midi;
    for (float drive : {0.f,12.f,24.f})
    for (int os=0;os<=4;++os)
    {
        Processor p;
        set(p,"sat_drive",drive); set(p,"sat_on",1); set(p,"sat_mix",1);
        set(p,"sat_char",.75f);
        p.setOversamplingOrder(os);
        p.prepareToPlay(sr,n);
        Buffer x(2,n),original(2,n);
        const int tones[]={1010,7310};
        for(int c=0;c<2;++c)
            for(int i=0;i<n;++i) original.setSample(c,i,float(.5*std::sin(2*pi*i*tones[c]/sr)));
        for(int j=0;j<15;++j) { x.makeCopyOf(original,true); p.processBlock(x,midi); }
        for(int c=0;c<2;++c)
        {
            double total=0,legal=0,fundamental=0;
            for(int i=0;i<n;++i) total+=std::pow(double(x.getSample(c,i)),2);
            for (int f=tones[c];f<sr/2;f+=tones[c])
            {
                double re=0,im=0;
                for(int i=0;i<n;++i)
                {
                    re+=x.getSample(c,i)*std::cos(2*pi*i*f/sr);
                    im+=x.getSample(c,i)*std::sin(2*pi*i*f/sr);
                }
                const double power=2*(re*re+im*im)/(n*n);
                legal+=power;
                if(f==tones[c])fundamental=power;
            }
            const double residual=db(std::sqrt(std::max(0.,total/n-legal)/fundamental));
            require(std::isfinite(residual) && fundamental>0,"invalid saturation signal");
            if (drive==12 && c==1 && os==2)
                require(residual < -80,"4x high-frequency saturation regression");
            std::cout<<"QUALITY sat drive="<<drive<<" os="<<(1<<os)<<" tone="<<tones[c]
                <<" fundamental="<<db(std::sqrt(8*fundamental))<<"dB residual="<<residual<<"dBc\n";
        }
    }
}
// Exercise the real switch at all internal rates, including reversing halfway
// through the ramp. The response must follow the requested duration per sample.
inline void switching()
{
    Processor p;
    set(p,"sat_drive",18); set(p,"sat_mix",1); set(p,"sat_char",0);
    for (int sr : {44100,48000,96000,192000})
    for (int os=0;os<=4;++os)
    for (bool pre : {false,true})
    {
        const int rate=sr*(1<<os), length=rate/100;
        SuzEQ::SaturationProcessor sat;
        sat.prepare(p.getAPVTS(),rate,127);
        auto s=sat.readSettings();
        s.on=false; s.pre=pre;
        sat.applySettings(s,false,true);
        const double k=std::pow(10.,s.drive/20.);
        const double wet=std::tanh(.2*k)/k*std::pow(10.,s.out/20.);
        double u=0;
        for (int n : {length,length,length/3,length/5,length,length})
        {
            s.on=!s.on;
            const double start=u;
            for (int j=0;j<n;j+=127)
            {
                sat.applySettings(s,false,true);
                require(sat.isPre()==pre,"wrong SAT placement");
                double l[127],r[127] {};
                std::fill_n(l,127,.2);
                const int size=std::min(n-j,127);
                sat.processBlock(l,r,size);
                for(int i=0;i<size;++i)
                {
                    u=start+(double(s.on)-start)*(i+j+1)/length;
                    const double target=.2+(wet-.2)*u*u*(3-2*u);
                    require(std::abs(l[i]-target)<1.e-10 && r[i]==0,"SAT transition duration or channel");
                }
            }
        }
        double x=.2,y=.2;
        sat.processBlock(&x,&y,1);
        require(x==.2 && y==.2,"SAT did not return to exact dry");
    }
    std::cout<<"PASS 40 SAT ramp configurations with rapid reversals\n";
}

// 24 bells at the tone frequency. Check the combined gain and wet-only trim,
// then compare PRE/POST against the same operations in separate processors.
inline void chain()
{
    constexpr int n=480;
    juce::MidiBuffer midi;
    for (bool pre : {false,true})
    for (float mix : {0.f,.5f,1.f})
    {
        Processor live,eq,sat;
        double gain=0;
        for (auto* p : {&live,&eq})
        for (int b=0;b<24;++b)
        {
            const auto param=[&](const char* name){return ParamIDs::bandParam(b,name);};
            set(*p,param("on").toRawUTF8(),1);
            set(*p,param("type").toRawUTF8(),0);
            set(*p,param("freq").toRawUTF8(),1000);
            set(*p,param("gain").toRawUTF8(),.5f);
            if (p==&eq) gain+=p->getAPVTS().getRawParameterValue(param("gain"))->load();
        }
        for (auto* p : {&live,&sat})
        {
            set(*p,"sat_on",1); set(*p,"sat_drive",12); set(*p,"sat_out",6);
            set(*p,"sat_char",0); set(*p,"sat_mix",mix); set(*p,"sat_pos",float(pre));
        }
        set(live,"out_gain",-6);
        for (auto* p : {&live,&eq,&sat}) p->prepareToPlay(48000,n);
        Buffer x(2,n),y(2,n);
        for (int b=0;b<40;++b)
        {
            x.clear();
            for (int i=0;i<n;++i) x.setSample(0,i,float(.1*std::sin(2*pi*i/48)));
            y.makeCopyOf(x,true);
            live.processBlock(x,midi);
            (pre?sat:eq).processBlock(y,midi);
            (pre?eq:sat).processBlock(y,midi);
        }
        const auto value=[&](const char* id){return std::pow(10.,live.getAPVTS().getRawParameterValue(id)->load()/20.);};
        const double drive=value("sat_drive"), trim=value("sat_out"), out=value("out_gain");
        for(int i=0;i<n;++i)
        {
            const double result=x.getSample(0,i);
            require(std::abs(result-y.getSample(0,i)*out)<1.e-6 && x.getSample(1,i)==0,"SAT routing or output");
            if (!pre)
            {
                const double dry=.1*std::sin(2*pi*i/48)*std::pow(10.,gain/20.);
                const double wet=trim*std::tanh(dry*drive)/drive;
                require(std::abs(result-out*(dry*(1-mix)+wet*mix))<1.e-5,"24 bands, parallel mix or wet trim");
            }
        }
    }
    std::cout<<"PASS 24 bands, PRE/POST, parallel mix and both output gains\n";
}
inline void oldSwitch()
{
    for (int revision : {0,1,2,3})
    {
        Processor original,p;
        auto state=original.getAPVTS().copyState();
        if (revision) state.setProperty("dspRevision",revision,nullptr);
        else state.removeProperty("dspRevision",nullptr);
        original.getAPVTS().replaceState(state);
        set(original,"sat_drive",18); set(original,"sat_mix",1); set(original,"sat_char",0);
        set(original,"sat_on",0);
        LiveChecks::roundTrip(original,p);
        p.prepareToPlay(48000,127);
        juce::MidiBuffer midi;
        Buffer x(2,480);
        const auto block=[&] {
            x.clear();
            std::fill_n(x.getWritePointer(0),480,.2f);
            p.processBlock(x,midi);
        };
        block();
        const float dry=x.getSample(0,479);
        set(p,"sat_on",1); block();
        const float wet=x.getSample(0,479);
        require(wet<dry-.08f && std::abs(x.getSample(0,0)-(revision<2?wet:dry))<.00001f,
                "recalled SAT enable changed");
        set(p,"sat_on",0); block();
        require(x.getSample(0,479)==dry && std::abs(x.getSample(0,0)-(revision<2?dry:wet))<.00001f,
                "recalled SAT disable changed");
    }
}

// Synthetic sweep for listening, with equal RMS and a low playback level.
inline void sweep()
{
    constexpr int n=480, sr=48000, blocks=300;
    for (int os : {0,2})
    {
        Processor p;
        set(p,"sat_drive",18); set(p,"sat_char",.75f); set(p,"sat_on",1); set(p,"sat_mix",1);
        p.setOversamplingOrder(os);
        p.prepareToPlay(sr,n);
        Buffer x(2,n);
        juce::MidiBuffer midi;
        std::vector<float> data;
        double phase=0,power=0;
        for(int b=0;b<blocks;++b)
        {
            x.clear();
            for(int i=0;i<n;++i)
            {
                const double t=double(b*n+i)/(n*blocks);
                phase+=2*pi*350*std::pow(14.,t)/sr;
                x.setSample(0,i,float(.5*std::sin(phase)));
            }
            p.processBlock(x,midi);
            for(int i=0;i<n;++i)
            {
                const float y=x.getSample(0,i);
                power+=double(y)*y;
                data.push_back(y);
            }
        }
        require(std::isfinite(power) && power>1,"invalid SAT sweep");
        const double scale=.06/std::sqrt(power/data.size());
        for(auto& y:data) y=float(y*scale);
        CompareProbe::example(os==0?"sat-sweep-1x":"sat-sweep-4x",data);
    }
}
inline void run() { memory(); switching(); oldSwitch(); chain(); filters(); spectrum(); sweep(); }
}
