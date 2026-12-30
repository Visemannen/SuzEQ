#pragma once
#include "MatchAnalysis.h"
#include "LookAndFeel.h"
#include "PluginProcessor.h"

class MatchPanel final : public juce::Component, private juce::Timer
{
    friend struct MatchChecks;
    friend class HelpOverlay;
    using Engine=SuzEQ::MatchLevel;
    using String=juce::String;
    SuzEQAudioProcessor& owner;
    Engine& engine;
    std::unique_ptr<SuzEQ::MatchAnalysis> analysis;
    juce::TextButton measure{"Measure 3 s"},preview{"Preview match"},compare{"Hear input"};
    String message;
    double deadline=0,in=0,out=0;
    unsigned token=0;
    bool running=false,ready=false,listening=false,reference=false;
    static String trim(double db) {return (db>=.005 ? "+" : "")+String(std::abs(db)<.005 ? 0. : db,2)+" dB";}
    void update()
    {
        measure.setButtonText(running?"Cancel":ready?"Measure again":"Measure 3 s");
        measure.setTooltip(running?"Discard this take.":"Play a representative phrase. Keep the same settings for three seconds.");
        preview.setEnabled(ready);
        preview.setButtonText(listening?"Stop preview":"Preview match");
        preview.setToggleState(listening,juce::dontSendNotification);
        compare.setEnabled(listening);
        compare.setButtonText(reference?"Hear processed":"Hear input");
        compare.setToggleState(reference,juce::dontSendNotification);
        setDescription(ready?message+" Input "+String(in,2)+" LUFS. Processed "+String(out,2)+" LUFS.":message);
        repaint();
    }
    void clear(String text={})
    {
        stopTimer();
        engine.stop();
        engine.capture.cancel();
        analysis.reset();
        ready=running=listening=reference=false;
        message=text.isEmpty()?"Play a phrase and measure for three seconds. Compare at the same loudness without changing Output.":text;
        update();
    }
    void start()
    {
        clear();
        token=engine.revision();
        auto rate=owner.getEQProcessor().getSpectrumAnalyzer().getSampleRate();
        if (!engine.capture.start(rate,owner.getLatencySamples(),1<<owner.getOversamplingOrder()))
            return clear("Cannot measure now. Check playback and try again.");
        engine.select(token,Engine::measuring);
        running=true;
        deadline=juce::Time::getMillisecondCounterHiRes()+6500;
        message="Measuring input and processed audio before Output. Keep the settings steady.";
        startTimerHz(30);
        update();
    }
    void listen()
    {
        if(!ready || token!=engine.revision())return clear("Settings changed. Measure again.");
        if(!listening)engine.stop();
        else engine.select(token,reference?Engine::input:Engine::processed,in-out);
        message=!listening?"Preview off. Replay the same phrase.":reference?
            "Hearing input. Output still applies.":"Hearing processed audio. Output still applies.";
        update();
    }
    void timerCallback() override
    {
        if((running || listening) && !isShowing())return clear();
        advance();
    }
    void advance()
    {
        if(token!=engine.revision())return clear("Sound or playback changed. Measure again.");
        if(!running)return;
        if(!analysis)
        {
            auto take=engine.capture.collect();
            if(!take)
            {
                if(juce::Time::getMillisecondCounterHiRes()>deadline)
                    clear("No complete take. Start playback and measure again.");
                return;
            }
            engine.stop();
            if(take->interrupted)return clear("Measurement interrupted. Measure again.");
            analysis=std::make_unique<SuzEQ::MatchAnalysis>(std::move(take));
            message="Comparing loudness on the same phrase.";
            startTimerHz(60);
            update();
        }
        const auto limit=juce::Time::getMillisecondCounterHiRes()+1.;
        do
        {
            if(analysis->advance())
            {
                if(!analysis->valid)return clear("Too quiet or too far apart. Check the levels and measure again.");
                in=analysis->input;
                out=analysis->processed;
                analysis.reset();
                ready=true;
                running=false;
                startTimerHz(10);
                return listen();
            }
        }while(juce::Time::getMillisecondCounterHiRes()<limit);
    }
public:
    explicit MatchPanel(SuzEQAudioProcessor& p):owner(p),engine(p.getEQProcessor().matchLevel())
    {
        setName("Match level");
        for(auto* b:{&measure,&preview,&compare})addAndMakeVisible(b);
        measure.onClick=[this]{ if(running)clear("Measurement cancelled.");else start(); };
        preview.onClick=[this]{ listening=!listening;reference=false;listen(); };
        preview.setTooltip("Temporarily lower the louder side. Stop to return to the original processed level.");
        compare.onClick=[this]{reference=!reference;listen();};
        compare.setTooltip("Switch between the input and processed sound with fixed level matching.");
        clear();
    }
    ~MatchPanel() override { stopTimer(); engine.stop(); engine.capture.cancel(); }
    void visibilityChanged() override {if(!isShowing())clear();}
    void resized() override
    {
        measure.setBounds(getWidth()-140,6,130,26);
        preview.setBounds(10,getHeight()-38,128,28);
        compare.setBounds(144,getHeight()-38,getWidth()-154,28);
    }
    void paint(juce::Graphics& g) override
    {
        auto& p=SuzEQLookAndFeel::of(*this);
        int w=getWidth(),h=getHeight();
        g.setColour(p.surface);
        g.fillRoundedRectangle(getLocalBounds().toFloat(),5);
        auto line=[&](String s,int x,int y,int width,int height,bool bold=false,int lines=1)
        {
            g.setColour(p.ink);
            g.setFont(juce::FontOptions(bold?14.f:13.f,bold?juce::Font::bold:juce::Font::plain));
            g.drawFittedText(s,x,y,width,height,juce::Justification::centredLeft,lines);
        };
        line("Match level",11,6,122,26,true);
        g.setColour(p.edge);g.drawHorizontalLine(37,8.f,float(w-8));
        if(!ready)
        {
            line(message,12,47,w-24,72,false,4);
            line("Preview only. No audio is saved.",12,h-78,w-24,32,true,2);
            return;
        }
        const int space=std::clamp((h-144)/2,26,54);
        for(int i=0;i<2;++i)
        {
            int y=42+i*space;
            const double level=i?out:in;
            line(i?"Processed":"Input",12,y,122,18);
            line(String(level,2)+" LUFS",w-110,y,100,18);
            g.setColour(p.surface.interpolatedWith(p.edge,.32f));g.fillRect(12,y+20,w-24,3);
            g.setColour(i?p.post:p.pre);
            g.fillRect(12,y+20,int((w-24)*std::clamp((level+60)/60,0.,1.)),3);
        }
        line(std::abs(in-out)<.005?"Levels match":String(in>out?"Input trim   ":"Processed trim   ")+trim(-std::abs(in-out)),
             12,42+2*space,w-24,22,true);
        line(message,12,65+2*space,w-24,h-107-2*space,false,2);
    }
};
