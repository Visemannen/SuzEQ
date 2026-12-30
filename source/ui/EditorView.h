#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace SuzEQ
{
// The editor lays out controls in whole design units. Only the VST3 boundary
// converts the combined scale to a physical window size.
struct EditorView
{
    int width = 940, height = 520, percent = 100;
    static constexpr int minW = 912, minH = 380, maxW = 1600, maxH = 900;
    bool operator==(const EditorView&) const = default;

    float scale(float host) const { return host * float(percent) / 100.f; }
    juce::Point<int> pixels(float host) const
    {
        return { int(std::lround(width * scale(host))), int(std::lround(height * scale(host))) };
    }
    bool fits(juce::Point<int> area, float host) const
    {
        const auto size = pixels(host);
        return size.x <= area.x && size.y <= area.y;
    }

    // Fit is explicit. Spend spare graph space first, then use the largest
    // whole percentage that fits the minimum layout. Never enlarge on Fit.
    EditorView fitted(juce::Point<int> area, float host) const
    {
        if (fits(area,host)) return *this;
        EditorView result { minW, minH, percent };
        while (result.percent > 1 && !result.fits(area, host)) --result.percent;
        const auto factor = result.scale(host);
        result.width = juce::jlimit(minW, width, int(float(area.x) / factor));
        result.height = juce::jlimit(minH, height, int(float(area.y) / factor));
        return result;
    }
};

struct ViewClient
{
    virtual ~ViewClient() = default;
    virtual EditorView currentView() const = 0;
    virtual void applyView(EditorView, float host) = 0;
};

struct ViewFrame
{
    virtual ~ViewFrame() = default;
    virtual bool requestView(EditorView) = 0;
};
}
