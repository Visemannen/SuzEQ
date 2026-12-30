#include "EQGraphComponent.h"
#include "BandEditing.h"
#include "PluginProcessor.h"
#include <cmath>
#include <algorithm>

//==============================================================================
EQGraphComponent::EQGraphComponent(SuzEQAudioProcessor& proc)
    : processor(proc),
      apvts(proc.getAPVTS())
{
    // Cache APVTS parameter pointers
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        bandParams[i].freq    = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::FREQ));
        bandParams[i].gain    = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::GAIN));
        bandParams[i].q       = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::Q));
        bandParams[i].type    = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::TYPE));
        bandParams[i].slope   = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::SLOPE));
        bandParams[i].enabled = apvts.getRawParameterValue(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED));

        // Register as listener for all params so curveNeedsUpdate is set
        // whenever anything changes (including automation, type, Q, slope)
        apvts.addParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::FREQ),    this);
        apvts.addParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::GAIN),    this);
        apvts.addParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::Q),       this);
        apvts.addParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::TYPE),    this);
        apvts.addParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::SLOPE),   this);
        apvts.addParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED), this);
    }

    analyzerPreParam  = apvts.getRawParameterValue(ParamIDs::ANALYZER_PRE);
    analyzerPostParam = apvts.getRawParameterValue(ParamIDs::ANALYZER_POST);

    // Create 24 band nodes
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        bandNodes[i] = std::make_unique<BandNode>(i, this);
        bandNodes[i]->setVisible(false);
        addAndMakeVisible(*bandNodes[i]);
    }

    addChildComponent(tools);
    tools.route=[this](int lane)
    {
        if(toolBand<0 || soloBand>=0)return;
        if(!processor.setBandChannel(toolBand,lane,toolEpoch)) return;
        tools.select(lane);
        curveNeedsUpdate=true;
    };
    tools.solo.start=[this]{beginSolo();};
    tools.solo.finish=[this](bool commit){finishSolo(commit);};
    tools.solo.move=[this](int dx)
    {
        if(soloBand<0)return;
        auto& listen=processor.getEQProcessor().bandSolo();
        if(listen.selected()!=soloBand || processor.getRestoreEpoch()!=toolEpoch || !processor.canSolo())
            return finishSolo(false);
        sweepHz=juce::jlimit(20.f,20000.f,startHz*std::pow(10.f,3.f*dx/float(std::max(1,getWidth()))));
        listen.start(soloBand,sweepHz);
        repaint();
    };

    // Add spectrum display (transparent to mouse)
    addAndMakeVisible(spectrumDisplay);
    spectrumDisplay.toBack();
    spectrumDisplay.setFrequencyRange(MIN_FREQ, MAX_FREQ);
    spectrumDisplay.setGainRange(-90.0f, 6.0f);
    spectrumDisplay.setFloorDb(-80.0f);

    processor.getEQProcessor().getSpectrumAnalyzer().setActive(true);
    // 60fps timer
    startTimerHz(60);
}

//==============================================================================
EQGraphComponent::~EQGraphComponent()
{
    stopTimer();
    hideTools();
    if (draggingBandIndex >= 0) notifyDragEnded(draggingBandIndex);
    processor.getEQProcessor().getSpectrumAnalyzer().setActive(false);

    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        apvts.removeParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::FREQ),    this);
        apvts.removeParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::GAIN),    this);
        apvts.removeParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::Q),       this);
        apvts.removeParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::TYPE),    this);
        apvts.removeParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::SLOPE),   this);
        apvts.removeParameterListener(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED), this);
    }
}

//==============================================================================
void EQGraphComponent::finishDrag()
{
    if (draggingBandIndex < 0) return;
    const auto index = draggingBandIndex;
    bandNodes[index]->cancelDrag();
    notifyDragEnded(index);
    refreshBandNode(index);
}

void EQGraphComponent::resized()
{
    finishDrag();
    hideTools();
    clearReference();
    spectrumDisplay.setBounds(getLocalBounds());
    curveNeedsUpdate=true;

    // Reposition all visible band nodes
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
        refreshBandNode(i);
}

//==============================================================================
// Coordinate mapping
float EQGraphComponent::freqToX(float hz) const noexcept
{
    const float w = float(getWidth());
    if (hz <= 0.0f) return 0.0f;
    return w * std::log10(hz / MIN_FREQ) / std::log10(MAX_FREQ / MIN_FREQ);
}

float EQGraphComponent::gainToY(float dB) const noexcept
{
    const float h    = float(getHeight());
    const float minG = -displayMaxGain;
    const float maxG =  displayMaxGain;
    return h * (1.0f - (dB - minG) / (maxG - minG));
}

float EQGraphComponent::xToFreq(float x) const noexcept
{
    const float w = float(getWidth());
    return MIN_FREQ * std::pow(MAX_FREQ / MIN_FREQ, x / w);
}

float EQGraphComponent::yToGain(float y) const noexcept
{
    const float h    = float(getHeight());
    const float minG = -displayMaxGain;
    const float maxG =  displayMaxGain;
    return minG + (1.0f - y / h) * (maxG - minG);
}

//==============================================================================
void EQGraphComponent::setSpectrumFrozen(bool frozen) noexcept
{
    spectrumFrozen = frozen;
    processor.getEQProcessor().getSpectrumAnalyzer().setActive(!frozen);
    if (!frozen) spectrumDisplay.clear();
}

