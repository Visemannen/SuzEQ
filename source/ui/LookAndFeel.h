#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

// Each editor owns one look. Child components resolve the palette at paint time.
class SuzEQLookAndFeel : public juce::LookAndFeel_V4
{
public:
    enum Skin { Classic, Tape, Skiffer, Walnut, Folio, Pulse, Count };
    struct Palette
    {
        Skin id;
        const char* name;
        juce::Colour panel, surface, edge, ink, muted, accent, selected;
        juce::Colour graph, axis, line, pre, post;

        juce::Colour grid(float amount) const { return graph.interpolatedWith(axis, amount); }
        juce::Colour band(int index) const;
        juce::Colour readable(juce::Colour preferred, juce::Colour background) const;
        juce::Colour bandButton(int index) const { return id == Tape ? accent : band(index); }
    };

    static const Palette& palette(int index);
    static const Palette& of(const juce::Component&);
    SuzEQLookAndFeel();
    void apply(Skin);
    Skin currentSkin() const { return skin; }
    const Palette& colours() const { return palette(skin); }

    // LookAndFeel_V4 overrides

    // Rotary slider: minimal arc design
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider&) override;

    // Linear slider
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;

    // Text button
    void drawButtonBackground(juce::Graphics&, juce::Button&,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics&, juce::TextButton&,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

    // Combo box
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    void drawComboBox(juce::Graphics&, int width, int height,
                      bool isButtonDown, int buttonX, int buttonY,
                      int buttonW, int buttonH, juce::ComboBox&) override;

    // Label
    juce::Font getLabelFont(juce::Label&) override;

    // Tooltip
    juce::Rectangle<int> getTooltipBounds(const juce::String& tipText,
                                           juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override;
    void drawTooltip(juce::Graphics&, const juce::String& text,
                     int width, int height) override;

private:
    Skin skin = Classic;
    juce::Font defaultFont { juce::FontOptions{} };
};
