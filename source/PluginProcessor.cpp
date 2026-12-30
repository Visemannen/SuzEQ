#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "HostInput.h"

//==============================================================================
SuzEQAudioProcessor::SuzEQAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input",   juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undoManager, "SuzEQState", createParameterLayout()),
      eqProcessor(apvts)
{
    eqProcessor.outputProtection().attach(exportAlert);
    // Capture factory defaults before any setStateInformation call.
    // PresetManager uses this as the authoritative "Flat" reset state.
    defaultAPVTSState = apvts.copyState().createCopy();
    jassert(getParameters().size() == int(tracked.size()));
    for (auto* p : getParameters())
    {
        auto& t = tracked[size_t(p->getParameterIndex())];
        t.parameter = dynamic_cast<juce::RangedAudioParameter*>(p);
        t.values.store({ t.parameter->convertFrom0to1(p->getValue()), -1 });
        p->addListener(this);
    }
}

SuzEQAudioProcessor::~SuzEQAudioProcessor()
{
    for (auto* p : getParameters()) p->removeListener(this);
}

void SuzEQAudioProcessor::parameterGestureChanged(int index, bool start)
{
    tracked[size_t(index)].gesture.store(start);
}

void SuzEQAudioProcessor::parameterValueChanged(int index, float value)
{
    eqProcessor.matchLevel().invalidate();
    auto& t = tracked[size_t(index)];
    using Input = SuzEQ::HostInput;
    if (Input::current == Input::playback || activeLocked.load() || editsProtected()) return;
    if (Input::current == Input::other && !t.gesture.load() && prepared.load()
        && (hasTransport.load() || isNonRealtime()))
    {
        // Controller updates may precede the queue (and JUCE suppresses
        // identical repeats). Only query the playhead inside processBlock.
        auto old = t.values.load();
        if (t.values.compare_exchange_strong(old, {old.base, value}))
        {
            pending.store(true);
            if (!playing.load()) ++editEpoch;
        }
        return;
    }
    t.values.store({ t.parameter->convertFrom0to1(value), -1 });
    if (t.gesture.load()) edited = true;
    ++editEpoch;
}

juce::ValueTree SuzEQAudioProcessor::currentSound()
{
    auto state = apvts.copyState();
    for (auto child : state)
        if (auto* p = apvts.getParameter(child["id"].toString()))
        {
            const auto v = tracked[size_t(p->getParameterIndex())].values.load();
            // Stopped VST3 controllers can edit and save without any process
            // call. Keep this provisional until the next transport report.
            const bool controller = wrapperType == wrapperType_VST3 && !playing.load()
                                 && !isNonRealtime() && v.pending >= 0;
            const float saved = controller ? p->convertFrom0to1(v.pending) : v.base;
            if (float(child["value"]) != saved) child.setProperty("value", saved, nullptr);
        }
    return state;
}

SuzEQAudioProcessor::Snapshots SuzEQAudioProcessor::snapshotView()
{
    juce::ScopedLock lock(sessionLock);
    auto view = snapshots.view();
    if (!editsProtected() && !view.locked(view.active())) view.capture(currentSound(), false);
    return view;
}

void SuzEQAudioProcessor::recall(juce::ValueTree sound)
{
    juce::ScopedValueSetter<bool> guard(recalling,true);
    edited = false;
    eqProcessor.beginRecall();
    apvts.replaceState(sound);
    for (auto child : sound)
        if (auto* p = apvts.getParameter(child["id"].toString()))
        {
            auto& t = tracked[size_t(p->getParameterIndex())];
            t.values.store({ float(child["value"]), -1 });
        }
    eqProcessor.endRecall();
}