void EQGraphComponent::timerCallback()
{
    // ── Spectrum (30 Hz) ────────────────────────────────────────────────────────
    // Decoupled from the 60 Hz node/curve repaint so that FFT processing and
    // the spectrum repaint don't compete with dragging — halves the GPU overdraw
    // and eliminates the source of flicker when moving nodes.
    if (!spectrumFrozen && (spectrumTickCounter ^= 1) == 0)
    {
        const bool showPre  = analyzerPreParam  && analyzerPreParam->load()  >= 0.5f;
        const bool showPost = analyzerPostParam && analyzerPostParam->load() >= 0.5f;
        spectrumDisplay.updateSpectrum(processor.getEQProcessor().getSpectrumAnalyzer(),
                                       showPre, showPost);
    }

    // ── Mode transition animation (60 Hz) ──────────────────────────────────────
    // Drives Y-axis zoom (displayMaxGain) without changing skin.
    // Pure message-thread math: ~3 float ops, zero audio impact.
    const bool animating = modeTransitionValue != modeTransitionTarget;
    if (modeTransitionValue != modeTransitionTarget)
    {
        constexpr float SPEED = 1.0f / 18.0f;  // ~300 ms at 60 Hz
        const float dir = (modeTransitionTarget > modeTransitionValue) ? SPEED : -SPEED;
        modeTransitionValue = juce::jlimit(0.0f, 1.0f, modeTransitionValue + dir);

        // Snap to exact target when close enough to avoid float imprecision
        if (std::abs(modeTransitionValue - modeTransitionTarget) < SPEED * 0.5f)
            modeTransitionValue = modeTransitionTarget;
    }
    // Smoothstep easing: s-curve for natural acceleration + deceleration
    {
        const float v = modeTransitionValue;
        const float t = v * v * (3.0f - 2.0f * v);
        // Zoom between the two dB scales
        displayMaxGain = 12.0f + t * 18.0f;
    }
    // ── EQ curve + nodes (60 Hz) ────────────────────────────────────────────
    // Only recompute the curve when a parameter actually changed — saves
    // significant CPU at idle, including when inspecting a narrow filter.
    const double displayRate = processor.getEQProcessor().getDisplayRate();
    const bool legacy = processor.getEQProcessor().usesLegacyDSP();
    const auto routes=processor.getTotalNumInputChannels()==2?processor.getEQProcessor().channels():0;
    if(toolBand>=0 && toolEpoch!=processor.getRestoreEpoch())hideTools();
    if(soloBand>=0 && (!processor.canSolo() || processor.getEQProcessor().bandSolo().selected()!=soloBand))
        finishSolo(false);
    const bool changed = curveNeedsUpdate.exchange(false) || routes!=shownChannels || displayRate != lastDisplayRate || legacy != lastLegacyDSP;
    if ((reference.slot || reference.band>=0) &&
        (animating || displayRate!=lastDisplayRate || legacy!=lastLegacyDSP ||
         reference.epoch!=processor.getRestoreEpoch() ||
         (reference.wheelUntil>0 && juce::Time::getMillisecondCounterHiRes()>=reference.wheelUntil)))
        clearReference();
    if (!changed && !animating) return;
    if (changed || (split && animating))
    {
        shownChannels=routes;
        lastDisplayRate = displayRate;
        lastLegacyDSP = legacy;
        recomputeEQCurve();
    }

    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
        refreshBandNode(i);
    positionTools();

    repaint();
}

//==============================================================================
void EQGraphComponent::parameterChanged(const juce::String& /*paramID*/, float /*newValue*/)
{
    // May run on the audio thread.
    // Just flag for refresh — timerCallback will handle the actual update.
    curveNeedsUpdate = true;
}

//==============================================================================
void EQGraphComponent::setNarrowScale(bool narrow) noexcept
{
    modeTransitionTarget = narrow ? 0.0f : 1.0f;
}

//==============================================================================
void EQGraphComponent::recomputeEQCurve()
{
    curve.bands.clear();
    if(laneFor(activeBand)) primaryLane=laneFor(activeBand);
    split=false;
    secondTrace.clear();
    const auto rate=lastDisplayRate>0 ? lastDisplayRate : 44100.;
    for (size_t i=0;i<bandParams.size();++i)
    {
        const auto& src=bandParams[i];
        frameEnabled[i]=src.enabled->load()>=.5f;
        if (!frameEnabled[i]) continue;
        auto& b=frameBands[i];
        b.sampleRate=rate;
        b.legacyCuts=lastLegacyDSP;
        b.freqHz=src.freq->load();
        b.gainDb=processor.getEQProcessor().displayGain(src.gain->load());
        b.q=src.q->load();
        b.type=static_cast<SuzEQ::FilterType>(int(src.type->load()));
        b.slopeIndex=int(src.slope->load());
        const int lane=laneFor(int(i));
        if(lane) split=true;
        if(!lane || lane==primaryLane) curve.bands.push_back(b);
    }
    curve.sample(float(juce::jmax(1,getWidth())));
    if(split)
    {
        SuzEQ::DisplayCurve other;
        for(int i=0;i<24;++i)
            if(frameEnabled[i] && laneFor(i)!=primaryLane) other.bands.push_back(frameBands[i]);
        other.sample(float(std::max(1,getWidth())));
        juce::Path trace;
        for(size_t i=0;i<other.db.size();++i)
        {
            const auto v=gainToY(juce::jlimit(-displayMaxGain-6,displayMaxGain+6,float(other.db[i])));
            if(i==0)trace.startNewSubPath(0,v);
            else trace.lineTo(other.x[i],v);
        }
        const float pattern[]{6,4};
        juce::PathStrokeType(1.6f).createDashedStroke(secondTrace,trace,pattern,2);
    }
    if (reference.band>=0 && !frameEnabled[size_t(reference.band)]) clearReference();
    if (reference.q) markQChange();
    updateReadout();
}

void EQGraphComponent::setBandDetail(bool enabled)
{
    detailEnabled=enabled;
    updateReadout();
    repaint();
}

void EQGraphComponent::updateReadout()
{
    displayedBand=-1;
    if (activeBand<0 || activeBand>=int(frameBands.size()) || !frameEnabled[activeBand]) return;
    displayedBand=activeBand;
    const auto& b=frameBands[activeBand];
    const double centre=std::clamp(b.freqHz,20.,20000.);
    SuzEQ::DisplayCurve::evaluate(curve.bands,&centre,&centreDb,1);
    if (!detailEnabled) return;
    // Keep an exact centre sample even next to either boundary.
    const bool wide=BandEditing::cut(int(b.type)) || b.type==SuzEQ::FilterType::TiltShelf
        || b.type==SuzEQ::FilterType::LowShelf || b.type==SuzEQ::FilterType::HighShelf;
    const auto width=wide ? .6 : std::clamp(3.2/b.q,.08,.75);
    const auto angle=juce::MathConstants<double>::twoPi*centre/b.sampleRate;
    const auto half=centre*width*std::clamp(std::sin(angle)/angle,.25,1.);
    const auto step=std::pow(10.,std::floor(std::log10(half)));
    const auto radius=step*std::ceil(half/step-1.e-6);
    detailLow=std::max(20.,centre-radius);
    detailHigh=std::min(20000.,centre+radius);
    std::array<double,detailCount> hz;
    for (int i=0;i<detailCount;++i)
        hz[i]=detailLow+(detailHigh-detailLow)*i/(detailCount-1);
    detailIndex=juce::roundToInt((centre-detailLow)/(detailHigh-detailLow)*(detailCount-1));
    hz[detailIndex]=centre;
    SuzEQ::DisplayCurve::evaluate(curve.bands,hz.data(),detailDb.data(),detailCount);
}

