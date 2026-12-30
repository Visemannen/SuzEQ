#include "BandControlPanel.h"
#include "BandEditing.h"
#include "MenuArt.h"
#include "PluginProcessor.h"
#include <cmath>

//==============================================================================
const juce::StringArray BandControlPanel::TYPE_NAMES {
    "Bell", "Low Cut", "High Cut", "Low Shelf", "High Shelf", "Notch", "Band Pass", "Tilt"
};

//==============================================================================
BandControlPanel::BandControlPanel(SuzEQAudioProcessor& proc)
    : processor(proc),
      apvts(proc.getAPVTS())
{
    // ── Band selector buttons ─────────────────────────────────────────────────
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        enabledParams[i] = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED));
        bandButtons[i].setButtonText(juce::String(i + 1));
        bandButtons[i].setClickingTogglesState(false);
        bandButtons[i].setTooltip("Select and enable band "+juce::String(i+1)+". Click again to toggle it. Shift-click an active band for channel and Solo controls.");
        bandButtons[i].onClick = [this, i]()
        {
            if (onBandTools && enabledParams[i]->load()>=.5f && juce::ModifierKeys::getCurrentModifiers().isShiftDown())
            {
                if(onBandChosen) onBandChosen(i);
                onBandTools(i);
                return;
            }
            // Capture "was already selected?" BEFORE setSelectedBand() changes it.
            const bool wasAlreadySelected = (i == selectedBand);

            if (onBandChosen) onBandChosen(i);
            else setSelectedBand(i);

            if (!wasAlreadySelected)
            {
                // First click on a new band — enable it so it appears on the graph.
                setParam(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED), 1.0f);
            }
            else if (pEnabled)
            {
                // Re-clicking the same band cycles its bypass state.
                const bool currentlyOn = pEnabled->load() >= 0.5f;
                setParam(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED),
                         currentlyOn ? 0.0f : 1.0f);
            }
        };
        addAndMakeVisible(bandButtons[i]);
    }

    // ── Filter type buttons ───────────────────────────────────────────────────
    for (int t = 0; t < 8; ++t)
    {
        static constexpr const char* tips[] = {
            "Boost or cut around the selected frequency", "Remove frequencies below the cutoff",
            "Remove frequencies above the cutoff", "Boost or cut the low end", "Boost or cut the high end",
            "Remove a narrow range of frequencies", "Keep a band of frequencies around the centre",
            "Adjust lows and highs in opposite directions" };
        typeButtons[t].setTooltip(tips[t]);
        typeButtons[t].setButtonText(TYPE_NAMES[t]);
        typeButtons[t].setComponentID("filterType"+juce::String(t));
        typeButtons[t].setClickingTogglesState(false);
        typeButtons[t].onClick = [this, t]()
        {
            setParam(ParamIDs::bandParam(selectedBand, ParamIDs::Band::TYPE), float(t));
        };
        addAndMakeVisible(typeButtons[t]);
    }

    // ── Parameter labels ──────────────────────────────────────────────────────
    auto setupStaticLabel = [&](juce::Label& lbl, const juce::String& text)
    {
        lbl.setText(text, juce::dontSendNotification);
        lbl.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(lbl);
    };

    setupStaticLabel(freqLabel,  "Frequency");
    setupStaticLabel(gainLabel,  "Gain");
    setupStaticLabel(qLabel,     "Q");
    setupStaticLabel(slopeLabel, "Slope");

    // ── Editable value labels ─────────────────────────────────────────────────
    auto setupEditLabel = [&](juce::Label& lbl, const juce::String& initial)
    {
        lbl.setText(initial, juce::dontSendNotification);
        lbl.setEditable(false, true);  // double-click to edit
        lbl.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(lbl);
    };

    setupEditLabel(freqValue, "1000 Hz");
    setupEditLabel(gainValue, "0.00 dB");
    setupEditLabel(qValue,    "0.707");

    freqValue.setTooltip("Move the band along the frequency axis. Double-click to enter Hz or kHz.");
    freqLabel.setTooltip(freqValue.getTooltip());
    slopeCombo.setTooltip("Higher dB per octave values cut more steeply. Older sounds keep their original slopes.");
    slopeLabel.setTooltip(slopeCombo.getTooltip());
    enableButton.setTooltip("Turn the selected band on or off");
    freqValue.setComponentID("frequency");
    gainValue.setComponentID("gain");
    qValue.setComponentID("q");
    auto bind = [this](juce::Label& field, BandEditing::Unit unit, const char* suffix)
    {
        field.onTextChange = [this, &field, unit, suffix]()
        {
            const int type = int(pType->load());
            if ((unit == BandEditing::Unit::db && !BandEditing::gain(type))
                || (unit == BandEditing::Unit::q && BandEditing::cut(type))) return;
            if (auto v = BandEditing::parse(field.getText(), unit))
            {
                const float lo = unit == BandEditing::Unit::hz ? 20.f
                    : unit == BandEditing::Unit::q ? .025f : -gainLimitDb;
                const float hi = unit == BandEditing::Unit::hz ? 20000.f
                    : unit == BandEditing::Unit::q ? 40.f : gainLimitDb;
                setParam(ParamIDs::bandParam(selectedBand, suffix), juce::jlimit(lo, hi, *v));
            }
            lastSelection = -1; // also restore correctly formatted text on invalid input
            refreshFromAPVTS();
        };
    };
    bind(freqValue, BandEditing::Unit::hz, ParamIDs::Band::FREQ);
    bind(gainValue, BandEditing::Unit::db, ParamIDs::Band::GAIN);
    bind(qValue, BandEditing::Unit::q, ParamIDs::Band::Q);

    // ── Slope combo ──────────────────────────────────────────────────────────
    slopeCombo.addItem("6 dB/oct",   1);
    slopeCombo.addItem("12 dB/oct",  2);
    slopeCombo.addItem("18 dB/oct",  3);
    slopeCombo.addItem("24 dB/oct",  4);
    slopeCombo.addItem("36 dB/oct",  5);
    slopeCombo.addItem("48 dB/oct",  6);
    slopeCombo.addItem("72 dB/oct",  7);
    slopeCombo.addItem("96 dB/oct",  8);
    slopeCombo.setSelectedId(2, juce::dontSendNotification);
    slopeCombo.onChange = [this]()
    {
        setParam(ParamIDs::bandParam(selectedBand, ParamIDs::Band::SLOPE),
                 float(slopeCombo.getSelectedId() - 1));
    };
    addAndMakeVisible(slopeCombo);

    // ── Enable button — intentionally subtle; it's a safety net, not a primary control ──
    enableButton.setClickingTogglesState(true);
    enableButton.onClick = [this]()
    {
        setParam(ParamIDs::bandParam(selectedBand, ParamIDs::Band::ENABLED),
                 enableButton.getToggleState() ? 1.0f : 0.0f);
    };
    addAndMakeVisible(enableButton);

    bindKnob(0, ParamIDs::Band::FREQ);
    bindKnob(1, ParamIDs::Band::GAIN);
    bindKnob(2, ParamIDs::Band::Q);
    // Read automation on the message thread, never inside a parameter callback.
    setSelectedBand(11);
    startTimerHz(30);
}