bool SuzEQAudioProcessor::setBandChannel(int band,int channel,unsigned epoch)
{
    using Map=SuzEQ::BandChannels;
    if(band<0 || band>=24 || channel<0 || channel>2 || getTotalNumInputChannels()!=2) return false;
    {
        juce::ScopedLock lock(sessionLock);
        if(epoch!=getRestoreEpoch() || recalling || editsProtected() || snapshots.locked(snapshots.active())
           || std::any_of(tracked.begin(),tracked.end(),[](auto& t){return t.gesture.load();})) return false;
        const auto next=Map::set(eqProcessor.channels(),band,channel);
        if(next==eqProcessor.channels()) return true;
        finishEdit();
        // Keep live automation intact. No APVTS replacement for a routing edit.
        Map::write(apvts.state,next);
        eqProcessor.setChannels(next);
        snapshots.capture(currentSound(),true);
        ++editEpoch;
    }
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

// Only called from the editor. APVTS also flushes automation to its undo
// list, so group confirmed gestures in the snapshot history instead.
void SuzEQAudioProcessor::finishEdit()
{
    juce::ScopedLock lock(sessionLock);
    // A JUCE button attachment also invokes onClick when the host changes
    // the toggle. That callback must not commit a partially completed drag.
    if (std::any_of(tracked.begin(), tracked.end(),
                    [](const auto& t) { return t.gesture.load(); })) return;
    if (!recalling && !editsProtected() && !snapshots.locked(snapshots.active()))
        snapshots.capture(currentSound(), edited.exchange(false));
}

bool SuzEQAudioProcessor::editSnapshots(const SnapshotAction& action, unsigned expectedEpoch)
{
    bool changedSound=false;
    {
        juce::ScopedLock lock(sessionLock);
        if (editsProtected() || expectedEpoch != getRestoreEpoch()) return false;
        if (recalling || std::any_of(tracked.begin(),tracked.end(),
            [](const auto& t){ return t.gesture.load(); })) return false;
        const auto old = snapshots.active();
        const bool wasLocked = snapshots.locked(old);
        if (!wasLocked && !snapshots.capture(currentSound(), edited.exchange(false))) return false;
        auto before = snapshots.sound(old);
        if (!action(snapshots)) return false;
        auto after = snapshots.sound(snapshots.active());
        activeLocked = snapshots.locked(snapshots.active());
        if (old != snapshots.active() || !before.isEquivalentTo(after)
            || (wasLocked && !activeLocked && !playing.load()))
        {
            juce::ScopedValueSetter<const void*> scope(SuzEQ::snapshotRecall,static_cast<AudioProcessor*>(this));
            recall(after);
            changedSound=true;
        }
        else
            undoManager.clearUndoHistory();
        ++editEpoch;
    }
    // Publish the completed bank only after releasing the session lock.
    juce::ScopedValueSetter<const void*> scope(SuzEQ::snapshotRecall,
        changedSound ? static_cast<AudioProcessor*>(this) : nullptr);
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

//==============================================================================
void SuzEQAudioProcessor::setPlayHead(juce::AudioPlayHead* head)
{
    AudioProcessor::setPlayHead(head);
    hasTransport = head != nullptr;
}

void SuzEQAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ScopedNoDenormals noDenormals;
    eqProcessor.prepare(sampleRate, samplesPerBlock);
    reportOversamplingLatency();
    changeCapture.invalidate();
    recording=false;
    prepared = true;
}

//==============================================================================
void SuzEQAudioProcessor::releaseResources()
{
    eqProcessor.matchLevel().invalidate();
    changeCapture.invalidate();
    prepared = false;
    playing = false;
    eqProcessor.reset();
}

//==============================================================================
bool SuzEQAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    // Require stereo in and out, or mono in / stereo out (standard plugin behaviour)
    const auto& outSet = layouts.getMainOutputChannelSet();
    const auto& inSet  = layouts.getMainInputChannelSet();

    if (outSet != juce::AudioChannelSet::stereo() &&
        outSet != juce::AudioChannelSet::mono())
        return false;

    if (inSet != outSet && inSet != juce::AudioChannelSet::mono())
        return false;

    return true;
}