//==============================================================================
float EQGraphComponent::nodeY(int i, int type, float db, float q) const noexcept
{
    float position = BandEditing::nodeGain(type, db, q);
    if (BandEditing::cut(type))
    {
        const int slope = int(bandParams[i].slope->load());
        const bool legacyOdd = processor.getEQProcessor().usesLegacyDSP() && (slope == 0 || slope == 2);
        position = legacyOdd ? -6.0206f : -3.0103f;
    }
    return gainToY(juce::jlimit(-displayMaxGain, displayMaxGain, position));
}

void EQGraphComponent::refreshBandNode(int i)
{
    if (!bandParams[i].freq || !bandParams[i].enabled) return;

    // Never reposition a node while the user is actively dragging it —
    // doing so causes the node to jump back underneath the cursor each frame.
    if (i == draggingBandIndex) return;

    const bool enabled = bandParams[i].enabled->load() >= 0.5f;

    // Early exit for disabled bands — just hide and skip all the param reads.
    if (!enabled)
    {
        bandNodes[i]->setVisible(false);
        return;
    }

    const float freq  = bandParams[i].freq->load();
    const float gain  = bandParams[i].gain  ? bandParams[i].gain->load()        : 0.0f;
    const float q     = bandParams[i].q     ? bandParams[i].q->load()           : 0.707f;
    const int   type  = bandParams[i].type  ? int(bandParams[i].type->load())   : 0;
    const int   slope = bandParams[i].slope ? int(bandParams[i].slope->load())  : 1;

    BandNode::Params p;
    p.freq    = freq;
    p.gain    = gain;
    p.q       = q;
    p.type    = type;
    p.slope   = slope;
    p.enabled = true;

    bandNodes[i]->setParamsFromAPVTS(p);
    bandNodes[i]->setVisible(true);

    // Centre the node at (freq, gain) in graph coordinates
    const float cx = freqToX(freq);
    const float cy = nodeY(i, type, gain, q);
    bandNodes[i]->placeAt(cx,cy);
}

//==============================================================================
void EQGraphComponent::paint(juce::Graphics& g)
{
    drawBackground(g);
    drawGrid(g);
    // The label strip stays inside the full calibrated drag range.
    // Theme panels can be light even when the graph is dark (Tape).
    // Mix towards the graph's own axis colour instead.
    g.setColour(SuzEQLookAndFeel::of(*this).grid(.04f));
    g.fillRect(0,getHeight()-20,getWidth(),20);
    drawFrequencyLabels(g);
    drawGainLabels(g);
    drawReference(g);
    drawEQCurve(g);
}

//==============================================================================
void EQGraphComponent::drawBackground(juce::Graphics& g)
{
    g.setColour(SuzEQLookAndFeel::of(*this).graph);
    g.fillRect(getLocalBounds());
}

//==============================================================================
void EQGraphComponent::drawGrid(juce::Graphics& g)
{
    const float h = float(getHeight());
    const float w = float(getWidth());

    // ── Frequency grid lines ─────────────────────────────────────────────────
    // Major lines: 100Hz, 1kHz, 10kHz
    // Minor lines: decades subdivisions
    static const float majorFreqs[] = { 100.0f, 1000.0f, 10000.0f };
    static const float minorFreqs[] = {
        20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f,
        200.0f, 300.0f, 400.0f, 500.0f, 600.0f, 700.0f, 800.0f,
        2000.0f, 3000.0f, 4000.0f, 5000.0f, 6000.0f, 7000.0f, 8000.0f,
        20000.0f
    };

    // Minor frequency lines
    g.setColour(SuzEQLookAndFeel::of(*this).grid(.13f));
    for (float f : minorFreqs)
    {
        const float x = freqToX(f);
        g.drawLine(x, 0.0f, x, h, 0.5f);
    }

    // Major frequency lines
    g.setColour(SuzEQLookAndFeel::of(*this).grid(.29f));
    for (float f : majorFreqs)
    {
        const float x = freqToX(f);
        g.drawLine(x, 0.0f, x, h, 1.0f);
    }

    // ── Gain grid lines ──────────────────────────────────────────────────────
    // Lines at every 6 dB; only draw those within the current animated display range.
    static const float gainLines[] = { -30.0f, -24.0f, -18.0f, -12.0f, -6.0f,
                                         0.0f,
                                         6.0f,  12.0f,  18.0f,  24.0f, 30.0f };

    const auto& theme = SuzEQLookAndFeel::of(*this);
    const auto minor = theme.grid(.28f);
    const auto centreLine = theme.grid(.62f);
    for (float dB : gainLines)
    {
        // Skip lines outside the current animated display window (with small margin)
        if (std::abs(dB) > displayMaxGain + 3.0f) continue;

        const float y = gainToY(dB);
        if (dB == 0.0f)
        {
            g.setColour(centreLine);
            g.drawLine(0.0f, y, w, y, 1.5f);
        }
        else
        {
            g.setColour(minor);
            g.drawLine(0.0f, y, w, y, 0.5f);
        }
    }
}

//==============================================================================
void EQGraphComponent::drawFrequencyLabels(juce::Graphics& g)
{
    const float h = float(getHeight());
    g.setFont(juce::FontOptions(14.f,juce::Font::bold));
    g.setColour(SuzEQLookAndFeel::of(*this).axis);

    static const std::pair<float, const char*> labels[] = {
        { 20.0f,    "20" },
        { 50.0f,    "50" },
        { 100.0f,   "100" },
        { 200.0f,   "200" },
        { 500.0f,   "500" },
        { 1000.0f,  "1k" },
        { 2000.0f,  "2k" },
        { 5000.0f,  "5k" },
        { 10000.0f, "10k" },
        { 20000.0f, "20k" }
    };

    for (const auto& [freq, label] : labels)
    {
        const float x = freqToX(freq);
        int left=juce::jlimit(0,juce::jmax(0,getWidth()-36),int(x)-18);
        // Keep labels within half a division of their tick, even with
        // multiple notches next to each other.
        auto clear=[&](int origin)
        {
            if (origin<0 || origin+36>getWidth()) return false;
            for (size_t i=0;i<frameBands.size();++i)
                if (frameEnabled[i] && frameBands[i].type==SuzEQ::FilterType::Notch
                        && std::abs(freqToX(float(frameBands[i].freqHz))-origin-18)<21)
                    return false;
            return true;
        };
        if (!clear(left))
        {
            if (clear(left+22)) left+=22;
            else if (clear(left-22)) left-=22;
            else continue;
        }
        g.drawText(label,left,int(h)-19,36,18,juce::Justification::centred);
    }
}

