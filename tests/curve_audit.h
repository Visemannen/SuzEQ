#pragma once

// Diagnostic for the actual centreline sent to JUCE, before stroke width,
// rasterisation, nodes or the analyser. No hooks in the plug-in.
namespace CurveAudit
{
using namespace juce;
using Line = std::vector<Point<float>>;
struct Recorder : LowLevelGraphicsSoftwareRenderer
{
    explicit Recorder(const Image& image) : LowLevelGraphicsSoftwareRenderer(image) {}
    Path main, thumbnail;
    void strokePath(const Path& path,const PathStrokeType& stroke,const AffineTransform& transform) override
    {
        if (stroke.getStrokeThickness()==2.1f) main=path;
        if (stroke.getStrokeThickness()==1.5f && path.getBounds().getWidth()>40) thumbnail=path;
        LowLevelGraphicsSoftwareRenderer::strokePath(path,stroke,transform);
    }
};

Line extract(const Path& path)
{
    Line line;
    Path::Iterator it(path);
    while (it.next())
    {
        require(it.elementType==(line.empty()?Path::Iterator::startNewSubPath:Path::Iterator::lineTo)
                && std::isfinite(it.x1) && std::isfinite(it.y1)
                && (line.empty() || it.x1>line.back().x),"invalid curve path");
        line.emplace_back(it.x1,it.y1);
    }
    require(line.size()>=2 && line.front().x==0,"missing curve");
    return line;
}

struct Band { int type; double hz, gain, q; };
using Bands=std::vector<Band>;

Band configure(Processor& p,int index,int type,float hz,float gain,float q)
{
    auto write=[&](const char* suffix,float value)
    {
        const auto id=ParamIDs::bandParam(index,suffix);
        set(p,id.toRawUTF8(),value);
        return p.getAPVTS().getRawParameterValue(id)->load();
    };
    write("on",1);
    write("type",float(type));
    return {type,write("freq",hz),write("gain",gain),write("q",q)};
}

// Test-only sampling strategy. Use the existing display calculation at the
// centre and at distances scaled by bandwidth in the prewarped domain.
Line trial(Processor& p,const Bands& bands,double rate,float width,float height,double range)
{
    std::vector<double> hz;
    for (int i=0;i<512;++i) hz.push_back(20*std::pow(1000.,i/511.));
    for (const auto& b:bands)
    {
        hz.push_back(std::clamp(b.hz,20.,20000.));
        const double centre=std::tan(Quality::pi*b.hz/rate);
        for (double d=.006;d<6;d*=b.type==5 && d<.03?1.06:1.14)
            for (double sign:{-1.,1.})
            {
                double f=std::atan(centre*std::exp(sign*d/b.q))*rate/Quality::pi;
                if (f>20 && f<20000) hz.push_back(f);
            }
    }
    std::sort(hz.begin(),hz.end());
    // Sample at the representable float X. Rounding just X after computing
    // Y can shift a steep notch by more than 0.1 dB at 20 kHz.
    std::vector<float> positions;
    for (double f:hz)
        positions.push_back(float(width*std::log10(f/20)/3));
    for (size_t i=0;i<hz.size();++i)
    {
        hz[i]=20*std::pow(1000.,double(positions[i])/width);
    }
    std::vector<double> db(hz.size());
    p.getEQProcessor().getDisplayFrequencyResponse(hz.data(),db.data(),int(hz.size()));
    Line result;
    for (size_t i=0;i<hz.size();++i)
    {
        float x=positions[i];
        float y=float(height*.5*(1-std::clamp(db[i],-range-6,range+6)/range));
        if (result.empty() || x>result.back().x) result.emplace_back(x,y);
    }
    return result;
}

double read(const Line& line,double fraction,double middle,double units,double range)
{
    const double x=std::clamp(fraction,0.,1.)*line.back().x;
    auto b=std::lower_bound(line.begin()+1,line.end(),x,[](auto pt,double v){return pt.x<v;});
    auto a=b-1;
    const auto y=a->y+(x-a->x)*(b->y-a->y)/(b->x-a->x);
    return std::clamp((middle-y)/units,-range,range);
}

struct Result { double actual{}, proposed{}, centre{}, exact{}; };
Result compare(const Line& actual,const Line& proposed,const Bands& bands,double rate,double h,double range)
{
    Result result;
    auto check=[&](double hz)
    {
        const double x=std::log10(hz/20)/3;
        const double f=std::tan(Quality::pi*hz/rate);
        double db=0;
        for (auto& b:bands)
            db+=Quality::db(Quality::prototype(b.type,f/std::tan(Quality::pi*b.hz/rate),b.gain,b.q));
        db=std::clamp(db,-range,range);
        const auto drawn=read(actual,x,h/2,h/(2*range),range);
        const auto model=read(proposed,x,h/2,h/(2*range),range);
        if (std::abs(model-db)>.1 && std::abs(model-db)>result.proposed)
            std::cout<<"trial at "<<String(hz,7)<<" Hz: "<<model<<" expected "<<db<<"\n";
        require(std::isfinite(db+drawn+model),"invalid curve sample");
        result.actual=std::max(result.actual,std::abs(drawn-db));
        result.proposed=std::max(result.proposed,std::abs(model-db));
        if (hz==bands.front().hz) { result.centre=drawn; result.exact=db; }
    };
    for (int i=0;i<=65536;++i) check(20*std::pow(1000.,i/65536.));
    for (auto& b:bands)
    {
        check(b.hz);
        // Additional samples near the very narrow bottom of a notch.
        for (int i=-128;i<=128;++i)
            check(std::clamp(b.hz*std::exp(i*.000002),20.,20000.));
    }
    return result;
}

void tick()
{
    Thread::sleep(24);
    Timer::callPendingTimersSynchronously();
}

int thumbnails()
{
    Processor p;
    p.setOversamplingOrder(0);
    p.prepareToPlay(48000,256);
    SnapshotPanel panel;
    panel.setSize(284,340);
    int misses=0;
    for (int type:{0,5})
    for (float freq:{1000.f,18000.f})
    {
        const auto band=configure(p,11,type,freq,12,40);
        panel.refresh(p.snapshotView(),48000,true);
        auto& row=LiveChecks::pairControl(panel,"A Snapshot A");
        Image image(Image::RGB,row.getWidth(),row.getHeight(),true,SoftwareImageType{});
        Recorder context(image);
        Graphics g(context);
        row.paintEntireComponent(g,true);
        auto line=extract(context.thumbnail);
        const double edge=17./2.2;
        const auto at=read(line,std::log10(band.hz/20)/3,0,2.2,edge);
        std::cout<<"Thumbnail "<<freq<<" Hz type="<<type<<" points="<<line.size()<<" centre="<<at
                 <<" expected="<<(type==0?edge:-edge)<<"\n";
        misses+=std::abs(at-(type==0?edge:-edge))>.1;
    }
    return misses;
}

int run()
{
    LayoutAudit::curveDetail();
    const int mini=thumbnails();
    int cases=0, failed=0, trialFailed=0;
    double worst=0, trialWorst=0;
    for (int rate:{44100,48000,96000})
    {
        Processor p;
        p.setOversamplingOrder(0);
        p.prepareToPlay(rate,256);
        EQGraphComponent graph(p);
        graph.setSpectrumFrozen(true);
        for (int range:{30,12})
        {
            const int w=range==30?1580:600, h=range==30?695:175;
            graph.setSize(w,h);
            graph.setNarrowScale(range==12);
            LayoutAudit::settle();
            require(std::abs(graph.gainToY(float(range)))<.001,"scale still animating");
            Image image(Image::RGB,w*2,h*2,true,SoftwareImageType{});
            auto measure=[&](const Bands& bands)
            {
                tick();
                Recorder context(image);
                Graphics g(context);
                g.addTransform(AffineTransform::scale(2));
                const auto start=Time::getMillisecondCounterHiRes();
                graph.paint(g);
                const auto paintMs=Time::getMillisecondCounterHiRes()-start;
                const auto line=extract(context.main);
                require(line.back().x==w,"incorrect graph width");
                const auto beginTrial=Time::getMillisecondCounterHiRes();
                const auto model=trial(p,bands,rate,float(w),float(h),range);
                const auto trialMs=Time::getMillisecondCounterHiRes()-beginTrial;
                auto r=compare(line,model,bands,rate,h,range);
                ++cases;
                failed+=r.actual>.1;
                trialFailed+=r.proposed>.1;
                worst=std::max(worst,r.actual);
                trialWorst=std::max(trialWorst,r.proposed);
                std::cout<<"PATH rate="<<rate<<" range="<<range<<" bands="<<bands.size()
                    <<" type="<<bands.front().type<<" Hz="<<String(bands.front().hz,6)<<" Q="<<bands.front().q
                    <<" centre="<<r.centre<<" expected="<<r.exact<<" maxError="<<r.actual
                    <<" trialError="<<r.proposed<<" points="<<line.size()<<"/"<<model.size()
                    <<" paintMs="<<paintMs<<" trialCalcMs="<<trialMs<<"\n";
            };
            for (int i=0;i<24;++i)
                set(p,ParamIDs::bandParam(i,"on").toRawUTF8(),0);
            for (int type:{0,5})
                for (float f:{1000.f,18000.f,20000.f})
                    for (float q:{1.f,40.f})
                        measure({configure(p,11,type,f,12,q)});
            measure({configure(p,11,0,18000,-12,40)});
            for (int frame=0;frame<4;++frame)
            {
                Bands bands;
                for (int i=0;i<24;++i)
                    bands.push_back(configure(p,i,i%5==0?5:0,float(28*std::pow(1.32,i+.02*frame)),i%2?12.f:-12.f,40));
                measure(bands);
            }
        }
    }
    std::cout<<"PATH cases="<<cases<<" above 0.1 dB="<<failed<<" max="<<worst
        <<" trial above 0.1 dB="<<trialFailed<<" max="<<trialWorst<<"\n";
    require(cases==102 && trialFailed==0,"curve trial missed target");
    return failed || mini ? 2 : 0;
}
}
