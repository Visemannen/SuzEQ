#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/EQProcessor.h"
#include "dsp/ChangeCapture.h"
#include "SnapshotSet.h"
#include "ui/EditorView.h"
#include "params/ParameterLayout.h"

//==============================================================================
// SuzEQAudioProcessor
//
// The main JUCE AudioProcessor. Owns:
//   - AudioProcessorValueTreeState (APVTS) with all 153 parameters
//   - EQProcessor (DSP engine)
//
// Follows JUCE best practices:
//   - processBlock is real-time safe
//   - State saved/loaded via getStateInformation / setStateInformation
//   - Editor created on demand
//==============================================================================

class SuzEQAudioProcessor final : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener
{
public:
    SuzEQAudioProcessor();
    ~SuzEQAudioProcessor() override;

    //==========================================================================
    // AudioProcessor overrides

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi) override
    {
        eqProcessor.bandSolo().clear();
        AudioProcessor::processBlockBypassed(buffer,midi);
    }
    bool canSolo() const noexcept {return prepared && !recording && !isNonRealtime() && !editsProtected();}
    void setPlayHead(juce::AudioPlayHead*) override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    // Main processing — strictly real-time safe
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==========================================================================
    // Editor
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==========================================================================
    // Plugin identity
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi()  const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    //==========================================================================
    // Programs (not used)
    int getNumPrograms() override    { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    //==========================================================================
    // State persistence
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    //==========================================================================
    int editorSkin = 0;
    bool hoverTips = true;
    bool bandDetail = false; // editor preference for this live instance only
    SuzEQ::EditorView editorView; // message thread only, per live instance
    using Snapshots = SuzEQ::SnapshotSet;
    using SnapshotAction = std::function<bool(Snapshots&)>;
    // UI/state methods only. Never access the collection from processBlock.
    Snapshots snapshotView();
    juce::ValueTree inactiveSound(int side,char id)
    {
        // No APVTS capture for a hover. Copy the inactive sound outside the lock.
        auto bank=[this]{ juce::ScopedLock lock(sessionLock); return snapshots.view(); }();
        return side>=0 && side<2 && id==bank.side(side) && id!=bank.active() ? bank.sound(id) : juce::ValueTree{};
    }
    Snapshots::History editHistory(bool list=false)
    {
        juce::ScopedLock lock(sessionLock);
        return snapshots.timeline(list);
    }
    bool setBandChannel(int band,int channel,unsigned epoch);
    void finishEdit();
    bool editSnapshots(const SnapshotAction& action, unsigned expectedEpoch);
    unsigned getRestoreEpoch() const noexcept { return restoreEpoch.load(); }
    unsigned getEditEpoch() const noexcept { return editEpoch.load(); }
    enum class Recovery { none, activeSound, pairs };
    Recovery recoveryKind() const noexcept { return recovery.load(); }
    bool recoveredSnapshots() const noexcept { return recoveryKind()!=Recovery::none; }
    bool editsProtected() const noexcept { return protectedState.load(); }
    bool allowRecoveryEdits(unsigned expectedEpoch);
    bool exactSatTiming() const noexcept { return timedSat.load(); }
    bool setExactSatTiming(bool enabled, unsigned expectedEpoch);

    // Accessors (for editor)
    juce::AudioProcessorValueTreeState& getAPVTS()            noexcept { return apvts; }
    SuzEQ::EQProcessor&                 getEQProcessor()      noexcept { return eqProcessor; }
    SuzEQ::ChangeCapture&               getChangeCapture()    noexcept { return changeCapture; }
    SuzEQ::ExportAlert&                 getExportAlert()      noexcept { return exportAlert; }
    juce::UndoManager&                  getUndoManager()      noexcept { return undoManager; }

    // Snapshot of the factory-default APVTS state, captured at construction
    // before any setStateInformation call. Used by PresetManager for "Flat".
    juce::ValueTree                     getDefaultAPVTSState() const noexcept { return defaultAPVTSState; }

    //==========================================================================
    // Oversampling order: 0=1x, 1=2x, 2=4x, 3=8x, 4=16x.
    // Saved alongside APVTS state (not an APVTS parameter — it's not automatable
    // and it changes plugin latency which needs special host notification).
    // Only the audio callback queries the playhead. Reuse its last report
    // for manual changes without adding work to the audio thread.
    bool oversamplingLocked() const noexcept
    {
        return playing.load() && (hasTransport.load() || isNonRealtime());
    }
    void setOversamplingOrder(int order);
    void setOversampling(int order,bool linear,unsigned expectedEpoch);
    int getOversamplingOrder() const noexcept { return eqProcessor.pendingOrder(); }
    bool usesLinearPhase() const noexcept { return eqProcessor.linearPhase(); }

private:
    // UndoManager must be declared BEFORE apvts so it is constructed first
    juce::UndoManager                  undoManager;
    juce::AudioProcessorValueTreeState apvts;
    SuzEQ::ExportAlert                 exportAlert { int(wrapperType) };
    SuzEQ::EQProcessor                 eqProcessor;

    // Captured immediately after APVTS init, before any setStateInformation call.
    // This is the authoritative "Flat" / factory-reset state.
    juce::ValueTree                    defaultAPVTSState;

    juce::CriticalSection sessionLock;
    juce::MemoryBlock recoverySource, recoveryBaseline;
    void encodeProject(juce::MemoryBlock&);
    Snapshots snapshots { apvts };
    void recall(juce::ValueTree);
    juce::ValueTree currentSound();
    // Keep an unclassified change and the last confirmed sound together.
    // A concurrent edit or recall must win over the audio thread's decision.
    struct Values { float base, pending; };
    static_assert(std::atomic<Values>::is_always_lock_free);
    struct TrackedValue
    {
        juce::RangedAudioParameter* parameter = nullptr;
        std::atomic<Values> values { Values{0,-1} };
        std::atomic<bool> gesture { false };
    };
    std::array<TrackedValue, ParamIDs::NUM_BANDS * 6 + 9> tracked;
    std::atomic<Recovery> recovery { Recovery::none };
    std::atomic<bool> recording {false};
    std::atomic<bool> prepared { false }, pending { false }, playing { false }, protectedState { false };
    std::atomic<bool> hasTransport { false }, activeLocked { false }, edited { false };
    bool recalling = false; // under sessionLock, including synchronous attachment callbacks
    std::atomic<unsigned> editEpoch { 0 };
    void parameterValueChanged(int, float) override;
    void parameterGestureChanged(int, bool) override;
    std::atomic<unsigned> restoreEpoch { 0 };
    std::atomic<bool> duplicateMono { true };
    // Per instance, independent of snapshots, presets and EQ revision.
    std::atomic<bool> timedSat { true };
    void reportOversamplingLatency();
    SuzEQ::ChangeCapture changeCapture;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SuzEQAudioProcessor)
};