//==============================================================================
void EQGraphComponent::drawGainLabels(juce::Graphics& g)
{
    g.setFont(juce::FontOptions(14.f,juce::Font::bold));

    g.setColour(SuzEQLookAndFeel::of(*this).axis);

    const int step=getHeight()/displayMaxGain<9 ? 12 : 6;
    int previous=-20;
    for (int dB=30;dB>=-30;dB-=6)
    {
        if (std::abs(dB)>displayMaxGain || (dB%step!=0 && std::abs(dB)!=displayMaxGain)) continue;
        int y=juce::jlimit(0,juce::jmax(0,getHeight()-36),int(gainToY(float(dB)))-(dB==0?16:8));
        if (dB<0 && -dB<displayMaxGain && y>getHeight()-52) continue;
        if (y<previous+16 && dB!=0) continue;
        previous=y;
        g.drawText((dB>0?"+":juce::String())+juce::String(dB),4,y,32,16,juce::Justification::centredLeft);
        if (dB==-displayMaxGain)
        {
            const auto bottom=float(getHeight()-1);
            g.drawLine(1.f,float(y+8),1.f,bottom);
            g.drawLine(1.f,bottom,8.f,bottom);
        }
    }
}

//==============================================================================
// References live on the editor thread. Reuse the exact points the user
// saw at drag start. Stroke the dashed line once, even with a running FFT.
void EQGraphComponent::cacheReference(const SuzEQ::DisplayCurve& data)
{
    reference.epoch=processor.getRestoreEpoch();
    juce::Path line;
    line.preallocateSpace(int(data.x.size())*3+4);
    for(size_t i=0;i<data.x.size();++i)
    {
        const float y=gainToY(juce::jlimit(-displayMaxGain-6,displayMaxGain+6,float(data.db[i])));
        if (i==0) line.startNewSubPath(data.x[i],y);
        else line.lineTo(data.x[i],y);
    }
    const float pattern[]{5,4};
    juce::PathStrokeType(1.35f).createDashedStroke(reference.dashes,line,pattern,2);
    repaint();
}

void EQGraphComponent::beginReference(int band,bool q)
{
    clearReference();
    if (band<0 || band>=int(frameEnabled.size()) || !frameEnabled[size_t(band)] || curve.x.empty()) return;
    reference.band=band;
    reference.q=q;
    if(q) { reference.x=curve.x; reference.db=curve.db; }
    cacheReference(curve);
}

void EQGraphComponent::clearReference()
{
    if (!reference.slot && reference.band<0) return;
    reference={};
    repaint();
}

void EQGraphComponent::previewSlot(char id,const juce::ValueTree& sound)
{
    if (!id || !sound.isValid() || reference.band>=0 || reference.slot==id || getWidth()<1) return;
    const bool stereo=processor.getTotalNumInputChannels()==2;
    const bool compareLane=stereo && (split || SuzEQ::BandChannels::read(sound)!=0);
    auto data=SuzEQ::DisplayCurve::fromSound(sound,processor.getEQProcessor().getDisplayRate(),compareLane?primaryLane:0);
    data.sample(float(getWidth()));
    reference.slot=id;
    reference.caption="Snapshot "+juce::String::charToString(id)+"  /  EQ only";
    if(compareLane)reference.caption+="  /  "+juce::String(SuzEQ::BandChannels::name(primaryLane));
    cacheReference(data);
}

void EQGraphComponent::hideSlotPreview()
{
    if (reference.slot) clearReference();
}

void EQGraphComponent::showEditHint(juce::String text)
{
    if(editHint==text) return;
    editHint=std::move(text);
    repaint(40,4,270,24);
}

void EQGraphComponent::markQChange()
{
    // Use the two existing meshes. This is the visible change in the sum,
    // not a nominal bandwidth (shelf Q, for instance, controls shape).
    const auto& x=reference.x;
    const auto& db=reference.db;
    reference.left=float(getWidth());
    reference.right=0;
    size_t i=1;
    for(size_t j=0;j<curve.x.size() && x.size()>1;++j)
    {
        const float at=curve.x[j];
        while (i+1<x.size() && x[i]<at) ++i;
        const double before=db[i-1]+(db[i]-db[i-1])*(at-x[i-1])/(x[i]-x[i-1]);
        if (std::abs(curve.db[j]-before)<.1) continue;
        reference.left=std::min(reference.left,at);
        reference.right=at;
    }
}

void EQGraphComponent::drawReference(juce::Graphics& g)
{
    if (!reference.slot && reference.band<0 && editHint.isEmpty()) return;
    const auto& p=SuzEQLookAndFeel::of(*this);
    if (reference.q && reference.right>reference.left)
    {
        g.setColour(p.line.withAlpha(.095f));
        g.fillRect(reference.left,0.f,reference.right-reference.left,float(getHeight()-20));
        g.setColour(p.line.withAlpha(.68f));
        for(float x:{reference.left,reference.right}) g.drawLine(x,0,x,float(getHeight()-20),1.f);
    }
    g.setColour(p.axis.withAlpha(.9f));
    g.fillPath(reference.dashes);
    const auto& title=editHint.isNotEmpty()?editHint:reference.caption;
    if(title.isEmpty()) return;
    const int width=editHint.isNotEmpty()?260:reference.caption.length()>22?220:149;
    g.setColour(p.graph);
    g.fillRoundedRectangle(42,5,float(width),21,3);
    g.setColour(p.axis);
    g.setFont(juce::FontOptions(12.f,juce::Font::bold));
    g.drawText(title,48,5,width-12,21,juce::Justification::centredLeft);
}

