#include "SaturationPanel.h"
#include "PluginProcessor.h"
#include <cmath>

//==============================================================================
SaturationPanel::SaturationPanel(SuzEQAudioProcessor& proc)
    : apvts(proc.getAPVTS())
{
    auto setupRotary = [&](juce::Slider& s, juce::Label& lbl, const juce::String& text)
    {
        s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        s.setName(text);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 24);
        addAndMakeVisible(s);

        lbl.setText(text, juce::dontSendNotification);
        lbl.setJustificationType(juce::Justification::centred);
        lbl.setFont(juce::Font(juce::FontOptions().withHeight(12.f)));
        addAndMakeVisible(lbl);
    };

    setupRotary(driveSlider, driveLabel, "Drive");
    setupRotary(mixSlider,   mixLabel,   "Mix");
    setupRotary(outSlider,   outLabel,   "Wet level");
    setupRotary(charSlider,  charLabel,  "Asymmetry");

    driveSlider.setTooltip("Drive the saturation stage harder or softer");
    mixSlider.setTooltip("Blend the clean and saturated signals");
    charSlider.setTooltip("Shape positive peaks more than negative ones. This can add even harmonics.");
    outSlider.setTooltip("Adjust only the saturated signal before Mix blends it with the clean signal.");
    charLabel.setTooltip(charSlider.getTooltip());
    outLabel.setTooltip(outSlider.getTooltip());
    driveLabel.setTooltip(driveSlider.getTooltip());
    mixLabel.setTooltip(mixSlider.getTooltip());

    // PRE / POST position toggle
    posButton.setClickingTogglesState(true);
    posButton.setTooltip("Before EQ lets the EQ shape added harmonics. After EQ lets boosts drive the saturation harder.");
    // The attachment changes the button state on the message thread.
    posButton.onStateChange = [this]() { updatePosButtonText(); };
    addAndMakeVisible(posButton);

    // APVTS attachments
    driveAttach = std::make_unique<SliderAttachment>(apvts, ParamIDs::Saturation::DRIVE, driveSlider);
    mixAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::Saturation::MIX,   mixSlider);
    outAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::Saturation::OUT,   outSlider);
    charAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::Saturation::CHAR,  charSlider);
    posAttach   = std::make_unique<ButtonAttachment>(apvts, ParamIDs::Saturation::POS,   posButton);

    for (auto* slider : {&driveSlider,&mixSlider,&outSlider,&charSlider})
        slider->onDragStart = slider->onDragEnd = [&proc]{ proc.finishEdit(); };
    posButton.onClick = [&proc]{ proc.finishEdit(); };
    power=apvts.getRawParameterValue(ParamIDs::Saturation::ON);
    for (auto* s:{&driveSlider,&mixSlider,&outSlider,&charSlider})
        s->onValueChange=[this]{ if (isVisible()) repaint(previewBounds()); };

    // Set initial button text from current parameter value
    updatePosButtonText();
}

//==============================================================================
SaturationPanel::~SaturationPanel()
{
    stopTimer();

    // Detach before destroying sliders (avoids dangling references)
    driveAttach.reset(); mixAttach.reset();
    outAttach.reset();   charAttach.reset();
    posAttach.reset();
}

//==============================================================================
void SaturationPanel::startShow()
{
    animFadeIn = true;
    animDone   = false;
    animAlpha  = 0.0f;

    setBounds(targetBounds);
    setAlpha(0.0f);
    setVisible(true);
    refreshExample();
    toFront(false);
    startTimerHz(60);
}

void SaturationPanel::startHide()
{
    animFadeIn = false;
    animDone   = false;
    startTimerHz(60);
}

//==============================================================================
void SaturationPanel::timerCallback()
{
    if (!animDone)
    {
        if (animFadeIn)
        {
            animAlpha = juce::jmin(1.0f, animAlpha + ANIM_STEP);

            setAlpha(animAlpha * animAlpha * (3.0f - 2.0f * animAlpha)); // smoothstep

            if (animAlpha >= 1.0f)
            {
                animDone = true;
                stopTimer();
            }
        }
        else
        {
            animAlpha = juce::jmax(0.0f, animAlpha - ANIM_STEP);

            setAlpha(animAlpha * animAlpha * (3.0f - 2.0f * animAlpha));

            if (animAlpha <= 0.0f)
            {
                stopTimer();
                setVisible(false);
            }
        }
    }
}

//==============================================================================
void SaturationPanel::updatePosButtonText()
{
    const bool isPre = posButton.getToggleState();
    posButton.setButtonText(isPre ? "Before EQ" : "After EQ");
}

//==============================================================================
void SaturationPanel::paint(juce::Graphics& g)
{
    const auto& p = SuzEQLookAndFeel::of(*this);
    const auto bounds = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(p.surface);
    g.fillRoundedRectangle(bounds,5.f);
    g.setColour(p.edge);
    g.drawRoundedRectangle(bounds,5.f,1.f);
    g.setFont(juce::Font(juce::FontOptions(15.f)).boldened());
    g.setColour(p.ink);
    g.drawText("Saturation",9,4,99,23,juce::Justification::centredLeft);
    if (g.clipRegionIntersects(previewBounds()))
    {
        refreshExample();
        drawCurvePreview(g);
    }
}

