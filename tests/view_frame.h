#pragma once

// Exercise the actual request/acknowledgement logic with a JUCE editor.
// The separate Win32 host tests the built VST3, this fixture can also drive
// the editor's menu commands without opening a desktop window.
namespace ViewTests
{
using namespace juce;
struct Frame : Component, SuzEQ::ViewFrame
{
    using ViewRect = Rectangle<int>;
    static constexpr int kResultTrue=0;
    struct Owner
    {
        Frame* plugFrame;
        std::optional<ViewRect> lastReportedSize;
        struct Scale { float get() const {return 1.f;} } scaleFactor;
    } owner {this};
    bool resizingChild=false, reject=false, defer=false;
    int calls=0;
    Rectangle<int> lastBounds, requested;
    std::unique_ptr<AudioProcessorEditor> pluginEditor;
    static Rectangle<float> convertFromHostBounds(ViewRect r) {return r.toFloat();}
    static ViewRect convertToHostBounds(Rectangle<float> r) {return r.toNearestInt();}

    #include "ui/VST3View.inc"

    explicit Frame(Processor& p) : pluginEditor(p.createEditor())
    {
        initialiseView();
        setSize(confirmed.pixels.x,confirmed.pixels.y);
        addAndMakeVisible(*pluginEditor);
    }

    int resizeView(Owner*, ViewRect* target)
    {
        ++calls;
        require(isRequestedSize(*target),"pending dimensions did not survive constraint check");
        requested=*target;
        if (reject) return 1;
        if (!defer) acknowledge();
        return kResultTrue;
    }

    void acknowledge() {acceptSize(requested.getWidth(),requested.getHeight());}
};
}
