#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/EQGraphComponent.h"
#include "ui/BandControlPanel.h"
#include "ui/SaturationPanel.h"
#include "PresetManager.h"
#include "ui/SnapshotPanel.h"
#include "ui/HelpOverlay.h"
#include "ui/OutputNotice.h"
#include "ui/RecoveryPrompt.h"
#include "ui/ChangesPanel.h"
#include "ui/MatchPanel.h"
#include "ui/OversamplingPanel.h"
#include "ui/ChoicePanel.h"

//==============================================================================
// SuzEQAudioProcessorEditor
//
// Main plugin window. Assembles:
//   - Header bar (plugin name + global controls)
//   - EQ graph (central, largest area)
//   - Band control panel (bottom strip)
//
// Default size: 940 × 520 px (resizable)
//==============================================================================

namespace SuzEQ { class PresetBrowser; }

class SuzEQAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   public SuzEQ::ViewClient,
                                   private juce::Timer
{
public:
    explicit SuzEQAudioProcessorEditor(SuzEQAudioProcessor& p);
    ~SuzEQAudioProcessorEditor() override;

    //==========================================================================
    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    void setScaleFactor(float) override;
    SuzEQ::EditorView currentView() const override;
    void applyView(SuzEQ::EditorView, float) override;
    bool keyPressed(const juce::KeyPress& key) override;

    //==========================================================================
    friend class HelpOverlay;
    friend struct BrowserChecks;
    friend struct ZoomChecks;
    friend struct ChangesChecks;
    friend struct MatchChecks;
    friend struct FilterChecks;
    friend struct SaturationControlChecks;
    friend struct VisualChecks;

private:
    //==========================================================================
    void timerCallback() override;
    void updateOutputStatus();
    void applySkin();
    void showSaturation(bool open);
    void showChanges(bool open);
    void showMatch(bool open);
    void updateFocusHelp();
    void previewComparison(int side);
    void updateEditHint();
    void hideFocusHelp();
    juce::Component::SafePointer<juce::Component> tipTarget;
    juce::String focusText;
    juce::Rectangle<int> focusBox;
    juce::Point<int> tipMouse;
    juce::Point<int> availableArea() const;
    void showViewMenu();
    void showSkins();
    void showFilterChoices(juce::Component&,int,bool);
    void showSettings();
    void chooseSetting(int);
    void enableTips(bool);
    juce::TextButton settings;
    void chooseView(int, juce::Point<int>);
    float hostScale = 1.f;
    int zoom = 100;
    juce::TextButton zoomButton { "100%" };
    std::optional<SuzEQ::EditorView> beforeFit;
    bool declined = false;


    //==========================================================================
    SuzEQAudioProcessor& audioProcessor;

    // Custom look and feel (owned by editor, applies to all child components)
    SuzEQLookAndFeel laf;
    struct AboutShortcut final : SuzEQ::EditorButton
    {
        AboutShortcut() : EditorButton("About") {}
        void paintButton(juce::Graphics&, bool, bool) override;
    } aboutShortcut;
    SuzEQ::PanelCombo skinMenu;
    juce::TextButton editSat { "Saturation" };

    // ── Layout constants ──────────────────────────────────────────────────────
    static constexpr int HEADER_HEIGHT        = 43;
    static constexpr int COMPARE_HEIGHT       = 30;
    static constexpr int CONTROL_PANEL_HEIGHT = 98;

    // ── Components ────────────────────────────────────────────────────────────
    EQGraphComponent    eqGraph;
    BandControlPanel    controlPanel;

    // ── Header controls ───────────────────────────────────────────────────────
    juce::TextButton    analyzerPreButton  { "Input" };
    juce::TextButton    analyzerPostButton { "Processed" };
    juce::TextButton    changesButton { "Changes" };
    ChangesPanel changes;
    juce::TextButton matchButton { "Match level" };
    MatchPanel match;
    juce::TextButton    freezeButton       { "Freeze" };
    double displayedRate=-1;
    std::array<float,5> satDisplay{-1,-1,-1,-1,-1};
    void updateSatStatus();
    SuzEQ::EditorButton osButton { "1x" };
    int displayedOS=-1;
    OversamplingPanel osPanel { audioProcessor };
    juce::TextButton    gainLimitButton;
    bool                narrowScale      { false };
    SuzEQ::EditorButton aboutButton        { "?" };

    using Slots = SuzEQ::SnapshotSet;
    using Action = SuzEQAudioProcessor::SnapshotAction;
    struct Shortcut : SuzEQ::EditorButton
    {
        std::function<void(int)> move;
        std::function<void(juce::Point<int>,bool)> drag;
        bool dragging=false, cancelled=false;
        void mouseDown(const juce::MouseEvent& e) override
        {
            dragging=cancelled=false;
            juce::TextButton::mouseDown(e);
        }
        void mouseDrag(const juce::MouseEvent& e) override
        {
            juce::TextButton::mouseDrag(e);
            if (e.getDistanceFromDragStart()>5) dragging=true;
            if (dragging && !cancelled) drag(e.getPosition()+getPosition(),false);
        }
        void mouseUp(const juce::MouseEvent& e) override
        {
            if (dragging)
            {
                // A drop or a cancelled drag must never audition the pair.
                setState(buttonNormal);
                dragging=false;
                juce::TextButton::mouseUp(e);
                if (!cancelled) drag(e.getPosition()+getPosition(),true);
                return;
            }
            juce::TextButton::mouseUp(e);
        }
        bool keyPressed(const juce::KeyPress& k) override
        {
            const auto code=k.getKeyCode();
            if (k.getModifiers().getRawFlags()==juce::ModifierKeys::altModifier && (code==juce::KeyPress::leftKey || code==juce::KeyPress::rightKey))
            {
                move(code==juce::KeyPress::leftKey?-1:1);
                return true;
            }
            return SuzEQ::EditorButton::keyPressed(k);
        }
    };
    std::array<Shortcut,3> shortcuts;
    int dragSource=-1, dropTarget=-1;
    void endPinDrag();
    std::array<SuzEQ::EditorButton,2> letters, pick;
    SuzEQ::EditorButton openPairs, savePair;
    struct Grid : juce::Component
    {
        std::array<SuzEQ::EditorButton,26> buttons;
        SuzEQ::EditorButton close{"x"};
        juce::String prompt;
        void paint(juce::Graphics&) override;
        void resized() override;
    } grid;
    int choosing=-1;
    juce::String comparison, pairRename;
    std::array<juce::String,3> pins;
    bool hasPins() const { return std::any_of(pins.begin(),pins.end(),[](auto& pin){return pin.isNotEmpty();}); }
    void showGrid(int);
    void assignSlot(int, char);
    void toggleList(bool pairs);
    void showPairs();
    void pinPair(juce::String);
    void removePair(juce::String);
    void recallPair(juce::String);
    void saveComparison();
    void updatePairLabel();
    SuzEQ::EditorButton addSlot { "+ New snapshot" }, compare, overview { "Snapshots" }, slotMenu { "..." };
    SnapshotPanel snapshots;
    juce::String sourceName;
    char current = 'A';
    unsigned session = 0, edits = 0;
    unsigned namingSession=0;
    char namingSlot=0;
    int slotCount = 2;
    bool locked = false, renaming = false;
    void syncAfterLoad();
    void refreshSlots(bool reveal = true);
    void showSnapshots(bool visible);
    SuzEQ::ChoicePanel choices;
    SuzEQ::EditorButton undoButton{"Undo"},redoButton{"Redo"},historyButton;
    unsigned historyVersion=~0u;
    bool historyProtected=false;
    void refreshHistory();
    void navigate(int,unsigned);
    void chooseSlot(char id);
    bool perform(const Action& action, bool sync = true, bool reveal = true);
    void actions(juce::Component& anchor, bool copyOnly);
    std::unique_ptr<juce::AlertWindow> copyDialog;
    void confirmCopy(char target);
    void resetSlot();
    void showPresets();
    std::unique_ptr<SuzEQ::PresetBrowser> library;
    void closePresets();
    juce::Slider        outputGainSlider;
    juce::Label         outputGainLabel;
    OutputNotice outputNotice;
    RecoveryPrompt recoveryPrompt;
    bool protectEdits();
    unsigned lastWarning=0;
    double showWarningUntil=0;

    std::unique_ptr<HelpOverlay> help;

    // ── Saturation controls ───────────────────────────────────────────────────
    juce::TextButton                 satButton      { "Enable saturation" };
    bool satPanelOpen { false };
    std::unique_ptr<SaturationPanel> satPanel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> satOnAttachment;

    // Reset patch
    SuzEQ::EditorButton initPatchButton { "Reset A" };

    // ── Preset controls ───────────────────────────────────────────────────────
    std::unique_ptr<PresetManager>    presetManager;
    SuzEQ::EditorButton                  presetCombo;
    SuzEQ::EditorButton                  saveButton  { "Save preset" };
    std::unique_ptr<juce::TextEditor> presetNameEditor;  // non-null only while typing a save name

    void updateOSButton(int order);       // syncs osButton label to given order (0-4)
    void updateGainLimitButton();         // syncs gainLimitButton label + propagates limit


    void handleSaveClicked();
    void commitSave();
    void cancelSave();
    void handleDeleteClicked(PresetManager::Revision);

    // APVTS attachments for header controls
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> outputGainAttachment;
    std::unique_ptr<ButtonAttachment> analyzerPreAttachment;
    std::unique_ptr<ButtonAttachment> analyzerPostAttachment;

    std::unique_ptr<juce::TooltipWindow> tips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SuzEQAudioProcessorEditor)
};
