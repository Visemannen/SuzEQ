#pragma once
#include "ChangeAnalysis.h"
#include "LookAndFeel.h"
#include "PluginProcessor.h"

class ChangesPanel final : public juce::Component, private juce::Timer
{
    friend struct ChangesChecks;
    using Report=SuzEQ::ChangeReport;
    using String=juce::String;
    SuzEQAudioProcessor& processor;
    SuzEQ::ChangeCapture& capture;
    std::unique_ptr<SuzEQ::ChangeAnalysis> analysis;
    std::optional<Report> result;
    juce::TextButton measure {"Measure 3 s"}, details {"Details"};
    String message;
    double deadline=0;

    static String number(double value)
    {
        if (std::abs(value)<.005) return "0.00";
        return (value>0 ? "+" : "")+String(value,2);
    }

    void start()
    {
        const double rate=processor.getEQProcessor().getSpectrumAnalyzer().getSampleRate();
        result.reset();
        if (!capture.start(rate,processor.getLatencySamples(),1<<processor.getOversamplingOrder()))
        {
            finish("Cannot measure now. Check the sample rate and try again.");
            return;
        }
        details.setEnabled(false);
        details.setToggleState(false,juce::dontSendNotification);
        message="Measuring input and final output. Keep the same sound playing for three seconds.";
        measure.setButtonText("Cancel");
        measure.setTooltip("Stop measuring and discard this take.");
        setDescription(message);
        deadline=juce::Time::getMillisecondCounterHiRes()+6000;
        startTimerHz(15);
        repaint();
    }

    void finish(String text)
    {
        if (isTimerRunning()) capture.cancel();
        stopTimer();
        analysis.reset();
        message=text;
        measure.setButtonText("Measure 3 s");
        measure.setTooltip("Compare the next three seconds at input and final output. Audio stays unchanged.");
        details.setEnabled(result && result->status==Report::valid);
        setDescription(message);
        repaint();
    }

    void timerCallback() override
    {
        if (!isShowing()) return cancel();
        advance();
    }

    void advance()
    {
        if (!analysis)
        {
            auto audio=capture.collect();
            if (!audio)
            {
                if (juce::Time::getMillisecondCounterHiRes()>deadline)
                    finish("No complete take. Start playback and measure again.");
                return;
            }
            analysis=std::make_unique<SuzEQ::ChangeAnalysis>(std::move(audio));
            message="Comparing the same three seconds at input and output.";
            repaint();
            startTimerHz(60);
        }
        // Slice the work across UI ticks, including at high sample rates.
        const auto limit=juce::Time::getMillisecondCounterHiRes()+1.0;
        do
        {
            if (analysis->step())
            {
                result=analysis->report();
                switch (result->status)
                {
                    case Report::quiet: return finish("Both sides are silent or too quiet. Check playback and routing.");
                    case Report::noInput: return finish("Input is too quiet. Check the source and measure again.");
                    case Report::noOutput: return finish("Output is too quiet. Check Output and any mute warning.");
                    case Report::tooShort: return finish("Too little energy in the measured ranges. Try a longer phrase.");
                    case Report::interrupted: return finish("Measurement interrupted. Check playback and try again.");
                    case Report::valid: return finish(summary()+" "+question());
                }
            }
        } while (juce::Time::getMillisecondCounterHiRes()<limit);
    }

    String summary() const
    {
        const auto& r=*result;
        return "RMS "+number(r.output.rms-r.input.rms)+" dB   /   "+(r.strongest<0 ? String("Similar band shares")
            : String(ranges[r.strongest])+(r.changes[size_t(r.strongest)].value()>0 ? " share up" : " share down"));
    }

    String question() const
    {
        constexpr const char* questions[]={
            "Does the deepest bass support the beat or obscure it?",
            "At a similar level, does the bass still feel defined?",
            "Does the sound have enough body in the full mix?",
            "Are the notes easier to follow in the mix?",
            "Do attacks stand out clearly or sound too sharp?",
            "Does the top end sound clear or tiring?" };
        return result->strongest<0 ? "At matching levels, can you still hear a difference?" : questions[result->strongest];
    }
    static constexpr const char* ranges[]={"20-60 Hz","60-180 Hz","180-500 Hz","500 Hz-2 kHz","2-6 kHz","6-18 kHz"};

public:
    explicit ChangesPanel(SuzEQAudioProcessor& p) : processor(p),capture(p.getChangeCapture())
    {
        setName("Changes");
        addAndMakeVisible(measure);
        addAndMakeVisible(details);
        measure.onClick=[this]{ if (isTimerRunning()) cancel(); else start(); };
        details.setTooltip("Show RMS and sample peaks in dBFS for the last measurement.");
        details.setClickingTogglesState(true);
        details.onClick=[this]{ repaint(); };
        finish({});
    }

