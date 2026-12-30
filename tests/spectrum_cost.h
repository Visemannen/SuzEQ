#pragma once

// Direct processor and isolated spectrum component. No timer or hardware
// rendering. The same 25 blocks of 64 samples feed each simulated UI tick.
namespace SpectrumCost
{
using namespace juce;

struct Times
{
    std::vector<double> samples;
    void add(double start) { samples.push_back(1000*(Time::getMillisecondCounterHiRes()-start)); }
    double mid()
    {
        if (samples.empty()) return 0;
        std::sort(samples.begin(),samples.end());
        return samples[samples.size()/2];
    }
};

// A skipped repaint must leave the visible image identical. Check the
// overlap, decay and peak holds after a burst, then wake on new audio.
inline void idleChecks()
{
    for (int mask:{1,2,3})
    {
        SuzEQ::SpectrumAnalyzer analyzer;
        SpectrumDisplay view;
        analyzer.prepare(48000);
        analyzer.setActive(true);
        view.setSize(471,173);
        view.updateSpectrum(analyzer,mask&1,mask&2);
        std::array<float,1600> x{};
        Image previous;
        int skipped=0, decay=0;
        for(int tick=0;tick<150;++tick)
        {
            const bool burst=tick==6 || tick==149;
            for(int j=0;j<int(x.size());++j)
                x[j]=burst?float(.4*std::sin(.13*j)):(j%2?0.f:-0.f);
            if(mask&1)analyzer.pushPre(x.data(),x.data(),int(x.size()));
            if(mask&2)analyzer.pushPost(x.data(),x.data(),int(x.size()));
            const bool repaint=view.updateSpectrum(analyzer,mask&1,mask&2);
            Image frame(Image::ARGB,471,173,true,SoftwareImageType{});
            {Graphics g(frame);view.paint(g);}
            if(tick>0)
            {
                Image::BitmapData a(frame,Image::BitmapData::readOnly), b(previous,Image::BitmapData::readOnly);
                bool same=true;
                for(int y=0;y<a.height && same;++y)
                    same=std::memcmp(a.getLinePointer(y),b.getLinePointer(y),size_t(a.width*a.pixelStride))==0;
                require(repaint || same,"skipped a changed spectrum frame");
                if(burst)require(repaint && !same,"missed spectrum wake");
                if(!repaint && tick>100)++skipped;
                if(!same && tick>7 && tick<40)++decay;
            }
            previous=frame;
        }
        require(skipped>=32 && decay>10,"spectrum did not decay to idle");
    }
    std::cout<<"PASS 450 spectrum ticks, idle, decay, peaks and wake\n";
}

inline int run()
{
    constexpr int block=64, chunks=25, ticks=40, warm=8, length=block*chunks;
    std::cout<<"input mode audio_us_per_block update_us paint_us identical_frames\n";
    for(bool silent:{false,true})
    {
        Buffer signal(2,length*ticks),reference(2,length*ticks);
        Random random(63346);
        for(int ch=0;ch<2;++ch)
            for(int i=0;i<signal.getNumSamples();++i)
                signal.setSample(ch,i,silent?0.f:.1f*std::sin((ch+1)*i*.029f)+.03f*(random.nextFloat()-.5f));
        for(auto mode:{"closed","off","pre","post","both","freeze"})
        {
            String name(mode);
            const bool pre=name!="off" && name!="post", post=name!="off" && name!="pre";
            const bool active=name!="closed" && name!="freeze";
            Processor p;
            p.setOversamplingOrder(0);
            set(p,"b11_on",0);
            set(p,"sat_on",0);
            set(p,"an_pre",pre?1.f:0.f);
            set(p,"an_post",post?1.f:0.f);
            for (int k=0;k<6;++k)
                CurveAudit::configure(p,k,0,float(48*std::pow(2.9,k)),k%2?-2.f:2.f,1.2f);
            p.prepareToPlay(48000,block);
            require(p.getLatencySamples()==0,"unexpected 1x latency");
            auto& analyzer=p.getEQProcessor().getSpectrumAnalyzer();
            analyzer.setActive(active);
            SpectrumDisplay display;
            display.setSize(920,349);
            if (active) display.updateSpectrum(analyzer,pre,post);
            Image frame(Image::ARGB,920,349,true,SoftwareImageType{});
            Image last;
            Buffer io(2,signal.getNumSamples());
            io.makeCopyOf(signal);
            MidiBuffer midi;
            Times dsp,update,paint;
            int identical=0;
            Buffer slice(io.getArrayOfWritePointers(),2,block);
            for(int t=0;t<ticks;++t)
            {
                auto start=Time::getMillisecondCounterHiRes();
                for(int j=0;j<chunks;++j)
                {
                    slice.setDataToReferTo(io.getArrayOfWritePointers(),2,t*length+j*block,block);
                    p.processBlock(slice,midi);
                }
                if(t>=warm) dsp.add(start);
                if(!active) continue;
                start=Time::getMillisecondCounterHiRes();
                display.updateSpectrum(analyzer,pre,post);
                if(t>=warm) update.add(start);
                if(!pre&&!post) continue;
                frame.clear(frame.getBounds());
                {
                    Graphics g(frame);
                    start=Time::getMillisecondCounterHiRes();
                    display.paint(g);
                    if(t>=warm) paint.add(start);
                }
                if(t>=warm)
                {
                    Image::BitmapData a(frame,Image::BitmapData::readOnly), b(last,Image::BitmapData::readOnly);
                    bool same=true;
                    for(int y=0;y<a.height && same;++y)
                        same=std::memcmp(a.getLinePointer(y),b.getLinePointer(y),size_t(a.width*a.pixelStride))==0;
                    if(same) ++identical;
                }
                last=frame.createCopy();
            }
            if(name=="closed") reference.makeCopyOf(io);
            for(int ch=0;ch<2;++ch)
            {
                require(std::memcmp(reference.getReadPointer(ch),io.getReadPointer(ch),
                        size_t(io.getNumSamples())*sizeof(float))==0,"analyzer changed audio");
                for(int i=0;i<io.getNumSamples();++i)
                    require(std::isfinite(io.getSample(ch,i)),"invalid sample");
                const auto level=io.getMagnitude(ch,0,io.getNumSamples());
                require(silent?level==0:level>.01f,"unexpected signal");
            }
            if(active && (pre||post) && !silent)
                require(identical<ticks-warm,"spectrum did not move");
            std::cout<<(silent?"silence ":"signal ")<<name<<" "<<dsp.mid()/chunks<<" "<<update.mid()
                     <<" "<<paint.mid()<<" "<<identical<<std::endl;
        }
    }
    std::cout<<"PASS 12 spectrum cases, bit-identical audio per input and zero latency\n";
    return 0;
}
}