void EQGraphComponent::drawEQCurve(juce::Graphics& g)
{
    if (curve.x.empty()) return;
    const auto stroke=split?SuzEQ::laneInk(*this,primaryLane):SuzEQLookAndFeel::of(*this).line;
    if(split && !reference.slot && reference.band<0)
    {
        g.setColour(SuzEQ::laneInk(*this,3-primaryLane).withAlpha(.82f));
        g.fillPath(secondTrace);
    }
    if(soloBand>=0)
    {
        const auto& b=frameBands[soloBand];
        const float span=float(std::asinh(.5/std::max(.25,b.q)));
        const bool low=b.type==SuzEQ::FilterType::LowCut || b.type==SuzEQ::FilterType::LowShelf;
        const bool high=b.type==SuzEQ::FilterType::HighCut || b.type==SuzEQ::FilterType::HighShelf;
        const float left=low?0:freqToX(high?sweepHz:sweepHz*std::exp(-span));
        const float right=high?float(getWidth()):freqToX(low?sweepHz:sweepHz*std::exp(span));
        g.setColour(stroke.withAlpha(.15f));
        g.fillRect(left,0.f,right-left,float(getHeight()-20));
        g.setColour(stroke);
        g.drawVerticalLine(int(freqToX(sweepHz)),0,float(getHeight()-20));
    }
    juce::Path path;
    path.preallocateSpace(int(curve.x.size())*3+12);
    for (size_t i=0;i<curve.x.size();++i)
    {
        const auto y=gainToY(juce::jlimit(-displayMaxGain-6,displayMaxGain+6,float(curve.db[i])));
        if (i==0) path.startNewSubPath(0,y);
        else path.lineTo(curve.x[i],y);
    }
    auto fill=path;
    fill.lineTo(float(getWidth()),gainToY(0));
    fill.lineTo(0,gainToY(0));
    fill.closeSubPath();
    g.setColour(stroke.withAlpha(.15f));
    g.fillPath(fill);
    g.setColour(stroke);
    g.strokePath(path,juce::PathStrokeType(2.1f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}

void EQGraphComponent::paintOverChildren(juce::Graphics& g)
{
    if (getWidth()<1 || getHeight()<1) return;
    g.setColour(SuzEQLookAndFeel::of(*this).line);
    for (size_t i=0;i<frameBands.size();++i)
    {
        if (!frameEnabled[i] || frameBands[i].type!=SuzEQ::FilterType::Notch) continue;
        const auto x=juce::jlimit(5.f,float(juce::jmax(5,getWidth()-5)),freqToX(float(frameBands[i].freqHz)));
        const auto y=float(getHeight()-2);
        g.drawLine(x-5,y-6,x,y,2);
        g.drawLine(x+5,y-6,x,y,2);
    }
    if (split || soloBand>=0) drawChannels(g);
    if (toolBand<0)
    {
        if (showCursorReadout) drawCursorReadout(g);
        drawBandReadout(g);
    }
}

// Keep the numbers clear even when the spectrum is crowded. The 38 px
// mouse targets may intersect the overlay, the visible discs take priority.
juce::Rectangle<int> EQGraphComponent::readoutBounds(std::optional<juce::Point<int>> pointer) const
{
    using namespace juce;
    if (displayedBand<0) return {};
    const auto pos=bandNodes[displayedBand]->getBounds().getCentre();
    const bool compact=getHeight()<255 || getWidth()<822
                    || std::count(frameEnabled.begin(),frameEnabled.end(),true)>8;
    auto place=[&](int width,int height)
    {
        const auto area=getLocalBounds().reduced(height<=48?2:5).withTrimmedBottom(19);
        if (width>area.getWidth() || height>area.getHeight()) return Rectangle<int>{};
        int best=std::numeric_limits<int>::max();
        Rectangle<int> box;
        auto consider=[&](int x,int y)
        {
            auto r=Rectangle<int>(x,y,width,height).constrainedWithin(area);
            if (pointer && r.expanded(6).contains(*pointer)) return;
            int score=r.getX()<34?1:0;
            for (auto& n:bandNodes)
                if (n->isVisible() && r.intersects(n->getBounds()))
                {
                    if (r.expanded(n->getBandIndex()==displayedBand?15:10).contains(n->getBounds().getCentre())) return;
                    score+=10;
                }
            if (pointer && showCursorReadout && r.expanded(120,25).contains(*pointer)) score+=3;
            if (score<best) { best=score; box=r; }
        };
        if (!detailEnabled)
        {
            consider(pos.x+23,pos.y-height/2-7);
            consider(pos.x-width-23,pos.y-height/2-7);
            consider(pos.x-width/2,pos.y-height-24);
            consider(pos.x-width/2,pos.y+24);
        }
        for (int y:{area.getY(),area.getBottom()-height})
            for (int x:{area.getX()+32,area.getRight()-width,area.getX(),area.getCentreX()-width/2})
                consider(x,y);
        if (box.isEmpty())
        {
            // Search beside the numbered handles, including gaps between columns.
            for (auto& n:bandNodes)
                if (n->isVisible())
                {
                    const auto centre=n->getBounds().getCentre();
                    for (int y:{area.getY(),area.getBottom()-height})
                        for (int x:{centre.x+16,centre.x-width-16}) consider(x,y);
                }
        }
        return box;
    };
    if (!detailEnabled) return place(264,36);
    if (!compact)
        if (auto large=place(376,138); !large.isEmpty()) return large;
    if (auto normal=place(270,102); !normal.isEmpty()) return normal;
    if (auto shallow=place(270,48); !shallow.isEmpty()) return shallow;
    return place(228,40);
}

void EQGraphComponent::drawBandReadout(juce::Graphics& g)
{
    using namespace juce;
    if (displayedBand<0 || getWidth()<310 || getHeight()<120) return;
    const auto& node=*bandNodes[displayedBand];
    const auto& band=frameBands[displayedBand];
    const bool cut=BandEditing::cut(int(band.type));
    if (!node.isVisible() || (!detailEnabled && draggingBandIndex<0 && !node.isMouseOver()
            && (cut || band.q<8))) return;
    const auto& t=SuzEQLookAndFeel::of(*this);
    const auto colour=t.bandButton(displayedBand);
    const auto ink=t.ink;
    const auto box=readoutBounds(isMouseOver(true) ? std::optional{getMouseXYRelative()} : std::nullopt);
    if (box.isEmpty()) return;
    const auto width=box.getWidth(),height=box.getHeight();
    const bool compact=width<=270, shallow=height<=48;

    auto hz=[](double f)
    {
        return f<1000 ? String(f,1)+" Hz" : String(f*.001,2)+" kHz";
    };
    auto db=[](double d){return (d>=.05?"+":String())+String(std::abs(d)<.05?0.:d,1)+" dB";};
    const auto depth=centreDb < -displayMaxGain-.05 ? "Below -"+String(displayMaxGain,0)+" dB" : db(centreDb);
    const auto shape=cut ? String(SuzEQ::slopeIndexToPoles(band.slopeIndex)*6)+" dB/oct"
                         : "Q "+String(band.q,band.q<1?3:2);
    Graphics::ScopedSaveState save(g);
    g.setOrigin(box.getPosition());
    g.setColour(t.surface);
    g.fillRoundedRectangle(0,0,float(width),float(height),6);
    g.setColour(colour);
    g.drawRoundedRectangle(0,0,float(width),float(height),6,1.3f);
    g.setColour(ink);
    g.setFont(FontOptions(14.f,Font::bold));
    if (!detailEnabled)
    {
        g.drawFittedText(hz(band.freqHz)+"    "+shape+"    EQ: "+depth,
                         6,0,width-12,height,Justification::centred,1);
        return;
    }
    static const char* names[]={"Bell","Low Cut","High Cut","Low Shelf","High Shelf","Notch","Band Pass","Tilt"};
    const int pad=compact?9:14;
    if (shallow)
    {
        g.setFont(FontOptions(12.f,Font::bold));
        const int row=(height-2)/3;
        g.drawFittedText(String(displayedBand+1)+"  "+names[int(band.type)]+"   "+shape,6,1,105,row,Justification::centredLeft,1);
        g.drawText(hz(band.freqHz),6,1+row,104,row,Justification::centredLeft);
        g.drawFittedText("EQ: "+depth,6,1+row*2,104,row,Justification::centredLeft,1);
    }
    else
    {
        g.drawText(String(displayedBand+1)+"   "+names[int(band.type)],pad,6,137,19,Justification::centredLeft);
        g.setFont(FontOptions(compact?13.f:14.f));
        g.drawFittedText(hz(band.freqHz)+"   "+shape,pad,compact?24:32,compact?110:137,18,Justification::centredLeft,1);
        g.setColour(t.muted);
        g.drawText("EQ at centre",pad,height-53,134,19,Justification::centredLeft);
        g.setColour(ink);
        g.setFont(FontOptions(compact?16.f:19.f,Font::bold));
        g.drawFittedText(depth,pad,height-33,compact?105:135,23,Justification::centredLeft,1);
    }

    // Independent linear frequency axis. Values include all enabled EQ bands.
    const auto limits=std::minmax_element(detailDb.begin(),detailDb.end());
    const double lo=std::max(-double(displayMaxGain),std::floor(std::min(0.,*limits.first)+.001));
    double hi=std::min(double(displayMaxGain),std::ceil(std::max(0.,*limits.second)-.001));
    hi=std::max(hi,lo+1);
    const float l=width==228?138.f:compact?143.f:184.f, r=float(width-25);
    const float top=shallow?8.f:16.f, bottom=float(height-(shallow?17:28));
    auto yFor=[&](double v){return bottom-(bottom-top)*float((std::clamp(v,lo,hi)-lo)/(hi-lo));};
    auto xFor=[&](int i){return l+(r-l)*i/(detailCount-1);};
    g.setColour(t.muted.withAlpha(.42f));
    for (float y:{top,bottom,yFor(0.)}) g.drawLine(l,y,r,y);
    g.drawLine(xFor(detailIndex),top,xFor(detailIndex),bottom);
    g.setFont(FontOptions(12.5f,Font::bold));
    g.setColour(ink);
    g.drawText(String(roundToInt(hi)),int(l)-33,int(top)-8,29,16,Justification::centredRight);
    g.drawText(String(roundToInt(lo)),int(l)-33,int(bottom)-8,29,16,Justification::centredRight);
    auto label=[&](double f,float x)
    {
        const auto name=f>=1000?String(f/1000.,2)+"k":String(f,1);
        g.drawFittedText(name,int(x)-24,height-(shallow?16:22),48,17,Justification::centred,1);
    };
    label(detailLow,l);
    label(detailHigh,r);
    if (xFor(detailIndex)>l+46 && xFor(detailIndex)<r-46) label(band.freqHz,xFor(detailIndex));
    Path path;
    path.startNewSubPath(l,yFor(detailDb.front()));
    for (int i=1;i<detailCount;++i) path.lineTo(xFor(i),yFor(detailDb[i]));
    g.setColour(t.id==SuzEQLookAndFeel::Classic?t.line:ink);
    g.strokePath(path,PathStrokeType(1.8f,PathStrokeType::curved));
}

//==============================================================================
void EQGraphComponent::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isRightButtonDown()) return;
    hideTools();
    // Use double-click to add a new band (prevents accidental band creation).
}