//==============================================================================
BandControlPanel::~BandControlPanel()
{
    stopTimer();
    for (auto& d : drags) d.end();
}

//==============================================================================
void BandControlPanel::Drag::end()
{
    if (target != nullptr) target->endChangeGesture();
    target = nullptr;
    band = -1;
}

void BandControlPanel::bindKnob(int index, const char* suffix)
{
    auto& knob = knobs[index];
    knob.setTooltip(index==0 ? "Adjust frequency" : index==1 ? "Boost or cut the band in dB" : "Adjust Q to change the filter shape");
    knob.setName(suffix);
    knob.setComponentID("knob-" + juce::String(suffix));
    knob.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    knob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    if (index == 0) { knob.setRange(20, 20000); knob.setSkewFactorFromMidPoint(1000); }
    if (index == 1) knob.setRange(-gainLimitDb, gainLimitDb);
    if (index == 2) { knob.setRange(.025,40); knob.setSkewFactorFromMidPoint(1); }
    knob.onDragStart = [this, index, suffix]
    {
        auto& drag = drags[index];
        drag.end();
        drag.target = apvts.getParameter(ParamIDs::bandParam(selectedBand, suffix));
        drag.band = selectedBand;
        BandEditing::begin(apvts);
        if(onKnobGesture) onKnobGesture(selectedBand,index==2);
        drag.target->beginChangeGesture();
    };
    knob.onValueChange = [this, index, suffix]
    {
        auto& drag = drags[index];
        const int type = int(pType->load());
        if (updatingFromAPVTS || (drag.target && drag.band != selectedBand)
            || (index == 1 && !BandEditing::gain(type))
            || (index == 2 && BandEditing::cut(type))) return;
        const auto id = ParamIDs::bandParam(selectedBand, suffix);
        const auto value = float(knobs[index].getValue());
        if (drag.target) BandEditing::write(apvts, id, value, true);
        else setParam(id, value);
        refreshFromAPVTS();
    };
    knob.onDragEnd = [this, index]
    {
        if(onKnobGesture) onKnobGesture(-1,false);
        drags[index].end();
        processor.finishEdit();
        lastSelection = -1;
        refreshFromAPVTS();
    };
    addAndMakeVisible(knob);
}