//==============================================================================
// Keep capture bookkeeping and its stack space out of ordinary audio blocks.
#if JUCE_MSVC
__declspec(noinline)
#endif
static void measureBlock(SuzEQ::ChangeCapture& capture, SuzEQ::EQProcessor& eq,
                         juce::AudioBuffer<float>& buffer, bool offline, const SuzEQ::SatQueue* sat, bool stopped)
{
    const bool writing=capture.beginBlock(buffer,offline,eq.getSpectrumAnalyzer().getSampleRate());
    eq.process(buffer,offline,sat,stopped);
    if (writing)
        capture.endBlock(buffer,eq.getCurrentOversamplingFactor(),eq.outputProtection().status().muted());
}

void SuzEQAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& /*midi*/)
{
    juce::ScopedNoDenormals noDenormals;

    auto* head = getPlayHead();
    const auto position = head ? head->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();
    const bool running = isNonRealtime() || (position && (position->getIsPlaying() || position->getIsRecording()));
    playing.store(running);
    const bool record=position && position->getIsRecording();
    recording.store(record,std::memory_order_relaxed);
    if((record || isNonRealtime() || changeCapture.requested()) && eqProcessor.bandSolo().running())
        eqProcessor.bandSolo().clear();
    if (pending.exchange(false))
        for (auto& t : tracked)
        {
            auto v = t.values.load();
            if (v.pending < 0) continue;
            const float base = running ? v.base : t.parameter->convertFrom0to1(v.pending);
            if (t.values.compare_exchange_strong(v, {base, -1}) && !running) ++editEpoch;
        }

    eqProcessor.setMonoInput(getTotalNumInputChannels()==1);
    if (getTotalNumInputChannels() == 1 && getTotalNumOutputChannels() == 2
        && buffer.getNumChannels() >= 2 && buffer.getNumSamples() > 0)
    {
        // Old DAW sessions may rely on the silent right output in v1.
        if (duplicateMono.load(std::memory_order_relaxed))
            buffer.copyFrom(1, 0, buffer, 0, 0, buffer.getNumSamples());
        else
            buffer.clear(1, 0, buffer.getNumSamples());
    }

    const auto* sat = running && timedSat.load() ? SuzEQ::SatQueue::active : nullptr;
    const bool stopped=position.hasValue() && !running;
    if (changeCapture.requested()) [[unlikely]]
        return measureBlock(changeCapture,eqProcessor,buffer,isNonRealtime(),sat,stopped);
    eqProcessor.process(buffer,isNonRealtime(),sat,stopped);
}

//==============================================================================
juce::AudioProcessorEditor* SuzEQAudioProcessor::createEditor()
{
    return new SuzEQAudioProcessorEditor(*this);
}

//==============================================================================
void SuzEQAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::ScopedLock lock(sessionLock);
    if (editsProtected()) { destData=recoverySource; return; }
    encodeProject(destData);
    // Permission alone isn't an edit. Undo back to the baseline also preserves the source.
    if (recoveredSnapshots() && destData==recoveryBaseline) destData=recoverySource;
}

bool SuzEQAudioProcessor::allowRecoveryEdits(unsigned expectedEpoch)
{
    juce::ScopedLock lock(sessionLock);
    if (!editsProtected() || expectedEpoch!=getRestoreEpoch()) return false;
    // Never capture controller movements from the protected interval.
    if (!playing.load()) recall(snapshots.sound(snapshots.active()));
    protectedState=false;
    ++editEpoch;
    return true;
}