//==============================================================================
void EQGraphComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    // Double-click on empty graph area → activate the next free band at this position
    const float clickFreq = xToFreq(float(e.x));
    const float clickGain = juce::jlimit(-gainLimitDb, gainLimitDb, yToGain(float(e.y)));

    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        if (bandParams[i].enabled && bandParams[i].enabled->load() < 0.5f)
        {
            BandEditing::begin(apvts);
            setParam(ParamIDs::bandParam(i, ParamIDs::Band::FREQ),    clickFreq);
            setParam(ParamIDs::bandParam(i, ParamIDs::Band::GAIN),    clickGain);
            setParam(ParamIDs::bandParam(i, ParamIDs::Band::ENABLED), 1.0f);
            processor.finishEdit();
            curveNeedsUpdate = true;
            setActiveBand(i);
            break;
        }
    }
}

//==============================================================================
void EQGraphComponent::mouseMove(const juce::MouseEvent& e)
{
    cursorHz = xToFreq(float(e.x));
    cursorDb = yToGain(float(e.y));
    showCursorReadout = true;
    repaint();
}

//==============================================================================
void EQGraphComponent::mouseExit(const juce::MouseEvent& /*e*/)
{
    showCursorReadout = false;
    repaint();
}

//==============================================================================
void EQGraphComponent::drawCursorReadout(juce::Graphics& g)
{
    const float cx = freqToX(cursorHz);
    const float cy = gainToY(cursorDb);
    const float w  = float(getWidth());
    const float h  = float(getHeight());

    // Hairline crosshairs
    g.setColour(SuzEQLookAndFeel::of(*this).axis.withAlpha(.35f));
    g.drawLine(cx, 0.0f, cx, h, 1.0f);
    g.drawLine(0.0f, cy, w, cy, 1.0f);

    // Format readout string
    juce::String freqStr;
    if (cursorHz < 1000.0f)
        freqStr = juce::String(cursorHz, 1) + " Hz";
    else
        freqStr = juce::String(cursorHz / 1000.0f, 2) + " kHz";

    const juce::String gainStr = (cursorDb >= 0.0f ? "+" : "")
                                 + juce::String(cursorDb, 1) + " dB";
    const juce::String readout = freqStr + "  " + gainStr;

    // Tooltip box — keep inside graph bounds
    const int boxW = 114, boxH = 18;
    int bx = int(cx) + 8;
    int by = int(cy) - boxH - 4;
    if (bx + boxW > int(w)) bx = int(cx) - boxW - 8;
    if (by < 2)              by = int(cy) + 6;

    g.setColour(SuzEQLookAndFeel::of(*this).graph);
    g.fillRoundedRectangle(float(bx), float(by), float(boxW), float(boxH), 3.0f);
    g.setColour(SuzEQLookAndFeel::of(*this).axis);
    g.setFont(juce::Font(juce::FontOptions().withHeight(10.5f)));
    g.drawText(readout, bx + 5, by, boxW - 5, boxH, juce::Justification::centredLeft);
}

