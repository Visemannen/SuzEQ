#pragma once

// Keep all suggested mappings outside product code. Compare to the independent
// analogue prototype in quality.h, using the actual host parameter values.
namespace ShelfRange
{
inline double edge(double gain)
{
    const double a=std::pow(10.,gain/40.), c=a+1/a;
    return c/(c-1.96);
}

// Preserve S<=1. Above 1 either spread log slope, or spread log damping Q.
inline double trial(double s,double g,int mode)
{
    if(s<=1 || !mode) return s;
    const double limit=std::min(40.,edge(g));
    const double u=std::log(s)/std::log(40.);
    if(mode==1) return std::pow(limit,u);
    const double a=std::pow(10.,g/40.), c=a+1/a;
    const double end=std::max(.04,c*(1/limit-1)+2);
    return c/(c-2+2*std::pow(end/2,u));
}

inline void graph()
{
    Processor p;
    int count=0;
    double worst=0;
    for(int sr : {44100,48000,96000,192000})
    for(int order : {0,4})
    {
        p.setOversamplingOrder(order);
        p.prepareToPlay(sr,128);
        const double fs=sr*(1<<order);
        for(int type : {3,4,7})
        for(float fc : {20.f,100.f,1000.f,10000.f,20000.f})
        for(float g : {-30.f,-24.f,-18.f,-12.f,-6.f,-3.f,-1.f,0.f,1.f,3.f,6.f,12.f,18.f,24.f,30.f})
        {
            set(p,"b11_type",float(type)); set(p,"b11_freq",fc); set(p,"b11_gain",g);
            const auto param=[&](const char* id){return double(p.getAPVTS().getRawParameterValue(id)->load());};
            const double centre=param("b11_freq"), gain=param("b11_gain");
            const double half=type==7?gain*.5:gain;
            const double limit=std::min(40.,edge(half));
            const double hz[]={centre*.6,centre,std::min(centre*1.35,sr*.49)};
            double last[3]{};
            for(double value : {.025,.707,1.,4.,limit*.99,std::min(limit*1.01,40.),40.})
            {
                auto* q=p.getAPVTS().getParameter("b11_q");
                const float norm=q->convertTo0to1(float(value));
                require(std::abs(norm-std::log(value/.025)/std::log(1600.))<1.e-6,"Q normalization changed");
                q->setValueNotifyingHost(norm);
                const double actual=param("b11_q");
                require(std::abs(actual/value-1)<2.e-6,"Q parameter lost");
                double curve[3];
                p.getEQProcessor().getDisplayFrequencyResponse(hz,curve,3);
                for(int k=0;k<3;++k)
                {
                    const double ratio=std::tan(Quality::pi*hz[k]/fs)/std::tan(Quality::pi*centre/fs);
                    const double expected=Quality::db(Quality::prototype(type,ratio,gain,actual));
                    require(std::isfinite(curve[k]),"invalid shelf graph");
                    worst=std::max(worst,std::abs(curve[k]-expected));
                    if(value==40. && limit<39.) require(curve[k]==last[k],"unexpected change above shelf limit");
                    last[k]=curve[k];
                    ++count;
                }
                require(std::abs(curve[1]-(type==7?0.:gain/2))<.001,"incorrect shelf midpoint");
            }
        }
    }
    std::cout<<"SHELF graph "<<count<<" points, max dB error="<<worst<<std::endl;
    require(worst<.001,"shelf graph mismatch");
}

inline void audio()
{
    // One uninterrupted processor per type. Move Q through the plateau and
    // back. For each move allow 100 ms before measuring coherent tones.
    double worst=0;
    int count=0;
    for(int type : {3,4,7})
    {
        Processor p;
        set(p,"b11_type",float(type)); set(p,"b11_freq",1000);
        p.prepareToPlay(48000,127);
        Buffer x(2,480),src(2,480);
        juce::MidiBuffer midi;
        const double hz[]={700.,1400.};
        for(int ch=0;ch<2;++ch)
            for(int i=0;i<480;++i)
                src.setSample(ch,i,float(.005*std::sin(2*Quality::pi*i*hz[ch]/48000)));
        const auto read=[&](const char* id){return double(p.getAPVTS().getRawParameterValue(id)->load());};
        for(float gain : {-30.f,-24.f,-12.f,-6.f,6.f,12.f,24.f,30.f})
        {
            set(p,"b11_gain",gain);
            double result[2][7]{};
            int step=0;
            for(float q : {.025f,.707f,1.f,4.f,5.f,40.f,.707f})
            {
                set(p,"b11_q",q);
                for(int b=0;b<11;++b) { x.makeCopyOf(src,true); p.processBlock(x,midi); }
                double db[2];
                p.getEQProcessor().getDisplayFrequencyResponse(hz,db,2);
                for(int ch=0;ch<2;++ch)
                {
                    const double ratio=std::tan(Quality::pi*hz[ch]/48000)/std::tan(Quality::pi*read("b11_freq")/48000);
                    const double target=Quality::db(Quality::prototype(type,ratio,read("b11_gain"),read("b11_q")));
                    const double measured=Quality::db(x.getRMSLevel(ch,0,480)/src.getRMSLevel(ch,0,480));
                    require(std::isfinite(measured) && std::abs(db[ch]-target)<.001,"shelf audio or graph invalid");
                    worst=std::max(worst,std::abs(measured-target));
                    result[ch][step]=measured;
                    ++count;
                }
                ++step;
            }
            const int ch=type==4?1:0;
            const auto& row=result[ch];
            if(std::abs(gain)==(type==7?24:12))
            {
                std::cout<<"SHELF type="<<type<<" gain="<<gain<<" Hz="<<hz[ch]
                         <<" Q4="<<row[3]<<" Q5="<<row[4]<<" Q40="<<row[5]<<std::endl;
                require(std::abs(row[3]-row[5])>.5 && std::abs(row[4]-row[5])<.001,"wrong Q plateau");
            }
            require(std::abs(row[1]-row[6])<.001,"failed to return from shelf plateau");
        }
    }
    std::cout<<"SHELF audio "<<count<<" points, max dB error="<<worst<<std::endl;
    require(worst<.025,"shelf audio mismatch");
}

// A producer-facing measurement sheet, separate from the plugin editor.
inline void plot()
{
    using namespace juce;
    Image sheet(Image::RGB,1320,610,true,SoftwareImageType{});
    Graphics g(sheet);
    g.fillAll(Colour(0xff141e2a));
    const Colour ink(0xfff1f5fa),muted(0xffb5c6da);
    auto label=[&](String text,int x,int y,int width,float size,Colour colour)
    {
        g.setColour(colour);
        g.setFont(FontOptions(size));
        g.drawText(text,x,y,width,38,Justification::centredLeft);
    };
    label("Shelf and Tilt    /    Where Q stops changing the sound",48,24,1190,31,ink);
    label("48 kHz     /     1 kHz midpoint     /     Current response     /     Gain in dB",49,66,1200,19,muted);
    const Colour colours[]={Colour(0xff67e8c2),Colour(0xffffc163),Colour(0xfff38fba)};
    const char* legends[]={"Q 1","Q 4","Q 5 to 40"};
    for(int k=0;k<3;++k)
    {
        g.setColour(colours[k]);
        g.fillRect(790+145*k,80,30,4);
        label(legends[k],830+145*k,63,140,20,colours[k]);
    }
    Processor p;
    p.prepareToPlay(48000,128);
    set(p,"b11_freq",1000);
    const char* names[]={"Low Shelf   +12 dB","High Shelf   +12 dB","Tilt   +24 dB"};
    for(int panel=0;panel<3;++panel)
    {
        const int x=74+panel*424;
        label(names[panel],x,120,360,23,ink);
        for(int db=-36;db<=36;db+=12)
        {
            const int y=346-db*5;
            label(String(db),x-44,y-19,42,17,muted);
            g.setColour(db?Colour(0xff344357):Colour(0xff70869d));
            g.drawHorizontalLine(y,float(x),float(x+360));
        }
        for(int i=0;i<5;++i)
        {
            const int px=x+90*i;
            const char* ticks[]={"250","500","1k","2k","4k"};
            label(ticks[i],px-10,528,55,17,muted);
            g.setColour(Colour(0xff344357));
            g.drawVerticalLine(px,166,526);
        }
        set(p,"b11_type",panel==2?7.f:float(3+panel));
        set(p,"b11_gain",panel==2?24.f:12.f);
        for(int k=2;k>=0;--k)
        {
            set(p,"b11_q",k==2?40.f:k?4.f:1.f);
            Path line;
            for(int i=0;i<=720;++i)
            {
                double f=250*std::exp2(i/180.),db=0;
                p.getEQProcessor().getDisplayFrequencyResponse(&f,&db,1);
                const float px=x+i*.5f,py=346-float(db*5);
                if(!i) line.startNewSubPath(px,py);
                else line.lineTo(px,py);
            }
            g.setColour(colours[k]);
            g.strokePath(line,PathStrokeType(3.2f));
        }
    }
    label("Frequency in Hz     /     The pink curves overlap for every Q from 5 through 40 at these gains.",49,562,1220,18,muted);
    FileOutputStream out(File::getCurrentWorkingDirectory().getChildFile("out/reports/shelf-q.png"));
    require(sheet.getPixelAt(5,5)==Colour(0xff141e2a) && sheet.getPixelAt(800,81)==colours[0],
            "missing shelf chart graphics");
    require(out.openedOk() && out.setPosition(0) && out.truncate().wasOk()
            && PNGImageFormat().writeImageToStream(sheet,out),"shelf chart export");
}

inline void alternatives()
{
    std::ofstream file("out/reports/shelf-range.csv");
    file<<"type,gain,mode,limit,Q,appliedSlope,minimumDb,maximumDb,at700HzDb,at1400HzDb\n";
    for(int type : {3,4,7})
    for(double gain : {-30.,-24.,-18.,-12.,-6.,-3.,3.,6.,12.,18.,24.,30.})
    for(int mode=0;mode<3;++mode)
    {
        const double g=type==7?gain/2:gain, limit=edge(g);
        double prev=0;
        for(int k=0;k<=512;++k)
        {
            const double q=.025*std::pow(1600.,k/512.);
            const double s=trial(q,g,mode);
            require(s>prev && (mode==0 || s<=limit+1.e-10) && (q>1 || s==q),"invalid trial mapping");
            prev=s;
        }
        for(double q : {.025,.707,1.,2.,4.,5.,10.,20.,40.})
        {
            const double s=trial(q,g,mode);
            const auto response=[&](double hz){
                const double ratio=std::tan(Quality::pi*hz/48000)/std::tan(Quality::pi/48);
                return Quality::db(Quality::prototype(type,ratio,gain,s));
            };
            double low=100,high=-100;
            for(int i=0;i<=2048;++i)
            {
                const double db=response(20*std::pow(1000.,i/2048.));
                low=std::min(low,db); high=std::max(high,db);
            }
            file<<type<<','<<gain<<','<<mode<<','<<limit<<','<<q<<','<<std::min(limit,s)
                <<','<<low<<','<<high<<','<<response(700)<<','<<response(1400)<<'\n';
        }
    }
    file.close();
    require(file.good(),"failed to save shelf report");
}
}