void BandControlPanel::setGainLimit(float limitDb)
{
    gainLimitDb = limitDb;
    knobs[1].setRange(-gainLimitDb, gainLimitDb);
    lastSelection = -1;
    refreshFromAPVTS();
}

void BandControlPanel::lookAndFeelChanged()
{
    // Do not touch the live value fields while editing.
    const auto& p = SuzEQLookAndFeel::of(*this);
    for (auto* label : {&freqLabel, &gainLabel, &qLabel, &slopeLabel})
        label->setColour(juce::Label::textColourId, p.muted);
    lastSelection = -1;
    if (pFreq) refreshFromAPVTS();
}

void BandControlPanel::setSelectedBand(int idx)
{
    if (idx < 0 || idx >= ParamIDs::NUM_BANDS) return;

    if (selectedBand != idx)
        for (auto* label : {&freqValue, &gainValue, &qValue})
            if (label->isBeingEdited()) label->hideEditor(true);
    selectedBand = idx;

    // Do NOT set toggle states here — they reflect enabled state, not selection.
    // refreshFromAPVTS() (called below) handles all button visual updates.

    // Cache new param pointers
    pFreq    = apvts.getRawParameterValue(ParamIDs::bandParam(idx, ParamIDs::Band::FREQ));
    pGain    = apvts.getRawParameterValue(ParamIDs::bandParam(idx, ParamIDs::Band::GAIN));
    pQ       = apvts.getRawParameterValue(ParamIDs::bandParam(idx, ParamIDs::Band::Q));
    pType    = apvts.getRawParameterValue(ParamIDs::bandParam(idx, ParamIDs::Band::TYPE));
    pSlope   = apvts.getRawParameterValue(ParamIDs::bandParam(idx, ParamIDs::Band::SLOPE));
    pEnabled = apvts.getRawParameterValue(ParamIDs::bandParam(idx, ParamIDs::Band::ENABLED));

    refreshFromAPVTS();
}

//==============================================================================
void BandControlPanel::timerCallback()
{
    refreshFromAPVTS();
}