//==============================================================================
// BandNode callbacks
int EQGraphComponent::bandAt(juce::Point<int> position) const noexcept
{
    // Keep the full existing hit area of an isolated node. In an overlap use
    // the drawn centres, with selection and then drawing order breaking ties.
    int best = -1;
    int distance = 0;
    for (const auto& node : bandNodes)
    {
        if (!node || !node->isVisible() || !node->getBounds().contains(position)) continue;
        const auto delta = node->getBounds().getCentre() - position;
        const int d = delta.x * delta.x + delta.y * delta.y;
        if (best < 0 || d < distance || (d == distance && best != activeBand))
        {
            distance = d;
            best = node->getBandIndex();
        }
    }
    return best;
}

bool EQGraphComponent::gainInRange(float db) const noexcept
{
    // Gain is quantised to 0.01 dB. Ignore float round-off at the endpoints.
    return std::abs(db) <= gainLimitDb + 0.001f;
}

EQGraphComponent::DragStart EQGraphComponent::notifyDragStarted(int i)
{
    if (draggingBandIndex >= 0) notifyDragEnded(draggingBandIndex);
    BandEditing::begin(apvts);
    draggingBandIndex = i;
    beginReference(i,false);
    // Protect both the point the user saw and a newer automated value that
    // may have arrived since the last frame. Frequency remains editable.
    const auto& shown = bandNodes[i]->getParams();
    const auto& current = bandParams[i];
    DragStart start { current.freq->load(), current.gain->load() };
    gainDragAllowed = BandEditing::gain(shown.type) && BandEditing::gain(int(current.type->load()))
                   && gainInRange(shown.gain) && gainInRange(start.gain);
    return start;
}

void EQGraphComponent::notifyDragEnded(int i)
{
    if (i < 0 || draggingBandIndex != i) return;
    if (frequencyGesture) frequencyGesture->endChangeGesture();
    if (gainGesture) gainGesture->endChangeGesture();
    frequencyGesture = gainGesture = nullptr;
    draggingBandIndex = -1;
    clearReference();
    curveNeedsUpdate = true;
    BandEditing::begin(apvts);
}

void EQGraphComponent::bandNodeClicked(int bandIndex)
{
    setActiveBand(bandIndex);
}

void EQGraphComponent::bandNodeDragged(int bandIndex, std::optional<float> newFreq,
                                       std::optional<float> newGain)
{
    const bool live = draggingBandIndex == bandIndex;
    if(live && toolBand>=0)hideTools();
    if (!live) BandEditing::begin(apvts);
    const int type = int(bandParams[bandIndex].type->load());
    // A gesture can arm touch automation even if its value never changes.
    // Open each axis only on the first effective edit and close it on mouse-up.
    auto write = [&](const char* suffix, float value, juce::RangedAudioParameter*& gesture)
    {
        const auto id = ParamIDs::bandParam(bandIndex, suffix);
        if (live && !gesture)
        {
            auto* p = apvts.getParameter(id);
            if (p->getValue() == p->convertTo0to1(value)) return;
            gesture = p;
            gesture->beginChangeGesture();
        }
        BandEditing::write(apvts, id, value, live);
    };
    if (newFreq) write(ParamIDs::Band::FREQ, *newFreq, frequencyGesture);
    if (live && !gainInRange(bandParams[bandIndex].gain->load()))
        gainDragAllowed = false;
    if (newGain && BandEditing::gain(type) && (!live || gainDragAllowed))
        write(ParamIDs::Band::GAIN, *newGain, gainGesture);
    curveNeedsUpdate = true;
    if (!live)
    {
        refreshBandNode(bandIndex); // A reset must clear the old off-scale position immediately.
        processor.finishEdit();
        return;
    }

    // Immediately reposition the node so it tracks the cursor in real time.
    // refreshBandNode() is suppressed during drag (draggingBandIndex guard) to
    // prevent the 60 Hz timer from fighting the mouse — so we must do it here
    // on every drag event instead.
    const auto& current = bandParams[bandIndex];
    const float cx = freqToX(current.freq->load());
    const float cy = nodeY(bandIndex, type, current.gain->load(), current.q->load());
    bandNodes[size_t(bandIndex)]->placeAt(cx,cy);
}

void EQGraphComponent::bandNodeQChanged(int bandIndex, float newQ)
{
    if (BandEditing::cut(int(bandParams[bandIndex].type->load()))) return;
    if (reference.band!=bandIndex || !reference.wheelUntil) beginReference(bandIndex,true);
    if (reference.q) reference.wheelUntil=juce::Time::getMillisecondCounterHiRes()+450;
    BandEditing::begin(apvts);
    setParam(ParamIDs::bandParam(bandIndex, ParamIDs::Band::Q), newQ);
    processor.finishEdit();
    curveNeedsUpdate = true;
}

void EQGraphComponent::bandNodeTypeChanged(int bandIndex, int newType)
{
    BandEditing::begin(apvts);
    setParam(ParamIDs::bandParam(bandIndex, ParamIDs::Band::TYPE), float(newType));
    processor.finishEdit();
    curveNeedsUpdate = true;
}

void EQGraphComponent::bandNodeEnabled(int bandIndex, bool enabled)
{
    BandEditing::begin(apvts);
    setParam(ParamIDs::bandParam(bandIndex, ParamIDs::Band::ENABLED), enabled ? 1.0f : 0.0f);
    processor.finishEdit();
    curveNeedsUpdate = true;
}

//==============================================================================
void EQGraphComponent::setActiveBand(int idx)
{
    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
        if (bandNodes[i]) bandNodes[i]->setActive(i == idx);
    if (reference.band>=0 && reference.band!=idx) clearReference();
    if(toolBand!=idx)hideTools();
    if(laneFor(idx) && primaryLane!=laneFor(idx)) curveNeedsUpdate=true;
    activeBand = idx;
    updateReadout();
    repaint();

    // Notify PluginEditor → BandControlPanel so the bottom strip always
    // reflects whichever node is currently active (node click, graph click, etc.)
    if (onActiveBandChanged)
        onActiveBandChanged(idx);
}

