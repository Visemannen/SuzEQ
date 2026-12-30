#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "HelpContent.h"
#include "KeyboardNavigation.h"

class SuzEQAudioProcessorEditor;

// One per open editor. No parameter attachments, host writes or persistent state.
class HelpOverlay final : public juce::Component, private juce::Timer
{
public:
    explicit HelpOverlay(SuzEQAudioProcessorEditor&);
    void open();
    void showArticle(const juce::String&, bool fromShortcut = false);
    void close();
    void refreshContext();
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void lookAndFeelChanged() override;

private:
    friend struct HelpChecks;
    friend struct ZoomChecks;
    using Rect = juce::Rectangle<int>;
    using String = juce::String;
    using Topic = SuzEQHelp::Topic;
    struct Target { String id, topic; Rect box; };
    struct Page final : juce::Component
    {
        std::function<void(juce::Graphics&)> draw;
        void paint(juce::Graphics& g) override { draw(g); }
    };

    enum class Mode { quick, guide, tour, document };
    Mode mode = Mode::quick;
    SuzEQAudioProcessorEditor& editor;
    std::vector<Target> targets;
    int index = 0, step = 0;
    int displayedBand = -1, displayedFilter = -1, displayedSlots = 0;
    bool displayedLock = false;
    bool pinned = false, restoreSat = false, restoreSlots = false, restorePairs = false, restoreChanges = false;
    String active, pending, title, explanation, tip, caption;
    Rect card, mark;
    SuzEQ::EditorButton exitButton { "?" }, dismiss { "x" }, pin { "Pin" }, manual { "User Guide" },
                     show { "Show me" }, quickButton { "Quick Help" }, back { "Back" }, next { "Next" };
    SuzEQ::EditorButton licence { "Read AGPLv3" }, notices { "Third-party notices" };
    struct DiscordLink final : SuzEQ::EditorButton
    {
        DiscordLink();
        void paintButton(juce::Graphics&, bool, bool) override;
        const juce::URL invite { JucePlugin_ManufacturerWebsite };
    } discord;
    juce::TextEditor search, document;
    juce::Image vstMark;
    bool readingNotices = false, returnToAbout = false;
    juce::Slider demo;
    Page contents, article;
    juce::OwnedArray<juce::TextButton> links;
    juce::Viewport sidebar, reader;
    std::vector<String> keywords;
    const Topic& topic() const;
    void collectTargets();
    Target* locate(const String&);
    String at(juce::Point<int>) const;
    void inspect(const String&, bool lock);
    void describe(const Target&);
    void openGuide();
    void openDocument(bool thirdParty);
    void returnFromDocument();
    void drawCredits(juce::Graphics&, int y, bool compact);
    void filter();
    void selectArticle(int, bool scroll);
    void tour(int);
    void restorePanels();
    void layoutGuide();
    void layoutCard();
    void drawArticle(juce::Graphics&);
    void drawDemo(juce::Graphics&);
    void timerCallback() override;
    void focus(juce::Component&);
    void cancel();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HelpOverlay)
};