//==============================================================================
void BandControlPanel::refreshFromAPVTS()
{
    if (freqValue.isBeingEdited() || gainValue.isBeingEdited() || qValue.isBeingEdited()) return;

    const float freq  = pFreq    ? pFreq->load()    : 1000.0f;
    const float gain  = pGain    ? pGain->load()    : 0.0f;
    const float q     = pQ       ? pQ->load()       : 0.707f;
    const int   type  = pType    ? int(pType->load())  : 0;
    const int   slope = pSlope   ? int(pSlope->load()) : 1;
    const bool  on    = pEnabled ? pEnabled->load() >= 0.5f : false;

    unsigned mask = 0;
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
        if (enabledParams[i]->load() >= .5f) mask |= 1u << i;
    const std::array<float, 5> values { freq, gain, q, float(type), float(slope) };
    if (lastSelection == selectedBand && mask == lastMask && values == lastValues) return;
    if (lastValues[3]!=float(type) || lastValues[4]!=float(slope)) repaint(10,48,52,15);
    updatingFromAPVTS = true;
    const bool buttonsChanged = lastSelection != selectedBand || lastMask != mask;
    if (lastSelection != selectedBand) repaint();
    if (lastSelection<0 || lastValues[3]!=float(type))
    {
        const bool shelf=type==ParamIDs::LowShelf || type==ParamIDs::HighShelf || type==ParamIDs::TiltShelf;
        const bool pass=type==ParamIDs::BandPass;
        const juce::String shape=BandEditing::qLabel(type);
        const juce::String hint=pass ? "Higher Q narrows the passband and raises the centre gain. At Q = 2 the centre gain is +6.02 dB."
            : type==ParamIDs::Notch ? "Higher Q narrows the cut, keeping more of the nearby notes."
            : type==ParamIDs::TiltShelf ? "Shape the turn around the pivot. Above Q = 1 a bump and a dip can appear."
            : shelf ? "Shape the shelf edge. Above Q = 1 a bump and a dip can appear."
            : "Higher Q narrows the boost or cut. Lower Q spreads it across more notes.";
        qLabel.setText(shape,juce::dontSendNotification);
        qLabel.setTooltip(hint);
        qValue.setTooltip(hint+" Double-click to type Q.");
        qValue.setName(shape);
        knobs[2].setName(shape);
        knobs[2].setTooltip(hint);
        gainValue.setTooltip(pass ? "Read only. Q sets the gain at this band's centre frequency."
            : type==ParamIDs::TiltShelf ? "Positive gain raises the highs and lowers the lows by half the value shown."
            : "Boost or cut in dB. Double-click to enter a value.");
        gainLabel.setTooltip(gainValue.getTooltip());
        gainValue.setName(pass ? "Centre gain" : "Gain");
        knobs[1].setTooltip(type==ParamIDs::TiltShelf ? gainValue.getTooltip() : "Boost or cut the band in dB.");
    }
    lastMask = mask;
    lastSelection = selectedBand;
    lastValues = values;

    for (int k = 0; k < 3; ++k)
        if (!drags[k].target) knobs[k].setValue(values[k], juce::dontSendNotification);
    knobs[1].setVisible(BandEditing::gain(type));
    knobs[2].setVisible(!BandEditing::cut(type));
    enableButton.setButtonText(on ? "ON" : "OFF");

    // Frequency display
    juce::String freqStr;
    if (freq < 1000.0f) freqStr = juce::String(freq, 1) + " Hz";
    else                 freqStr = juce::String(freq / 1000.0f, 2) + " kHz";
    freqValue.setText(freqStr, juce::dontSendNotification);

    // Gain display
    const bool peak = type == ParamIDs::BandPass;
    gainLabel.setText(peak ? "Centre gain" : "Gain", juce::dontSendNotification);
    gainValue.setEditable(false, !peak);
    const float shown = BandEditing::nodeGain(type, gain, q);
    gainValue.setText(juce::String(std::abs(shown) < .005f ? 0.f : shown, 2) + " dB", juce::dontSendNotification);

    // Q display
    qValue.setText(juce::String(q, 3), juce::dontSendNotification);

    // Slope combo
    slopeCombo.setSelectedId(slope + 1, juce::dontSendNotification);

    // Enable button state
    enableButton.setToggleState(on, juce::dontSendNotification);

    // Type buttons — highlight current type
    for (int t = 0; t < 8; ++t)
        typeButtons[t].setToggleState(t == type, juce::dontSendNotification);

    // Show/hide slope combo based on filter type (only for LowCut/HighCut)
    slopeCombo.setVisible(type == 1 || type == 2);  // LowCut=1, HighCut=2
    slopeLabel.setVisible(type == 1 || type == 2);

    // Show/hide gain for types that don't use it
    qLabel.setVisible(!BandEditing::cut(type));
    qValue.setVisible(!BandEditing::cut(type));
    const bool hasGain = BandEditing::gain(type) || peak;
    gainValue.setVisible(hasGain);
    gainLabel.setVisible(hasGain);

    if (buttonsChanged)
    {
        const auto& p = SuzEQLookAndFeel::of(*this);
        knobs[1].setColour(juce::Slider::rotarySliderFillColourId, p.bandButton(selectedBand));
        for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
        {
            auto& button = bandButtons[i];
            const bool enabled = (mask & (1u << i)) != 0;
            const auto ink = p.bandButton(i);
            button.setToggleState(i == selectedBand, juce::dontSendNotification);
            button.setColour(juce::TextButton::buttonOnColourId, ink);
            const auto number = p.id==SuzEQLookAndFeel::Tape ? ink.interpolatedWith(p.ink,.25f) : ink;
            button.setColour(juce::TextButton::textColourOffId, enabled ? number : p.muted);
            button.setColour(juce::TextButton::buttonColourId,
                             enabled ? p.surface.interpolatedWith(ink, .10f) : p.surface);
        }
    }

    updatingFromAPVTS = false;
}

