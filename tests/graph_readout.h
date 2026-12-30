#pragma once

namespace GraphReadout
{
using namespace juce;
using namespace CurveAudit;

// Independent prototype values in the visible range, including the shoulders
// between adjacent mesh samples, the 20 kHz boundary and all cut orders.
void sweep()
{
    int cases=0, failed=0;
    double worst=0;
    for (double rate:{44100.,48000.,96000.,192000.})
    for (int order=0;order<=4;++order)
    for (int type=0;type<8;++type)
    for (double hz:{20.,1000.,18000.,20000.})
    for (int variant=0;variant<(type==1 || type==2 ? 10 : 4);++variant)
    {
        SuzEQ::FilterParams b;
        b.sampleRate=rate*(1<<order);
        b.type=SuzEQ::FilterType(type);
        b.freqHz=hz;
        b.q=variant==0?.025:variant==1?.707:40.;
        b.gainDb=variant%2 ? 30.:-30.;
        b.slopeIndex=variant<8?variant:(variant-8)*2;
        b.legacyCuts=variant>=8;
        SuzEQ::DisplayCurve curve;
        curve.bands.push_back(b);
        curve.sample(888);
        double error=0;
        const double centre=std::tan(Quality::pi*b.freqHz/b.sampleRate);
        for (size_t i=1;i<curve.x.size();++i)
        {
            require(curve.x[i]>curve.x[i-1] && std::isfinite(curve.db[i]+curve.db[i-1]),"bad graph coordinate");
            const auto x=(double(curve.x[i-1])+curve.x[i])*.5;
            const auto f=20*std::pow(1000.,x/888);
            const double r=std::tan(Quality::pi*f/b.sampleRate)/centre;
            double target;
            if (type==1 || type==2)
            {
                const double u=type==1?1/r:r;
                const int poles[]={1,2,3,4,6,8,12,16};
                const auto power=b.legacyCuts?(1+u*u)*(1+u*u*u*u):1+std::pow(u,2*poles[b.slopeIndex]);
                target=-10*std::log10(power);
            }
            else target=Quality::db(Quality::prototype(type,r,b.gainDb,b.q));
            const auto a=std::clamp(curve.db[i-1],-36.,36.);
            const auto z=std::clamp(curve.db[i],-36.,36.);
            error=std::max(error,std::abs(std::clamp(target,-30.,30.)-std::clamp(.5*(a+z),-30.,30.)));
        }
        if (error>.1 && ++failed<=12)
            std::cout<<"GRAPH miss type="<<type<<" rate="<<b.sampleRate<<" hz="<<hz<<" case="<<variant<<" dB="<<error<<"\n";
        worst=std::max(worst,error);
        ++cases;
    }
    std::cout<<"GRAPH "<<cases<<" filter/rate/edge cases, errors above 0.1 dB="<<failed<<" max="<<worst<<" dB\n";
    require(cases==3520 && !failed,"graph sweep failed");
}

struct Capture : Recorder
{
    using Recorder::Recorder;
    Path detail;
    void strokePath(const Path& path,const PathStrokeType& stroke,const AffineTransform& transform) override
    {
        if (stroke.getStrokeThickness()==1.8f) detail=path;
        Recorder::strokePath(path,stroke,transform);
    }
};

void editor()
{
    BandDrag::Fixture f;
    auto& p=f.p;
    auto& graph=f.graph;
    p.setOversamplingOrder(0);
    configure(p,6,5,1000,0,40);
    configure(p,11,0,18000,12,40);
    graph.setActiveBand(11);
    if (graph.getGainLimit()==12) click(*f.editor,String::charToString(0xb1)+"12 dB");
    LayoutAudit::settle();
    MemoryBlock before,after;
    p.getStateInformation(before);
    GestureCounter events;
    for (auto* param:p.getParameters()) param->addListener(&events);
    int cases=0;
    for (bool small:{true,false})
    {
        f.editor->setSize(small?912:1400,small?380:650);
        tick();
        for (int index:{6,11})
        for (bool zoom:{false,true})
        {
            graph.setActiveBand(index);
            graph.setBandDetail(zoom);
            Image image(Image::RGB,graph.getWidth(),graph.getHeight(),true,SoftwareImageType{});
            Capture capture(image);
            Graphics g(capture);
            graph.paintEntireComponent(g,true);
            auto actual=extract(capture.main);
            require(capture.detail.isEmpty()!=zoom,"wrong detail visibility");
            for (int j:{6,11})
            {
                double hz=j==6?1000.:18000.;
                const auto point=Point<int>{int(graph.freqToX(float(hz))),int(graph.gainToY(j==6?0.f:12.f))};
                require(f.hit(point).getBandIndex()==j && f.hit(f.centre(j)).getBandIndex()==j,"number or anchor missed");
                const auto value=read(actual,std::log10(hz/20.)/3,graph.getHeight()*.5,graph.getHeight()/60.,30);
                require(std::abs(value-(j==6?-30:12))<.1,"combined graph centre");
            }
            if (zoom)
            {
                const auto box=capture.detail.getBounds();
                require(box.getWidth()>100 && box.getHeight()>50 && box.getHeight()<graph.getHeight(),"bad detail extent");
                Path::Iterator it(capture.detail);
                int n=0;
                while (it.next())
                {
                    if (n==512) require(std::abs(it.y1-(index==6?box.getBottom():box.getY()))<.05,"detail missed peak");
                    ++n;
                }
                require(n==1025,"detail resolution");
            }
            LayoutAudit::render(*f.editor,String("Curve-")+(zoom?"Detail-":"Direct-")+(small?"small-":"large-")+String(index+1));
            ++cases;
        }
    }
    p.getStateInformation(after);
    for (auto* param:p.getParameters()) param->removeListener(&events);
    require(before==after && !events.starts && !events.changes && !events.ends,"readout edited sound or project");
    for (int order=0;order<5;++order)
    {
        p.setOversamplingOrder(order);
        tick();
        for (float freq:{20.f,1000.f,18000.f,20000.f})
        {
            set(p,"b11_freq",freq);
            tick();
            require(f.hit(f.centre(11)).getBandIndex()==11,"high Q number lost");
            if (freq==1000) require(f.hit(f.centre(6)).getBandIndex()==6,"overlap stole notch");
        }
    }
    set(p,"b11_freq",18000);
    tick();
    BandDrag::Watch frequency(p,"b11_freq"),gain(p,"b11_gain");
    f.drag(f.centre(11),{{-2,0},{-6,0},{-10,0}});
    require(frequency.gesture() && gain.silent(),"detail drag crossed axes");
    std::cout<<"PASS "<<cases<<" Direct/Detail views, peaks, high Q drag, 5 OS orders, edges and no writes\n";
}

void timing()
{
    Processor p;
    p.setOversamplingOrder(0);
    p.prepareToPlay(48000,512);
    for (int i=0;i<24;++i)
        configure(p,i,i%5==0?5:0,float(28*std::pow(1.32,i)),i%2?12.f:-12.f,40);
    EQGraphComponent graph(p);
    graph.setSize(1040,360);
    graph.setActiveBand(11);
    Image frame(Image::RGB,1040,360,true,SoftwareImageType{});
    Graphics g(frame);
    LayoutAudit::settle();
    for (bool zoom:{false,true})
    {
        graph.setBandDetail(zoom);
        std::vector<double> update,paint;
        for (int i=0;i<32;++i)
        {
            set(p,"b11_freq",600.f+i*11);
            Thread::sleep(20);
            auto t=Time::getMillisecondCounterHiRes();
            Timer::callPendingTimersSynchronously();
            auto u=Time::getMillisecondCounterHiRes();
            graph.paintEntireComponent(g,true);
            auto v=Time::getMillisecondCounterHiRes();
            update.push_back(u-t);
            paint.push_back(v-u);
        }
        std::sort(update.begin(),update.end());
        std::sort(paint.begin(),paint.end());
        std::cout<<"GRAPH median 24 bands "<<(zoom?"Detail":"Direct")<<" update ms="<<update[16]
                 <<" software paint ms="<<paint[16]<<" p95 update="<<update[30]<<" paint="<<paint[30]<<"\n";
        LayoutAudit::render(graph,zoom?"Curve-24-Detail":"Curve-24-Direct");
    }
}

void spectrum()
{
    Processor p;
    p.setOversamplingOrder(0);
    p.prepareToPlay(48000,512);
    configure(p,6,5,1000,0,40);
    configure(p,11,0,18000,12,40);
    configure(p,2,0,100,4,1.3f);
    configure(p,9,0,3500,-3,1.7f);
    SuzEQLookAndFeel look;
    EQGraphComponent graph(p);
    graph.setLookAndFeel(&look);
    graph.setSize(1040,360);
    graph.setActiveBand(11);
    Buffer audio(2,512);
    MidiBuffer midi;
    Random random(4312);
    for (int i=0;i<64;++i)
    {
        for (int j=0;j<audio.getNumSamples();++j)
        {
            const auto v=(random.nextFloat()-.5f)*.03f;
            audio.setSample(0,j,v);
            audio.setSample(1,j,v);
        }
        p.processBlock(audio,midi);
        if (i%4==3) tick();
    }
    for (int skin=0;skin<SuzEQLookAndFeel::Count;++skin)
    {
        look.apply(SuzEQLookAndFeel::Skin(skin));
        for (bool zoom:{false,true})
        {
            graph.setBandDetail(zoom);
            Image image(Image::RGB,1040,360,true,SoftwareImageType{});
            Capture capture(image);
            Graphics g(capture);
            graph.paintEntireComponent(g,true);
            require(!capture.main.isEmpty() && capture.detail.isEmpty()!=zoom,"skin graph missing");
            LayoutAudit::render(graph,String("Curve-")+look.colours().name+(zoom?"-Detail":"-Direct"));
        }
    }
    graph.setLookAndFeel(nullptr);
    std::cout<<"PASS 12 graph renders with spectrum input, 6 skins\n";
}

int run()
{
    editor();
    timing();
    sweep();
    spectrum();
    return 0;
}
}
