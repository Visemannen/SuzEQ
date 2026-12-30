#pragma once
#include <juce_audio_formats/juce_audio_formats.h>

namespace ExportCheck
{
// Independent of the plug-in and of its lifetime. Silence can be intentional:
// this flags a file for review, it cannot identify which processor was muted.
struct Result
{
    juce::int64 start=0, length=0, total=0;
    double rate=0;
    bool review() const { return length==total || double(length)>=rate*.1; }
};

inline Result scan(juce::InputStream* stream)
{
    require(stream!=nullptr,"Cannot open export");
    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(stream,true));
    require(reader && reader->lengthInSamples>0 && reader->sampleRate>0
            && (reader->numChannels==1 || reader->numChannels==2),"Expected non-empty mono or stereo WAV");
    Result r{0,0,reader->lengthInSamples,reader->sampleRate};
    Buffer block(int(reader->numChannels),4096);
    juce::int64 run=0;
    for (juce::int64 offset=0;offset<r.total;offset+=4096)
    {
        const int n=int(std::min<juce::int64>(4096,r.total-offset));
        require(reader->read(&block,0,n,offset,true,true),"WAV read failed");
        for (int i=0;i<n;++i)
        {
            bool silent=true;
            for (int ch=0;ch<block.getNumChannels();++ch)
            {
                const auto x=block.getSample(ch,i);
                require(std::isfinite(x),"Invalid sample in export");
                silent &= x==0.f;
            }
            run = silent ? run+1 : 0;
            if (run>r.length) { r.length=run; r.start=offset+i+1-run; }
        }
    }
    return r;
}

inline int check(const char* path)
{
    auto file=juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(path));
    auto r=scan(file.createInputStream().release());
    std::cout<<(r.review() ? "REVIEW" : "No long digital silence detected")
             <<" | longest digital silence "<<double(r.length)/r.rate<<" s at "<<double(r.start)/r.rate
             <<" s. Pauses can be intentional. Check stems separately.\n";
    return r.review()?2:0;
}

inline void renderChild()
{
    Processor renderer;
    ProtectionChecks::flat(renderer);
    renderer.setNonRealtime(true);
    float l=.01f,r=-.01f;
    renderer.getEQProcessor().outputProtection().process(&l,&r,1,0,true);
    Buffer x(2,127);
    ProtectionChecks::fill(x,.01f);
    juce::MidiBuffer midi;
    renderer.processBlock(x,midi);
    require(x.getMagnitude(0,127)==0,"child did not mute");
}

inline void vst(const char* plugin)
{
    using namespace juce;
    SuzEQ::ExportAlert listener{int(AudioProcessor::wrapperType_VST3)};
    SuzEQ::ExportAlert other{int(AudioProcessor::wrapperType_Standalone)};
    const auto probe=File::getCurrentWorkingDirectory().getChildFile("out/host/Release/probe.exe");
    ChildProcess renderer;
    const auto flag="--protection";
    require(renderer.start(StringArray{probe.getFullPathName(),String::fromUTF8(plugin),flag})
            && renderer.waitForProcessToFinish(90000),"VST3 protection process failed");
    std::cout<<renderer.readAllProcessOutput()<<std::endl;
    require(renderer.getExitCode()==0 && listener.pending()!=0,"VST3 export stop not reported to listener");
    require(!other.pending(),"VST3 warning leaked to another wrapper");
    listener.dismiss(listener.pending());
    std::cout<<"PASS VST3 offline warning received outside the host process\n";
}