//==============================================================================
bool EQGraphComponent::hideTools()
{
    if(toolBand<0) return false;
    finishSolo(false);
    tools.setVisible(false);
    toolBand=-1;
    repaint();
    return true;
}

void EQGraphComponent::toggleTools(int i)
{
    if(toolBand==i) {hideTools();return;}
    hideTools();
    if(i<0 || i>=24 || !isEnabled() || bandParams[i].enabled->load()<.5f)return;
    toolEpoch=processor.getRestoreEpoch();
    toolBand=i;
    if(activeBand!=i)setActiveBand(i);
    tools.setVisible(true);
    tools.toFront(false);
    positionTools();
    if(getPeer() && isShowing())tools.solo.grabKeyboardFocus();
    repaint();
}

void EQGraphComponent::positionTools()
{
    if(toolBand<0)return;
    if(toolEpoch!=processor.getRestoreEpoch() || bandParams[toolBand].enabled->load()<.5f)
    {hideTools();return;}
    const bool stereo=processor.getTotalNumInputChannels()==2;
    tools.select(stereo?SuzEQ::BandChannels::get(processor.getEQProcessor().channels(),toolBand):0);
    for(auto& btn:tools.lanes)btn.setEnabled(stereo);
    if(soloBand>=0)return;
    const auto anchor=bandNodes[toolBand]->getBounds().getCentre();
    auto area=getLocalBounds().reduced(3).withTrimmedBottom(19);
    if(area.getWidth()<tools.getWidth() || area.getHeight()<tools.getHeight()){hideTools();return;}
    const auto w=tools.getWidth(),h=tools.getHeight();
    const int x=anchor.x-w/2;
    auto best=tools.getBounds();
    int cost=100000;
    // Prefer the free side of the response. Avoid covering any visible disc
    // and reserve the top-left corner for channel and listening status.
    const int sign=anchor.y<getHeight()/2?-1:1;
    for(int dir:{sign,-sign})
        for(int dx:{0,-w/2,w/2})
        {
            auto box=juce::Rectangle<int>(x+dx,anchor.y+(dir<0?-h-24:24),w,h).constrainedWithin(area);
            int score=std::abs(dx)/4+(dir==sign?0:15);
            if(box.intersects(juce::Rectangle<int>(38,2,271,27)))score+=80;
            for(int i=0;i<24;++i)
                if(bandNodes[i]->isVisible() && box.intersects(bandNodes[i]->getBounds()))
                    score+=i==toolBand?10000:100;
            if(score<cost){cost=score;best=box;}
        }
    tools.setBounds(best);
}

void EQGraphComponent::beginSolo()
{
    if(soloBand>=0 || toolBand<0 || !isEnabled() || !processor.canSolo()
       || processor.getRestoreEpoch()!=toolEpoch || bandParams[toolBand].enabled->load()<.5f)return;
    toolEdit=processor.getEditEpoch();
    soloBand=toolBand;
    startHz=sweepHz=bandParams[toolBand].freq->load();
    tools.solo.setToggleState(true,juce::dontSendNotification);
    processor.getEQProcessor().bandSolo().start(soloBand,sweepHz);
    repaint();
}

void EQGraphComponent::finishSolo(bool commit)
{
    if(soloBand<0)return;
    auto& solo=processor.getEQProcessor().bandSolo();
    const int i=soloBand;
    const bool valid=solo.selected()==i && processor.canSolo() && isEnabled()
        && processor.getRestoreEpoch()==toolEpoch && processor.getEditEpoch()==toolEdit
        && bandParams[i].enabled->load()>=.5f && bandParams[i].freq->load()==startHz;
    solo.stop();
    soloBand=-1;
    tools.solo.keyboard=false;
    tools.solo.setToggleState(false,juce::dontSendNotification);
    if(commit && valid && sweepHz!=startHz)bandNodeDragged(i,sweepHz,std::nullopt);
    curveNeedsUpdate=true;
    repaint();
}

void EQGraphComponent::drawChannels(juce::Graphics& g)
{
    const auto& p=SuzEQLookAndFeel::of(*this);
    g.setFont(juce::FontOptions(11.5f,juce::Font::bold));
    if(split)
    {
        for(int i=0;i<24;++i)
        {
            const int lane=laneFor(i);
            if(!lane || !frameEnabled[i])continue;
            const auto pt=bandNodes[i]->getBounds().getCentre();
            for(int offset:{18,-36})
            {
                juce::Rectangle<int> r(pt.x+offset,pt.y-8,18,16);
                if(!getLocalBounds().contains(r) || (tools.isVisible() && tools.getBounds().intersects(r)))continue;
                bool free=true;
                for(int j=0;j<24;++j)
                    if(i!=j && frameEnabled[j] && bandNodes[j]->getBounds().intersects(r)){free=false;break;}
                if(!free || (soloBand>=0 && r.intersects(juce::Rectangle<int>(40,4,255,23))))continue;
                g.setColour(p.graph);g.fillRoundedRectangle(r.toFloat(),3);
                g.setColour(SuzEQ::laneInk(*this,lane));
                g.drawRoundedRectangle(r.toFloat(),3,1);
                g.drawText(lane==1?"M":"S",r,juce::Justification::centred);
                break;
            }
        }
        if(soloBand<0 && editHint.isEmpty() && !reference.slot && reference.band<0)
        {
            for(int i=0;i<2;++i)
            {
                const int lane=i==0?primaryLane:3-primaryLane;
                const int x=43+i*65;
                g.setColour(p.graph.withAlpha(.9f));g.fillRect(x-2,4,64,21);
                g.setColour(SuzEQ::laneInk(*this,lane));
                if(i==0)g.fillRect(x,14,18,2);
                else for(int j=0;j<3;++j)g.fillRect(x+7*j,14,4,2);
                g.drawText(SuzEQ::BandChannels::name(lane),x+22,4,39,21,juce::Justification::centredLeft);
            }
        }
    }
    if(soloBand<0)return;
    const auto lane=laneFor(soloBand);
    const auto colour=lane?SuzEQ::laneInk(*this,lane):p.line;
    g.setColour(colour);
    g.fillRoundedRectangle(40,4,255,23,4);
    g.setColour(p.graph);
    g.drawText("SOLO   /   Band "+juce::String(soloBand+1)+"   /   "+SuzEQ::BandChannels::name(lane)
               +"   /   "+juce::String(sweepHz,0)+" Hz",44,4,247,23,juce::Justification::centred);
}

void EQGraphComponent::setParam(const juce::String& paramID, float value)
{
    BandEditing::write(apvts, paramID, value);
}
