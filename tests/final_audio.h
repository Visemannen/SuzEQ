#pragma once

namespace FinalAudio
{
// Replay a root-only 1.0 sound, a pre-blend sound and a fresh sound.
// Change only the selected route. The two fixed routes bound natural steps
// at the same sample, including the input transient and converter delay.
inline void positions()
{
    juce::MidiBuffer midi;
    for (int order : {0,2})
    for (int spacing : {240,32})
    {
        double extra[3]{};
        for (int variant=0;variant<3;++variant)
        {
            std::unique_ptr<Processor> paths[3];
            for (int j=0;j<3;++j)
            {
                Processor seed;
                SatPosition::init(seed,order,j==1,200,127);
                auto state=SatTiming::xml(seed);
                if (variant<2) state->removeAttribute("satBlend");
                if (variant==0)
                {
                    for (auto key:{"dspRevision","satTiming","cleanStart","directStart","duplicateMono"})
                        state->removeAttribute(key);
                    state->deleteAllChildElementsWithTagName("Snapshots");
                }
                auto& p=paths[j];
                p=std::make_unique<Processor>();
                SatTiming::restore(*p,*state,true);
                auto saved=SatTiming::xml(*p);
                require(saved->hasAttribute("satBlend")== (variant==2) &&
                        saved->hasAttribute("satTiming")== (variant!=0),"SAT recall mode");
                p->prepareToPlay(48000,127);
            }
            float previous[3][2]{};
            int offset=0;
            for (int k=-40;k<32;++k)
            {
                const int size=k<0?240:spacing;
                Buffer x(2,size);
                for(int c=0;c<2;++c) for(int i=0;i<size;++i)
                    x.setSample(c,i,float(.2*std::cos(SatPosition::tau*((offset+i)/240.-c*.25))));
                offset+=size;
                Buffer y(x),z(x);
                if(k>=0) SatPosition::automate(*paths[2],k%2==0);
                paths[0]->processBlock(x,midi);
                paths[1]->processBlock(y,midi);
                paths[2]->processBlock(z,midi);
                for(int c=0;c<2;++c) for(int i=0;i<size;++i)
                {
                    if(k<0) require(x.getSample(c,i)==z.getSample(c,i),"changed SAT startup");
                    auto delta=[&](Buffer& b,int j)
                    {
                        const auto v=b.getSample(c,i);
                        require(std::isfinite(v) && std::abs(v)<1,"SAT tone level");
                        const auto d=std::abs(double(v)-previous[j][c]);
                        previous[j][c]=v;
                        return d;
                    };
                    const auto step=delta(z,2)-std::max(delta(x,0),delta(y,1));
                    if(k>=0) extra[variant]=std::max(extra[variant],step);
                }
            }
        }
        std::cout<<"SAT tone "<<(1<<order)<<" "<<spacing<<" "<<extra[0]<<" "<<extra[1]<<" "<<extra[2]<<"\n";
        require(extra[0]>.001 && extra[1]>.001 && extra[2]<std::min(extra[0],extra[1]),"SAT switch control failed");
    }
}

// Independent linear ramps and one-pole DC reference for the four SAT knobs.
inline void controls()
{
    Processor p;
    double worst=0;
    for(int rate:{44100,48000,96000,192000})
    {
        SuzEQ::SaturationProcessor sat;
        sat.prepare(p.getAPVTS(),rate,127);
        auto s=sat.readSettings();
        s.on=true;
        sat.applySettings(s,false,true,true);
        const double g=std::tan(Quality::pi*2/rate);
        const double a=g/(1+g);
        const int length=rate/100;
        // Parameter normalisation can move the nominal 0 dB trim by a few ulps.
        double dc[2]{},drive=std::pow(10.,s.drive/20.),mix=s.mix;
        double trim=std::pow(10.,s.out/20.),chr=s.character;
        int pos=0;
        for(int k=0;k<6;++k)
        {
            s.drive=k%2?0.f:24.f;
            s.out=k%2?-12.f:6.f;
            s.character=k%2?0.f:1.f;
            s.mix=k%2?0.f:1.f;
            sat.applySettings(s,false,true,true);
            const auto initialDrive=drive,initialMix=mix,initialTrim=trim,initialChr=chr;
            const int count=(k==2 || k==3)?length/3:length+129;
            for(int j=0;j<count;j+=127)
            {
                double x[2][127],y[2][127];
                const int n=std::min(count-j,127);
                for(int i=0;i<n;++i,++pos)
                {
                    x[0][i]=y[0][i]=.21*std::cos(SatPosition::tau*173*pos/rate);
                    x[1][i]=y[1][i]=.08*std::sin(SatPosition::tau*3121*pos/rate);
                }
                sat.processBlock(y[0],y[1],n);
                for(int i=0;i<n;++i)
                {
                    const double u=std::min(1.,double(j+i+1)/length);
                    drive=initialDrive*(1-u)+u*std::pow(10.,s.drive/20.);
                    trim=initialTrim*(1-u)+u*std::pow(10.,s.out/20.);
                    mix=initialMix*(1-u)+u*s.mix;
                    chr=initialChr*(1-u)+u*s.character;
                    for(int c=0;c<2;++c)
                    {
                        const double v=x[c][i],d=v>0?drive*(1+chr*.5):drive;
                        const double wet=std::tanh(v*d)/d;
                        const double next=(1-2*a)*dc[c]+2*a*(chr>0?wet:0.);
                        const double expected=v*(1-mix)+mix*trim*(wet-(dc[c]+next)/2);
                        dc[c]=next;
                        require(std::isfinite(y[c][i]),"SAT sweep invalid");
                        worst=std::max(worst,std::abs(expected-y[c][i]));
                    }
                }
            }
        }
    }
    std::cout<<"SAT controls max "<<worst<<"\n";
    require(worst<1.e-9,"SAT control ramp or wet path");
}

// All ordered changes between the eight filters and bypass. Use the actual
// input on parallel paths with an independently calculated 10 ms curve.
inline void filters()
{
    using namespace SuzEQ;
    double worst=0,peak=0;
    int cases=0;
    for(int rate:{44100,96000}) for(int src=-1;src<8;++src) for(int dst=-1;dst<8;++dst)
    {
        if(src==dst)continue;
        FilterParams a,b;
        a.sampleRate=b.sampleRate=rate;
        a.type=FilterType(std::max(src,0)); b.type=FilterType(std::max(dst,0));
        a.gainDb=-9; b.gainDb=9; a.freqHz=41; b.freqHz=2700;
        a.q=1.5; b.q=.8; a.slopeIndex=0; b.slopeIndex=7;
        BandProcessor left,right;
        left.prepare(rate,127); right.prepare(rate,127);
        left.startSilent(a,true); right.startSilent(b,true);
        SwitchingBand live;
        live.prepare(rate,127);
        live.update(a,src>=0,3,false,true,true);
        const int length=rate/100;
        for(int t=-length*3;t<length*2;)
        {
            if(t==0) live.update(b,dst>=0,3,true,true);
            const int n=std::min(127,(t<0?0:2*length)-t);
            double x[2][127],ref[2][127];
            for(int i=0;i<n;++i)
            {
                const double l=.02*std::cos(SatPosition::tau*31*(t+i)/rate);
                const double r=.01*std::sin(SatPosition::tau*4001*(t+i)/rate)+(t+i==11?.03:0.);
                x[0][i]=l; x[1][i]=r;
                double al=l,ar=r,bl=l,br=r;
                if(src>=0) left.processStereoSample(l,r,al,ar);
                if(dst>=0 && t>=0) right.processStereoSample(l,r,bl,br);
                const auto f=std::clamp(double(t+i+1)/length,0.,1.);
                const auto w=f*f*(3-2*f);
                ref[0][i]=(1-w)*al+w*bl;
                ref[1][i]=(1-w)*ar+w*br;
            }
            if(live.active())live.processBlock(x[0],x[1],n);
            for(int i=0;i<n;++i)for(int c=0;c<2;++c)
            {
                require(std::isfinite(x[c][i]),"invalid band switch");
                worst=std::max(worst,std::abs(ref[c][i]-x[c][i]));
                peak=std::max(peak,std::abs(x[c][i]));
            }
            t+=n;
        }
        ++cases;
    }
    std::cout<<"Filter routes "<<cases<<" error "<<worst<<" peak "<<peak<<"\n";
    require(cases==144 && worst<1.e-7 && peak<1,"filter route mismatch");
}

// Opposite-polarity tones on exact bins. Check the real taps before Output,
// including a low bin where the two window lobes remain separated.
inline void spectrum()
{
    using namespace SuzEQ;
    juce::MidiBuffer midi;
    double worst=0;
    for(int rate:{44100,48000,96000}) for(int bin:{4,83,851})
    {
        Processor p;
        const double hz=double(rate)*bin/FFT_SIZE;
        set(p,"b11_freq",float(hz)); set(p,"b11_gain",6); set(p,"out_gain",-12);
        p.prepareToPlay(rate,127);
        auto& scope=p.getEQProcessor().getSpectrumAnalyzer();
        Buffer x(2,FFT_SIZE);
        for(int k=0;k<8;++k)
        {
            if(k==7)scope.setActive(true);
            for(int i=0;i<FFT_SIZE;++i)
            {
                const auto v=float(.1*std::sin(SatPosition::tau*i*bin/FFT_SIZE));
                x.setSample(0,i,v); x.setSample(1,i,-v);
            }
            p.processBlock(x,midi);
        }
        SpectrumBins bins;
        require(scope.processFFTOnUIThread(bins,0),"missing spectrum");
        auto peak=[](auto& data){return std::max_element(data.begin(),data.end())-data.begin();};
        require(peak(bins.preEQ)==bin && peak(bins.postEQ)==bin,"wrong frequency bin");
        worst=std::max({worst,std::abs(Quality::db(bins.preEQ[bin])+20),
                       std::abs(Quality::db(bins.postEQ[bin])+14),
                       std::abs(Quality::db(x.getRMSLevel(0,0,FFT_SIZE)*std::sqrt(2.))+26)});
    }
    std::cout<<"Spectrum and final level max dB "<<worst<<"\n";
    require(worst<.005,"wrong Input, Processed or Output level");
}

// Rapid live recalls compared with direct parameter changes on a separate
// processor. Include a preset replacement, Reset and undo while playing.
inline void bank()
{
    Processor p,ref,seed,saved;
    auto values=[](Processor& q,int i)
    {
        set(q,"b11_freq",float(55+678*i)); set(q,"b11_type",float(i%8));
        set(q,"b11_gain",float(i%2?-18:18)); set(q,"b11_q",float(.5+i*.06));
        set(q,"b11_slope",float(i%8)); set(q,"out_gain",float(i%2?-20:6));
        set(q,"sat_pos",float(i%2)); set(q,"sat_on",float(i%3!=0));
        set(q,"sat_drive",float(i%2?24:0)); set(q,"sat_char",float(i%2));
    };
    for(int i=0;i<26;++i)
    {
        if(i==1)LiveChecks::choose(seed,'B');
        if(i>1)require(LiveChecks::add(seed),"add slot");
        values(seed,i);
    }
    LiveChecks::roundTrip(seed,p);
    values(ref,25);
    for(auto* q:{&p,&ref}) q->prepareToPlay(48000,127);
    juce::MidiBuffer midi;
    double worst=0,peak=0;
    int pos=0;
    auto play=[&](int size)
    {
        Buffer a(2,size);
        for(int i=0;i<size;++i,++pos)
        {
            a.setSample(0,i,float(.007*std::sin(pos*.006)));
            a.setSample(1,i,float(.005*std::cos(pos*.34)));
        }
        Buffer b(a);
        p.processBlock(a,midi); ref.processBlock(b,midi);
        for(int c=0;c<2;++c)for(int i=0;i<size;++i)
        {
            require(std::isfinite(a.getSample(c,i)) && std::isfinite(b.getSample(c,i)),"bank invalid");
            peak=std::max(peak,std::abs(double(a.getSample(c,i))));
            worst=std::max(worst,std::abs(double(a.getSample(c,i))-b.getSample(c,i)));
        }
        require(!p.getEQProcessor().outputProtection().status().muted(),"bank muted");
    };
    play(4096);
    for(int i=0;i<52;++i)
    {
        const int id=(i*17)%26;
        LiveChecks::choose(p,char('A'+id)); values(ref,id);
        play(i<26?31+i:2049);
    }
    const auto letter=p.snapshotView().active();
    require(LiveChecks::edit(p,[&](auto& b){return b.replace(letter,b.sound('C'),"Clear");}),"live preset");
    values(ref,2); play(99);
    require(LiveChecks::edit(p,[&](auto& b){return b.flat(letter,p.getDefaultAPVTSState());}),"live reset");
    Processor defaults;
    for(auto* param:defaults.getParameters())
        ref.getParameters()[param->getParameterIndex()]->setValueNotifyingHost(param->getValue());
    play(63);
    require(LiveChecks::edit(p,[](auto& b){return b.undo();}),"live undo");
    values(ref,2); play(8192);
    LiveChecks::roundTrip(p,saved);
    require(saved.snapshotView().origin(letter)=="Clear" && saved.snapshotView().size()==26,"bank save");
    std::cout<<"A-Z rapid recalls, replace, reset, undo error "<<worst<<" peak "<<peak<<"\n";
    require(worst<2.e-6 && peak>0 && peak<1,"live bank diverged from direct edits");
}

inline void upperBand()
{
    juce::MidiBuffer midi;
    double worst=0;
    for(int rate:{44100,48000}) for(float q:{.5f,1.f,4.f,40.f})
    {
        Processor p;
        for(int i=0;i<3;++i)
        {
            auto put=[&](const char* id,float v){set(p,ParamIDs::bandParam(i,id).toRawUTF8(),v);};
            put("on",1); put("freq",float(16000+i*2000));
            put("type",i==0?3.f:i==1?4.f:7.f); put("gain",i==1?-4.f:6.f); put("q",q);
        }
        const int n=rate/100;
        p.prepareToPlay(rate,127);
        const double hz[]{18000,20000};
        double graph[2];
        p.getEQProcessor().getDisplayFrequencyResponse(hz,graph,2);
        Buffer x(2,n),src(2,n);
        for(int c=0;c<2;++c)for(int i=0;i<n;++i)
            src.setSample(c,i,float(.002*std::sin(SatPosition::tau*i*hz[c]/rate)));
        for(int k=0;k<32;++k){ x.makeCopyOf(src); p.processBlock(x,midi); }
        for(int c=0;c<2;++c)
        {
            const double level=Quality::db(x.getRMSLevel(c,0,n)/src.getRMSLevel(c,0,n));
            require(std::isfinite(level) && std::isfinite(graph[c]),"invalid high shelf level");
            worst=std::max(worst,std::abs(level-graph[c]));
        }
    }
    std::cout<<"Shelf and Tilt 18-20 kHz error dB "<<worst<<"\n";
    require(worst<.001,"stacked shelf/tilt curve mismatch");
}


// A stopped host can feed silence using the previous cursor's SAT route.
// Start in the middle of a pulse, or one sample before the next change.
inline void stoppedStart()
{
    juce::MidiBuffer midi;
    for(int order:{0,2}) for(bool pre:{false,true}) for(int pulse:{1,64,128})
    for(int mode=0;mode<4;++mode)
    {
        LiveChecks::Playing head,other;
        Processor p,ref;
        SatPosition::init(p,order,!pre,200,127);
        SatPosition::init(ref,order,mode==0?pre:!pre,200,127);
        p.setPlayHead(&head);
        if(mode!=1) ref.setPlayHead(&other);
        head.running=mode==1;
        for(int i=0;i<4;++i)
        {
            Buffer a(2,32);
            a.clear();
            if(mode==2 || (mode==3 && !i)) SatPosition::tone(a,200);
            Buffer b(a);
            p.processBlock(a,midi);
            ref.processBlock(b,midi);
        }
        head.running=true;
        ref.setPlayHead(&other);
        SatTiming::Points points{{{0,double(pre)},{pulse,double(!pre)}}};
        SuzEQ::SatQueue queue;
        queue.bind(&points,!pre);
        Buffer a(2,512);
        SatPosition::tone(a,200);
        Buffer b(a);
        {
            SuzEQ::SatQueue::Scope scope(queue);
            p.processBlock(a,midi);
            ref.processBlock(b,midi);
        }
        for(int c=0;c<2;++c) for(int i=0;i<512;++i)
            require(a.getSample(c,i)==b.getSample(c,i),"SAT after silent stop or live monitor");
    }
    std::cout<<"PASS 48 SAT starts after idle silence, running silence live monitor and tail\n";
}


// Bell with simultaneous gain, frequency and Q movement. Recreate the nominal
// 20 ms interpolation and 4-sample coefficient clock outside BandProcessor.
inline void sweeps()
{
    using namespace SuzEQ;
    double worst=0,peak=0;
    for(int rate:{44100,48000,96000,192000})
    {
        BandProcessor band;
        band.prepare(rate,127);
        FilterParams start;
        start.sampleRate=rate;
        start.type=FilterType::Bell;
        start.freqHz=50; start.q=.5; start.gainDb=-12;
        band.startSilent(start,true);
        BiquadCoeffs coeff{};
        int clock=0;
        double s[2]{},t[2]{};
        for(int k=0;k<6;++k)
        {
            auto end=start;
            end.freqHz=k%2?50.:18000.;
            end.gainDb=k%2?-12.:12.;
            end.q=k%2?.5:8.;
            band.setParameters(end,true);
            const int length=rate/50,n=k==2?117:k==3?43:length+403;
            auto at=[&](int i)
            {
                const double u=std::min(1.,double(i)/length);
                auto v=start;
                v.freqHz*=std::pow(end.freqHz/start.freqHz,u);
                v.q*=std::pow(end.q/start.q,u);
                v.gainDb+=u*(end.gainDb-start.gainDb);
                return v;
            };
            for(int j=0;j<n;j+=127)
            {
                const int count=std::min(127,n-j);
                double x[2][127],expected[2][127];
                for(int i=0;i<count;++i,++clock)
                {
                    if(clock%4==0)coeff=computeSingleSectionBiquad(at(j+i+1));
                    for(int c=0;c<2;++c)
                    {
                        const double v=x[c][i]=.01*std::cos(SatPosition::tau*clock*(c?6100:33)/rate);
                        const auto y=expected[c][i]=coeff.b0*v+s[c];
                        s[c]=coeff.b1*v-coeff.a1*y+t[c];
                        t[c]=coeff.b2*v-coeff.a2*y;
                    }
                }
                band.processBlock(x[0],x[1],count);
                for(int c=0;c<2;++c)for(int i=0;i<count;++i)
                {
                    require(std::isfinite(x[c][i]),"sweep invalid");
                    worst=std::max(worst,std::abs(x[c][i]-expected[c][i]));
                    peak=std::max(peak,std::abs(x[c][i]));
                }
            }
            start=at(n);
        }
    }
    std::cout<<"EQ sweep max "<<worst<<" peak "<<peak<<"\n";
    require(worst<1.e-7 && peak<1,"frequency, gain or Q sweep mismatch");
}

inline void shortMatch()
{
    using namespace SuzEQ;
    for(int offset:{0,143520})
    {
        auto take=std::make_unique<ChangeCapture::Take>(48000,0,1,0);
        take->mono=true;
        for(int i=0;i<480;++i)
        {
            const float x=float(.2*std::sin(SatPosition::tau*i/48));
            take->audio.setSample(0,offset+i,x);
            take->audio.setSample(2,offset+i,.5f*x);
        }
        MatchAnalysis report(std::move(take));
        while(!report.advance()){}
        require(report.valid && std::abs(report.input-report.processed-6.0206)<.0001,"short Match level");
    }
    std::cout<<"PASS 10 ms phrase at either edge of a three second take\n";
}

inline void run()
{
    positions();
    stoppedStart();
    controls();
    filters();
    sweeps();
    shortMatch();
    upperBand();
    bank();
    spectrum();
}
}
