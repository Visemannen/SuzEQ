#pragma once

// Capture JUCE's actual dirty rectangles without a desktop peer. Accumulate
// invalidations until the next simulated paint, including missed UI frames.
namespace SpectrumDamage
{
using namespace juce;
struct Damage : CachedComponentImage
{
    Rectangle<int> area;
    void paint(Graphics&) override {}
    void releaseResources() override {}
    bool invalidateAll() override {area={0,0,5000,5000}; return true;}
    bool invalidate(const Rectangle<int>& r) override {area=area.getUnion(r); return true;}
};

inline void run(bool full)
{
    Random rng(7923);
    int frames=0,partial=0,skips=0;
    double fraction=0;
    for(int style=0;style<(full?6:1);++style)
    for(int native=0;native<=(full?1:0);++native)
    {
        const int w=style%2?892:600,h=style%2?337:209;
        const float scale=std::array<float,6>{1,1.25f,1.5f,2,.875f,1.75f}[style];
        SuzEQLookAndFeel look;
        look.apply(SuzEQLookAndFeel::Skin(style));
        SpectrumDisplay view;
        view.setLookAndFeel(&look);
        view.setSize(w,h);
        view.setVisible(true);
        auto* recorder=new Damage;
        view.setCachedComponentImage(recorder);
        SuzEQ::SpectrumAnalyzer analyzer;
        analyzer.prepare(48000);
        analyzer.setActive(true);
        std::array<float,1600> x{};
        const int width=int(w*scale),height=int(h*scale);
        auto make=[&] {return native?Image(Image::ARGB,width,height,true,NativeImageType{})
                                    :Image(Image::ARGB,width,height,true,SoftwareImageType{});};
        auto canvas=make(),reference=make();
        auto render=[&](Image& image,int top)
        {
            Graphics g(image);
            g.reduceClipRegion(0,top,width,height-top);
            g.fillAll(Colour(0xff102134u));
            g.addTransform(AffineTransform::scale(scale));
            view.paint(g);
        };
        render(canvas,0);
        recorder->area={};
        for(int tick=0;tick<180;++tick)
        {
            if(tick==16) view.clear();
            if(tick==55) view.setGainRange(-86,0);
            if(tick==65) view.setFrequencyRange(33,16200);
            if(tick==77) view.setGainRange(-90,6);
            const bool pre=tick<37 || tick>=50,post=tick<24 || tick>=37;
            for(int i=0;i<1600;++i)
                x[i]=tick>=80 && tick<173 ? 0.f :
                    float((tick==9 || tick==48 || tick==175 ? 1.5 : .002)*std::sin(.252*(tick*1600+i))
                        +.02*(rng.nextFloat()-.5f));
            if(pre)analyzer.pushPre(x.data(),x.data(),1600);
            for(auto& s:x)s*=.38f;
            if(post)analyzer.pushPost(x.data(),x.data(),1600);
            view.updateSpectrum(analyzer,pre,post);
            if(tick%7==3 || tick%7==4)continue;
            const auto r=recorder->area.getIntersection(view.getLocalBounds());
            recorder->area={};
            if(!r.isEmpty())
            {
                require(r.getX()==0 && r.getWidth()==w && r.getBottom()==h,"partial width or missing floor");
                if(r.getY()>0)++partial;
                fraction+=double(r.getHeight())/h;
                render(canvas,int(r.getY()*scale));
            }
            else ++skips;
            render(reference,0);
            Image::BitmapData a(canvas,Image::BitmapData::readOnly),b(reference,Image::BitmapData::readOnly);
            for(int y=0;y<height;++y)
                if(std::memcmp(a.getLinePointer(y),b.getLinePointer(y),size_t(width*4)))
                {
                    std::cerr<<"style "<<style<<" native "<<native<<" tick "<<tick<<" top "<<r.getY()<<" row "<<y<<"\n";
                    require(false,"dirty spectrum differs from full redraw");
                }
            ++frames;
        }
        view.setLookAndFeel(nullptr);
    }
    require(partial>frames/4 && skips>0,"missing partial frames or idle");
    std::cout<<"PASS spectrum redraw "<<frames<<" frames "<<partial<<" partial "<<skips
             <<" skipped mean area on redraw "<<fraction/(frames-skips)<<"\n";
}
}