juce::Rectangle<int> SaturationPanel::previewBounds() const
{
    return {9,32,getWidth()-18,38+juce::jlimit(0,18,(getHeight()-209)/3)};
}

void SaturationPanel::refreshExample()
{
    if (!isVisible() || !power) return;
    const auto box=previewBounds();
    if (box.getWidth()<100) return;
    const std::array<float,5> next{power->load(std::memory_order_relaxed),float(driveSlider.getValue()),
        float(mixSlider.getValue()),float(charSlider.getValue()),float(outSlider.getValue())};
    if (next==shown && lastArea==box) return;
    shown=next;
    // Static transfer only. The DC blocker and filters depend on signal history.
    constexpr double peak=.251188643150958; // -12 dBFS
    const auto drive=juce::Decibels::decibelsToGain(double(shown[1]));
    const double mix=shown[0]>=.5f ? shown[2] : 0.;
    const auto wet=juce::Decibels::decibelsToGain(double(shown[4]))*mix;
    auto shape=[&](double x)
    {
        const double k=x<0 ? drive : drive*(1.+.5*shown[3]);
        return x*(1.-mix)+wet*std::tanh(x*k)/k;
    };
    const auto high=shape(peak), low=shape(-peak);
    const auto scale=(box.getHeight()*.5-5)/std::max({peak,high,-low});
    const float mid=float(box.getCentreY()), width=float(box.getWidth()-79);
    auto point=[&](int i,double x){return juce::Point<float>(box.getX()+6+width*i/64,mid-float(x*scale));};
    static const auto wave=[] {
        std::array<double,65> data{};
        for (int i=0;i<=64;++i) data[size_t(i)]=std::sin(juce::MathConstants<double>::twoPi*i/64);
        return data;
    }();
    // Most edits only change the wet trace. Reuse the dashed outline until
    // either the panel geometry or the shared vertical scale changes.
    if (box!=lastArea || dryScale!=scale)
    {
        lastArea=box;
        dryScale=scale;
        juce::Path dry;
        dry.startNewSubPath(point(0,0));
        for (int i=1;i<=64;++i) dry.lineTo(point(i,peak*wave[size_t(i)]));
        const float dash[]{3,2};
        juce::PathStrokeType(1.1f).createDashedStroke(dryExample,dry,dash,2);
    }
    juce::Path mixed;
    mixed.startNewSubPath(point(0,0));
    for (int i=1;i<=64;++i) mixed.lineTo(point(i,shape(peak*wave[size_t(i)])));
    juce::PathStrokeType(1.65f).createStrokedPath(mixedExample,mixed);
    positive=point(16,high);
    negative=point(48,low);
    positiveDb=juce::Decibels::gainToDecibels(high);
    const juce::String level=shown[0]<.5f?"Off":mix==0?"Dry":juce::String(positiveDb,1)+" dBFS";
    if (level==exampleLevel) return;
    exampleLevel=level;
    const auto change=positiveDb+12.;
    const auto hint="\nExample at -12 dBFS. Positive peak "+juce::String(positiveDb,1)+" dBFS ("+
        (change>=.05?"+":"")+juce::String(std::abs(change)<.05?0.:change,1)+" dB).";
    driveSlider.setTooltip("Drive the saturation stage harder or softer."+hint);
    driveSlider.setDescription(driveSlider.getTooltip());
    driveLabel.setTooltip(driveSlider.getTooltip());
}


void SaturationPanel::drawCurvePreview(juce::Graphics& g) const
{
    const auto& p=SuzEQLookAndFeel::of(*this);
    auto area=lastArea;
    g.setColour(p.graph);
    g.fillRoundedRectangle(area.toFloat(),3);
    const auto numbers=area.removeFromRight(66);
    g.setColour(p.grid(.5f));
    g.drawHorizontalLine(area.getCentreY(),area.getX()+3.f,area.getRight()-3.f);
    g.drawVerticalLine(numbers.getX(),numbers.getY()+4.f,numbers.getBottom()-4.f);
    g.setColour(p.axis);
    g.fillPath(dryExample);
    g.setFont(juce::FontOptions(11.5f));
    g.drawText("-12 dBFS in",numbers.withTrimmedBottom(numbers.getHeight()/2),juce::Justification::centred);
    g.setColour(p.line);
    g.fillPath(mixedExample);
    for(auto at:{positive,negative}) g.fillEllipse(juce::Rectangle<float>(4,4).withCentre(at));
    g.setFont(juce::FontOptions(12.f,juce::Font::bold));
    g.drawText(exampleLevel,numbers.withTrimmedTop(numbers.getHeight()/2),juce::Justification::centred);
}

//==============================================================================
void SaturationPanel::resized()
{
    const int extra = juce::jlimit(0,21,(getHeight()-209)/3);
    const int top = 72 + extra;
    const int w = getWidth()/2, h = (getHeight()-top)/2;
    auto place = [&](juce::Slider& slider, juce::Label& label, int col, int row)
    {
        const int x = col*w, y = top + row*h;
        label.setBounds(x,y,w,15);
        slider.setBounds(x+4,y+15,w-8,juce::jmin(h-17,96));
    };
    place(driveSlider,driveLabel,0,0);
    place(mixSlider,mixLabel,1,0);
    place(charSlider,charLabel,0,1);
    place(outSlider,outLabel,1,1);
    posButton.setBounds(112,3,getWidth()-121,26);
}