    ~ChangesPanel() override { if (isTimerRunning()) capture.cancel(); }

    void cancel()
    {
        if (isTimerRunning()) finish("Measurement cancelled. Play a phrase and try again.");
    }

    void clear()
    {
        result.reset();
        details.setToggleState(false,juce::dontSendNotification);
        finish({});
    }

    void visibilityChanged() override { if (!isShowing()) cancel(); }

    void resized() override
    {
        measure.setBounds(89,6,104,26);
        details.setBounds(198,6,getWidth()-207,26);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& p=SuzEQLookAndFeel::of(*this);
        const int w=getWidth(), h=getHeight();
        g.setColour(p.surface);
        g.fillRoundedRectangle(getLocalBounds().toFloat(),5.f);
        auto text=[&](String s,int x,int y,int width,int height,juce::Colour ink,bool bold=false,int lines=1)
        {
            g.setColour(ink);
            g.setFont(juce::FontOptions(bold ? 14.f : 13.f,bold ? juce::Font::bold : juce::Font::plain));
            g.drawFittedText(s,x,y,width,height,juce::Justification::centredLeft,lines);
        };
        text("Changes",10,6,76,26,p.ink,true);
        g.setColour(p.edge);
        g.drawHorizontalLine(37,8.f,float(w-8));
        if (!result || result->status!=Report::valid)
        {
            text(isTimerRunning() ? "Measurement in progress" : "Input and final output",12,49,w-24,24,p.ink,true);
            text(message.isEmpty() ? "Play a phrase and choose Measure 3 s. See how the level and the balance of six frequency ranges change." : message,
                 12,78,w-24,65,p.ink,false,4);
            text("Listening levels stay unchanged.\nNo audio is saved to disk.",12,h-56,w-24,45,p.muted,false,2);
            return;
        }
        const auto& r=*result;
        if (details.getToggleState())
        {
            text("3 s take",10,43,82,20,p.muted,true);
            text("Input",104,43,76,20,p.ink,true);
            text("Output",187,43,84,20,p.ink,true);
            auto row=[&](int y,String name,double a,double b)
            {
                text(name,10,y,94,20,p.muted);
                text(number(a),104,y,80,20,p.ink);
                text(number(b),187,y,80,20,p.ink);
            };
            row(65,"RMS",r.input.rms,r.output.rms);
            row(88,"Sample peak",r.input.peak,r.output.peak);
            text("Levels in dBFS, including Output gain.\nRMS and sample peaks only.",10,112,w-20,39,p.ink,false,2);
            text("Bars compare each range's share of total power. A cut elsewhere can raise a share. A dash means insufficient data.",10,152,w-20,54,p.muted,false,3);
            return;
        }
        text(summary(),10,39,w-20,22,p.ink,true);
        const int step=juce::jlimit(15,26,(h-117)/6);
        double scale=3;
        for (auto v:r.changes) if (v) scale=std::max(scale,std::ceil(std::abs(*v)));
        text("3 s take   /   Power share (dB)   /   +/-"+String(int(scale)),10,61,w-20,17,p.muted);
        for (int i=0;i<6;++i)
        {
            const auto v=r.changes[size_t(i)];
            const int y=78+i*step;
            text(ranges[i],10,y,95,step,p.ink);
            const int centre=160, cy=y+step/2;
            g.setColour(p.edge.withAlpha(.35f));
            g.fillRect(centre-54,cy-3,108,6);
            if (v)
            {
                const int dx=int(std::lround(54*(*v)/scale));
                g.setColour(p.accent);
                g.fillRect(centre+std::min(0,dx),cy-3,std::abs(dx),6);
            }
            g.setColour(p.muted);
            g.fillRect(centre,cy-5,1,10);
            text(v ? number(*v) : "-",222,y,w-228,step,p.ink);
        }
        text(question(),10,79+6*step,w-20,37,p.ink,true,2);
    }
};