//==============================================================================
void BandControlPanel::ValueField::paint(juce::Graphics& g)
{
    if (!isEditable() || isBeingEdited()) { Label::paint(g); return; }
    const auto& p=SuzEQLookAndFeel::of(*this);
    const bool focused=hasKeyboardFocus(false);
    g.setColour(focused?p.accent:p.surface);
    g.fillRoundedRectangle(getLocalBounds().toFloat(),4.f);
    if (focused)
    {
        g.setColour(p.selected);
        g.setFont(getLookAndFeel().getLabelFont(*this).boldened());
        g.drawFittedText(getText(),getLocalBounds().reduced(5,0),juce::Justification::centredLeft,1);
    }
    else
    {
        Label::paint(g);
        g.setColour(p.edge);
        g.fillRect(2,getHeight()-2,getWidth()-4,2);
    }
}

void BandControlPanel::paint(juce::Graphics& g)
{
    const auto& p = SuzEQLookAndFeel::of(*this);
    g.fillAll(p.panel);
    g.setColour(p.edge);
    g.drawHorizontalLine(31, 10, float(getWidth()-10));
    for (int x : {controlsLeft-4,getWidth()-rightReserve-4}) g.drawVerticalLine(x,38.f,93.f);
    g.setColour(p.muted);
    g.setFont(juce::Font(juce::FontOptions(12.f)).boldened());
    g.drawText("BAND " + juce::String(selectedBand+1), 7, 31, 58, 18, juce::Justification::centred);
    if (g.clipRegionIntersects({10,48,52,15}))
    {
        juce::Graphics::ScopedSaveState save(g);
        g.addTransform(juce::AffineTransform::scale(1.f,.62f).translated(18,55));
        SuzEQ::paintFilter(g,{0,-10,36,20},int(lastValues[3]),int(lastValues[4]),p.ink);
    }
}

void BandControlPanel::resized()
{
    const int width = getWidth() - 282;
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        const int left = width*i/24;
        bandButtons[i].setBounds(10+left, 3, width*(i+1)/24-left-2, 25);
    }
    const int cy = (getHeight()+32)/2;
    enableButton.setBounds(13, cy-2, 46, 26);
    constexpr int order[] {0, 1, 2, 4, 5, 3, 6, 7};
    for (int i = 0; i < 8; ++i)
        typeButtons[i].setBounds(71+(order[i]%4)*typePitch, cy-topOffset+(order[i]/4)*rowPitch, typeWidth, rowHeight);

    const int spacing = (getWidth()-controlsLeft-rightReserve)/3;
    auto place = [&](int index, juce::Label& name, juce::Label& value)
    {
        const int x = controlsLeft + index*spacing;
        const int dial=juce::jlimit(40,48,spacing-74);
        knobs[index].setBounds(x,cy-dial/2,dial,dial);
        name.setBounds(x+dial, cy-21, spacing-dial,20);
        value.setBounds(x+dial,cy,juce::jmin(90,spacing-dial-4),26);
    };
    place(0,freqLabel,freqValue);
    place(1,gainLabel,gainValue);
    place(2,qLabel,qValue);
    slopeLabel.setBounds(controlsLeft+11+spacing,cy-24,100,20);
    slopeCombo.setBounds(controlsLeft+11+spacing,cy-4,135,27);
}

void BandControlPanel::setParam(const juce::String& paramID, float value)
{
    if (updatingFromAPVTS) return;

    BandEditing::begin(apvts);
    BandEditing::write(apvts, paramID, value);
    processor.finishEdit();
    refreshFromAPVTS();
}