inline void simulate()
{
    using namespace juce;
    constexpr int n=256, blocks=48;
    for (bool separate : {false,true})
    for (bool open : {false,true})
    {
        Processor session;
        ProtectionChecks::flat(session,48000,n);
        std::unique_ptr<AudioProcessorEditor> ui(open?session.createEditor():nullptr);
        MemoryBlock normal,muted,corrected;
        auto render=[&](MemoryBlock& file,bool inject,bool mix=false)
        {
            std::unique_ptr<Processor> clone;
            if (separate)
            {
                clone=std::make_unique<Processor>();
                LiveChecks::roundTrip(session,*clone);
                clone->prepareToPlay(48000,n);
            }
            auto& p=clone?*clone:session;
            auto& guard=p.getEQProcessor().outputProtection();
            p.setNonRealtime(true);
            MidiBuffer midi;
            Buffer x(2,n);
            std::unique_ptr<OutputStream> out=std::make_unique<MemoryOutputStream>(file,false);
            WavAudioFormat format;
            auto writer=format.createWriterFor(out,AudioFormatWriterOptions().withSampleRate(48000)
                                               .withNumChannels(2).withBitsPerSample(24));
            require(writer!=nullptr,"WAV writer");
            for (int b=0;b<blocks;++b)
            {
                if (inject && b==8)
                {
                    // Report a numerical fault on a quiet test sample.
                    float l=.01f,r=-.01f;
                    guard.process(&l,&r,1,0,true);
                }
                ProtectionChecks::fill(x,.01f);
                p.processBlock(x,midi);
                if (mix)
                {
                    if (b>=8) require(x.getMagnitude(0,n)==0.f,"missing muted stem");
                    for (int i=0;i<n;++i) x.addSample(0,i,.005f);
                }
                require(writer->writeFromAudioSampleBuffer(x,0,n),"memory bounce");
            }
            p.setNonRealtime(false);
            if (inject)
                require(guard.status().muted() && guard.status().offline(),"missed offline stop");
        };
        auto read=[](const MemoryBlock& file){return scan(new MemoryInputStream(file,false));};
        render(normal,false);
        require(!read(normal).review() && !session.getExportAlert().pending(),"normal render flagged");
        render(muted,true);
        auto& guard=session.getEQProcessor().outputProtection();
        const auto report=read(muted); // The temporary render processor is already gone.
        require(report.review() && report.start==8*n && report.length==(blocks-8)*n,"missing silence after bounce");
        require(guard.status().offline()!=separate,"notice leaked or disappeared");
        if (separate)
        {
            if (!ui) ui.reset(session.createEditor());
            ui->setVisible(true);
            ui->setSize(912,380);
            auto& notice=child<OutputNotice>(*ui);
            notice.update();
            require(notice.isVisible() && notice.getTitle().contains("Check export"),"lost warning after export instance closed");
            require(!guard.status().muted(),"remote export stopped playback");
            auto& action=child<TextButton>(notice,"resumeOutput");
            require(action.getButtonText()=="Dismiss" && ui->getComponentAt(ui->getLocalPoint(&action,
                    action.getLocalBounds().getCentre()))==&action,"wrong remote action");
            LayoutAudit::render(*ui,"Export-warning");
            const auto old=notice.getBounds();
            click(notice,"Move");
            require(old!=notice.getBounds() && child<EQGraphComponent>(*ui).getBounds().contains(notice.getBounds()),
                    "move export warning");
            MemoryBlock mix;
            MemoryBlock before,after;
            session.getStateInformation(before);
            render(mix,true,true);
            require(!read(mix).review(),"other track should mask silence in WAV");
            click(notice,"Dismiss");
            notice.update();
            require(notice.isVisible(),"stale dismissal hid newer masked stop");
            ui.reset();
            ui.reset(session.createEditor());
            auto& reopened=child<OutputNotice>(*ui);
            require(reopened.isVisible(),"reopen lost warning");
            click(reopened,"Dismiss");
            require(!reopened.isVisible(),"export warning not dismissed");
            require(session.getExportAlert().pending()==0,"dismissal did not clear the observed event");
            session.getStateInformation(after);
            require(before==after,"export notice altered stored state");
        }
        if (!separate)
        {
            if (!ui) ui.reset(session.createEditor());
            auto& notice=child<OutputNotice>(*ui);
            notice.update();
            require(notice.isVisible() && notice.getTitle().contains("Check export"),"offline notice missing");
            Buffer x(2,n);
            MidiBuffer midi;
            for (int i=0;i<50;++i) { ProtectionChecks::fill(x,.01f); session.processBlock(x,midi); }
            guard.requestResume(guard.status());
            for (int i=0;i<12;++i) { ProtectionChecks::fill(x,.01f); session.processBlock(x,midi); }
        }
        render(corrected,false);
        require(!read(corrected).review() && normal==corrected,"re-export differs");
    }
    std::cout<<"PASS 12 in-memory WAV exports, open/closed editor, same/separate instance, 10240 muted frames, identical retry\n";
    std::cout<<"PASS 2 additional masked stops, move, stale dismissal and reopen\n";
    {
        Processor listener,source;
        auto& alert=listener.getExportAlert();
        auto& guard=source.getEQProcessor().outputProtection();
        float l=.01f,r=.01f;
        guard.process(&l,&r,1,0,false);
        require(!alert.pending(),"live-only stop flagged as export");
        guard.process(&l,&r,1,1,true);
        const auto first=alert.pending();
        require(first!=0,"live stop persisted into export without warning");
        Processor later;
        require(!later.getExportAlert().pending(),"unrelated future instance got historical warning");
        guard.process(&l,&r,1,1,true);
        require(first==alert.pending(),"repeated report within same stop");
        alert.dismiss(first);
        guard.prepare(48000);
        guard.process(&l,&r,1,1,true);
        require(alert.pending()!=0 && later.getExportAlert().pending(),"missed next offline run");
        alert.dismiss(alert.pending());
        require(!later.getExportAlert().pending() && guard.status().muted(),"dismissal changed mute or failed to sync");
    }
#if JUCE_WINDOWS
    Processor listener;
    ChildProcess renderer;
    const auto exe=File::getSpecialLocation(File::currentExecutableFile).getFullPathName();
    require(renderer.start(StringArray{exe,"--export-child"}) && renderer.waitForProcessToFinish(20000)
            && renderer.getExitCode()==0,"separate render process failed");
    std::unique_ptr<AudioProcessorEditor> editor(listener.createEditor());
    auto& warning=child<OutputNotice>(*editor);
    require(warning.isVisible() && warning.getTitle().contains("Check export"),"lost warning across processes");
    click(warning,"Dismiss");
    std::cout<<"PASS Windows render process exited before editor opened\n";
#endif
}
}
