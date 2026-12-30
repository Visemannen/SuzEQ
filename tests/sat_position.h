#pragma once
#include <chrono>

// A host-free test. Keep all normalisation and timing outside the processor.
namespace SatPosition
{
constexpr int n=240;
constexpr double tau=juce::MathConstants<double>::twoPi;

void init(Processor& p,int order,bool pre,int hz,int size)
{
    set(p,"b11_on",1); set(p,"b11_type",0); set(p,"b11_freq",float(hz));
    set(p,"b11_gain",6); set(p,"b11_q",1);
    set(p,"sat_on",1); set(p,"sat_drive",18); set(p,"sat_mix",1);
    set(p,"sat_out",0); set(p,"sat_char",0); set(p,"sat_pos",float(pre));
    p.setOversamplingOrder(order);
    p.prepareToPlay(48000,size);
}

void tone(Buffer& x,int hz)
{
    for (int i=0;i<x.getNumSamples();++i)
    {
        const double phase=tau*hz*i/48000;
        x.setSample(0,i,float(.2*std::cos(phase)));
        x.setSample(1,i,float(.2*std::sin(phase)));
    }
}

void automate(Processor& p,bool pre)
{
    SuzEQ::HostInput queue(true);
    set(p,"sat_pos",float(pre));
}

void firstBlock()
{
    juce::MidiBuffer midi;
    for (int order=0;order<=4;++order)
    for (int size : {64,512,1024})
    for (bool pre : {false,true})
    {
        Processor p,ref,original,saved;
        init(p,order,!pre,1000,size);
        init(original,order,!pre,1000,size);
        init(ref,order,pre,1000,size);
        automate(p,pre);
        Buffer x(2,size);
        tone(x,1000);
        Buffer y(x),z(x);
        p.processBlock(x,midi);
        ref.processBlock(y,midi);
        original.processBlock(z,midi);
        float change=0;
        for (int ch=0;ch<2;++ch)
        for (int i=0;i<size;++i)
        {
            const float sample=x.getSample(ch,i);
            require(std::isfinite(sample) && sample==y.getSample(ch,i),"first SAT routing differs");
            change=std::max(change,std::abs(sample-z.getSample(ch,i)));
        }
        require(change>.001f,"first SAT automation inaudible");
        LiveChecks::roundTrip(p,saved);
        require(saved.getAPVTS().getRawParameterValue("sat_pos")->load()==float(!pre)
                && saved.getOversamplingOrder()==order,"first SAT automation changed project");
    }
    std::cout<<"PASS 30 SAT first blocks PRE/POST, audible routing, unchanged base and OS\n";
}

double bin(const Buffer& x,int hz)
{
    double a=0,b=0;
    for (int i=0;i<n;++i)
    {
        const double angle=tau*hz*i/48000, s=x.getSample(0,i);
        a+=s*std::cos(angle);
        b+=s*std::sin(angle);
    }
    return 2*std::hypot(a,b)/n;
}

void study()
{
    using Clock=std::chrono::steady_clock;
    juce::MidiBuffer midi;
    for (int order=0;order<=4;++order)
    for (bool pre : {false,true})
    {
        Processor p;
        init(p,order,pre,7000,n);
        Buffer src(2,n),x(2,n);
        tone(src,7000);
        auto block=[&]{
            x.makeCopyOf(src,true);
            p.processBlock(x,midi);
        };
        for (int i=0;i<80;++i) block();
        const double rms=x.getRMSLevel(0,0,n);
        require(rms>0 && rms<1 && !p.getEQProcessor().outputProtection().status().muted(),"invalid SAT output");
        const double scale=std::pow(10.,-24./20)/rms;
        x.applyGain(float(scale));
        require(std::abs(20*std::log10(x.getRMSLevel(0,0,n))+24)<.001,"SAT RMS mismatch");
        const double fundamental=bin(x,7000);
        require(fundamental>.05,"missing fundamental");
        const auto relative=[&](int hz){return 20*std::log10(std::max(1.e-12,bin(x,hz)/fundamental));};
        // The odd fifth harmonic at 35 kHz folds to 13 kHz at 48 kHz.
        // This is a marker, not a measure of total aliasing.
        const auto third=relative(21000), image=relative(13000);
        // A coherent tone has only the fundamental and its third harmonic
        // below Nyquist for this symmetric shaper. Sum all other AC bins.
        double other=0;
        for (int hz=200;hz<=24000;hz+=200)
            if (hz!=7000 && hz!=21000)
            {
                const double ratio=bin(x,hz)/fundamental;
                other+=ratio*ratio*(hz==24000?.5:1.);
            }
        require(other>0 && std::isfinite(other),"invalid residual energy");
        const auto peak=20*std::log10(x.getMagnitude(0,n));
        require(peak<0,"matched level clipped");
        std::array<double,9> times{};
        for (auto& time : times)
        {
            const auto start=Clock::now();
            for (int i=0;i<100;++i) block();
            time=std::chrono::duration<double,std::micro>(Clock::now()-start).count()/100;
        }
        std::sort(times.begin(),times.end());
        std::cout<<"SAT_LEVEL "<<(1<<order)<<" "<<(pre?"PRE":"POST")<<" "<<20*std::log10(scale)
                 <<" "<<peak<<" "<<third<<" "<<image<<" "<<10*std::log10(other)
                 <<" "<<times[4]<<" "<<p.getLatencySamples()<<"\n";
    }

    // One period per block. Switch at the maximum in one channel and at a
    // zero crossing in the other. Compare with both stable paths at 200 Hz.
    for (int order=0;order<=4;++order)
    {
        Processor p;
        init(p,order,false,200,n);
        Buffer src(2,n),x(2,n);
        tone(src,200);
        Buffer post(2,n),before(2,n);
        std::vector<float> raw;
        float prev[2]{},stable=0,steps[2]{},rapid=0;
        bool pre=false;
        for (int b=0;b<192;++b)
        {
            const bool flip=b==80 || b==160 || b>=176;
            if (flip) { pre=!pre; automate(p,pre); }
            x.makeCopyOf(src,true);
            p.processBlock(x,midi);
            require(!p.getEQProcessor().outputProtection().status().muted(),"stopped SAT switch");
            if (b==79) post.makeCopyOf(x,true);
            if (b==159) before.makeCopyOf(x,true);
            if (order==0 && b>=24 && b<176)
                raw.insert(raw.end(),x.getReadPointer(0),x.getReadPointer(0)+n);
            for (int ch=0;ch<2;++ch)
            for (int i=0;i<n;++i)
            {
                const auto sample=x.getSample(ch,i);
                require(std::isfinite(sample),"invalid SAT switch");
                const float jump=std::abs(sample-prev[ch]);
                if (b==79 || b==159) stable=std::max(stable,jump);
                if (b==80 || b==160) steps[int(pre)]=std::max(steps[int(pre)],jump);
                if (b>=176) rapid=std::max(rapid,jump);
                prev[ch]=sample;
            }
        }
        require(stable>0,"missing steady SAT output");
        std::cout<<"SAT_STEP "<<(1<<order)<<" "<<stable<<" "<<steps[1]<<" "<<steps[0]<<" "<<rapid;
        // Offline reference only. Reuse the two settled cycles of this
        // strictly periodic input. No second DSP path runs in the plug-in.
        for (int length : {240,480,960})
        {
            std::vector<float> demo;
            CompareProbe::Slope slope[2];
            for (int b=24;b<176;++b)
            for (int i=0;i<n;++i)
            {
                const double t=std::clamp(((b-(b<160?80:160))*n+i)/double(length-1),0.,1.);
                const double w=.5+(b<160?-.5:.5)*std::cos(.5*tau*t);
                for (int ch=0;ch<2;++ch)
                {
                    const auto v=float((1-w)*post.getSample(ch,i)+w*before.getSample(ch,i));
                    slope[ch].push(v,b>24);
                    if (order==0 && ch==0 && length==480) demo.push_back(v);
                }
            }
            const auto peak=std::max(slope[0].peak,slope[1].peak);
            require(peak<=stable*1.1f,"SAT reference fade jump");
            std::cout<<" "<<peak;
            if (!demo.empty())
            {
                require(demo.size()==raw.size(),"SAT demo length");
                CompareProbe::example("sat-position-current",raw);
                CompareProbe::example("sat-position-reference-10ms",demo);
            }
        }
        std::cout<<"\n";
    }
}
}