bool SuzEQAudioProcessor::setExactSatTiming(bool enabled, unsigned expectedEpoch)
{
    {
        juce::ScopedLock lock(sessionLock);
        if (editsProtected() || getRestoreEpoch()!=expectedEpoch || timedSat.load()==enabled)
            return false;
        timedSat.store(enabled);
        ++editEpoch;
    }
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

void SuzEQAudioProcessor::encodeProject(juce::MemoryBlock& destData)
{
    auto state = snapshotView().project();
    state.setProperty("oversamplingOrder", getOversamplingOrder(), nullptr);
    if (usesLinearPhase()) state.setProperty("linearOversampling",1,nullptr);
    state.setProperty("duplicateMono", duplicateMono.load(), nullptr);
    if (timedSat.load()) state.setProperty("satTiming",1,nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void SuzEQAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml || !xml->hasTagName("SuzEQState")) return;
    auto tree = juce::ValueTree::fromXml(*xml);
    const auto os = tree.getProperty("oversamplingOrder",0).toString();
    const auto mono = tree.getProperty("duplicateMono",0).toString();
    const bool linear=tree.hasProperty("linearOversampling");
    if (linear && tree["linearOversampling"].toString()!="1") return;
    const bool timed = tree.hasProperty("satTiming");
    if (timed && tree["satTiming"].toString()!="1") return;
    if (os.length()!=1 || !os.containsOnly("01234") || (mono!="0" && mono!="1")) return;
    const int order = os.getIntValue();
    {
        juce::ScopedLock lock(sessionLock);
        bool fallback = false;
        const bool rootOnly = !snapshots.restore(tree,&fallback);
        if (rootOnly)
        {
            // Recover only a fully valid root. Never apply part of a damaged list.
            auto list = tree.getChildWithName("Snapshots");
            if (!list.isValid()) return;
            tree.removeChild(list, nullptr);
            if (!snapshots.restore(tree)) return;
            fallback = true;
        }
        recovery = rootOnly ? Recovery::activeSound : fallback ? Recovery::pairs : Recovery::none;
        protectedState = fallback;
        activeLocked = snapshots.locked(snapshots.active());
        duplicateMono.store(mono=="1");
        timedSat.store(timed);
        eqProcessor.setPendingOversamplingOrder(order,linear);
        recall(snapshots.sound(snapshots.active()));
        recoverySource.reset();
        recoveryBaseline.reset();
        if (fallback)
        {
            // Preserve even unknown extension data, comments and formatting.
            // JUCE removes the wrapper's private trailer before this callback.
            recoverySource=juce::MemoryBlock(data,size_t(sizeInBytes));
            encodeProject(recoveryBaseline);
        }
        changeCapture.invalidate();
        ++restoreEpoch;
    }
    reportOversamplingLatency();
    updateHostDisplay(ChangeDetails().withLatencyChanged(true));
}

//==============================================================================
void SuzEQAudioProcessor::reportOversamplingLatency()
{
    setLatencySamples(eqProcessor.pendingLatency());
}

void SuzEQAudioProcessor::setOversamplingOrder(int order)
{
    setOversampling(order,usesLinearPhase(),getRestoreEpoch());
}

void SuzEQAudioProcessor::setOversampling(int order,bool linear,unsigned expectedEpoch)
{
    order=juce::jlimit(0,4,order);
    {
        juce::ScopedLock lock(sessionLock);
        if (editsProtected() || getRestoreEpoch()!=expectedEpoch) return;
        // The host can realign parallel tracks only after notification.
        // Never start a fresh filter mid-song or queue a change for later.
        // Project recall uses its own path and must always restore the route.
        if (oversamplingLocked()) return;
        const int prior=getOversamplingOrder();
        if (prior==order && linear==usesLinearPhase()) return;
        if (prior!=order || order!=0)
        {
            changeCapture.invalidate();
            eqProcessor.matchLevel().invalidate();
        }
        eqProcessor.setPendingOversamplingOrder(order,linear);
    }
    const int previous=getLatencySamples();
    reportOversamplingLatency();
    updateHostDisplay(ChangeDetails().withLatencyChanged(previous!=getLatencySamples())
                                    .withNonParameterStateChanged(true));
}

//==============================================================================
// Plugin entry point (required by JUCE)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SuzEQAudioProcessor();
}
