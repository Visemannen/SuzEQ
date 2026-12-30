#include "LookAndFeel.h"
#include <cmath>

namespace
{
juce::Colour rgb(juce::uint32 hex) { return juce::Colour(0xff000000u | hex); }

juce::Colour buttonAccent(juce::Button& button)
{
    return button.findColour(juce::TextButton::buttonOnColourId);
}
}

const SuzEQLookAndFeel::Palette& SuzEQLookAndFeel::palette(int index)
{
    // Panel, control, border, text, label, active, selected text.
    // Graph, axes, curve, pre and post spectrum.
    static const Palette skins[] = {
        { Classic, "Classic", rgb(0x151621), rgb(0x1c1e2c), rgb(0x696b7c), rgb(0xeceefa), rgb(0xabb0c9), rgb(0x56d5ee), rgb(0x0c1a21),
          rgb(0x0d0e17), rgb(0xb4bad3), rgb(0x3fd3ef), rgb(0xeab363), rgb(0x59a4c9) },
        { Tape, "Tape", rgb(0xe3dfd1), rgb(0xeeeae0), rgb(0x7f7d70), rgb(0x292b26), rgb(0x56574c), rgb(0xb8421c), rgb(0xffffff),
          rgb(0x202c29), rgb(0xc1cdc4), rgb(0xffd299), rgb(0xc7a784), rgb(0x98b7a5) },
        { Skiffer, "Skiffer", rgb(0x30312f), rgb(0x393a37), rgb(0x88877f), rgb(0xf2eee3), rgb(0xc5c4ba), rgb(0xebb785), rgb(0x292420),
          rgb(0x1f201f), rgb(0xc1bdb5), rgb(0xecbc8e), rgb(0xb8967c), rgb(0xaaa99e) },
        { Walnut, "Walnut", rgb(0x403831), rgb(0x51463b), rgb(0xa5947e), rgb(0xfff1d2), rgb(0xe4cfaf), rgb(0xeb9461), rgb(0x271d12),
          rgb(0x261e17), rgb(0xceb690), rgb(0xffc275), rgb(0xb99d83), rgb(0xe6ab6f) },
        { Folio, "Folio", rgb(0xf8f8f5), rgb(0xffffff), rgb(0x848da3), rgb(0x17254a), rgb(0x4e5e7a), rgb(0x2848ce), rgb(0xffffff),
          rgb(0xffffff), rgb(0x506180), rgb(0x2445ce), rgb(0xb67c63), rgb(0x7087b9) },
        { Pulse, "Pulse", rgb(0x14181a), rgb(0x1e2426), rgb(0x697172), rgb(0xecf0f0), rgb(0xadbdbd), rgb(0xb9da98), rgb(0x172218),
          rgb(0x101416), rgb(0xa3b6b8), rgb(0xbad89a), rgb(0xb7b997), rgb(0x77a19c) }
    };
    static_assert(std::size(skins) == Count);
    return skins[index >= 0 && index < Count ? index : Classic];
}

const SuzEQLookAndFeel::Palette& SuzEQLookAndFeel::of(const juce::Component& c)
{
    if (auto* look = dynamic_cast<SuzEQLookAndFeel*>(&c.getLookAndFeel()))
        return look->colours();
    return palette(Classic); // components being constructed or detached
}

juce::Colour SuzEQLookAndFeel::Palette::band(int index) const
{
    static constexpr juce::uint32 classic[] {
        0x72d9f3,0xe29fd5,0x5ad9b0,0xc0a0ff,0xefaf73,0x69bbe8,
        0xf08088,0xb7d578,0xef996e,0x85bcfa,0xfb87ae,0x9cdb76,
        0xd6a0eb,0xe7d987,0x7ad7d5,0xec9375,0x7ddfc0,0xef7699,
        0xc3b4ec,0xf2b781,0x87d9ef,0xe299d8,0xc2df9e,0xf8a0b8
    };
    static constexpr juce::uint32 folio[] {
        0x2353ad,0x803994,0xb24718,0x6246ae,0x155f8e,0xa52d5b,
        0x00725b,0x7740a7,0x8c4d1f,0x086680,0xa23f53,0x2848ce
    };
    if (id == Classic) return rgb(classic[size_t(index) % 24]);
    if (id == Folio)   return rgb(folio[size_t(index) % 12]);
    return line;
}

// Use the original text colour when it is legible on the actual fill.
// Only text changes. A band, selection or warning retains its own colour.
juce::Colour SuzEQLookAndFeel::Palette::readable(juce::Colour preferred, juce::Colour background) const
{
    static const auto linear=[] {
        std::array<double,256> values{};
        for (size_t i=0;i<values.size();++i)
        {
            const double c=double(i)/255.;
            values[i]=c<=.04045 ? c/12.92 : std::pow((c+.055)/1.055,2.4);
        }
        return values;
    }();
    const auto light=[](juce::Colour c) {
        return .05+.2126*linear[c.getRed()]+.7152*linear[c.getGreen()]+.0722*linear[c.getBlue()];
    };
    const double bg=light(background);
    for (auto candidate : {preferred,ink,selected})
    {
        const double fg=light(candidate);
        if (juce::jmax(bg,fg)>=4.5*juce::jmin(bg,fg)) return candidate;
    }
    return bg>.229 ? juce::Colours::black : juce::Colours::white;
}

SuzEQLookAndFeel::SuzEQLookAndFeel() { apply(Classic); }

void SuzEQLookAndFeel::apply(Skin next)
{
    skin = next;
    const auto& p = colours();
    using namespace juce;
    setColour(ResizableWindow::backgroundColourId, p.panel);
    setColour(DocumentWindow::backgroundColourId, p.panel);
    setColour(Slider::textBoxTextColourId, p.ink);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(TextButton::buttonColourId, p.surface);
    setColour(TextButton::buttonOnColourId, p.accent);
    setColour(TextButton::textColourOffId, p.ink);
    setColour(TextButton::textColourOnId, p.selected);
    setColour(ComboBox::backgroundColourId, p.surface);
    setColour(ComboBox::outlineColourId, p.edge);
    setColour(ComboBox::textColourId, p.ink);
    setColour(ComboBox::arrowColourId, p.muted);
    setColour(Label::textColourId, p.ink);
    setColour(Label::textWhenEditingColourId, p.ink);
    setColour(Label::backgroundColourId, Colours::transparentBlack);
    setColour(Label::backgroundWhenEditingColourId, p.surface);
    setColour(TextEditor::backgroundColourId, p.surface);
    setColour(TextEditor::outlineColourId, p.edge);
    setColour(TextEditor::focusedOutlineColourId, p.accent);
    setColour(TextEditor::textColourId, p.ink);
    setColour(TextEditor::highlightColourId, p.accent);
    setColour(TextEditor::highlightedTextColourId, p.selected);
    setColour(CaretComponent::caretColourId, p.ink);
    setColour(PopupMenu::backgroundColourId, p.panel);
    setColour(PopupMenu::textColourId, p.ink);
    setColour(PopupMenu::highlightedBackgroundColourId, p.accent);
    setColour(PopupMenu::highlightedTextColourId, p.selected);
    setColour(TooltipWindow::backgroundColourId, p.surface);
    setColour(TooltipWindow::textColourId, p.ink);
    setColour(TooltipWindow::outlineColourId, p.edge);
}

void SuzEQLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h,
                                         float pos, float start, float end, juce::Slider& slider)
{
    const auto& p = colours();
    const float r = float(juce::jmin(w, h)) * .45f;
    if (r < 4) return;
    const juce::Point<float> c(float(x) + w*.5f, float(y) + h*.5f);
    const auto angle = start + pos * (end - start);
    auto point = [c](float a, float radius) { return c.getPointOnCircumference(radius, a); };
    const auto circle = [c](float radius) { return juce::Rectangle<float>(radius*2, radius*2).withCentre(c); };
    const auto colour = slider.isColourSpecified(juce::Slider::rotarySliderFillColourId)
                      ? slider.findColour(juce::Slider::rotarySliderFillColourId) : p.accent;
    const bool hardware = skin == Walnut || skin == Tape;
    if (hardware)
    {
        for (int i = 0; i <= 24; ++i)
        {
            g.setColour(slider.isEnabled() && float(i)<=pos*24.f ? colour : p.muted);
            const float a = start + (end-start)*float(i)/24.f;
            g.drawLine({point(a, r*.90f), point(a, r)}, i%6 == 0 ? 1.6f : .8f);
        }
    }
    else
    {
        auto arc = [&](float finish, juce::Colour col)
        {
            juce::Path path;
            path.addCentredArc(c.x,c.y,r,r,0,start,finish,true);
            g.setColour(col);
            g.strokePath(path, juce::PathStrokeType(skin == Pulse ? 1.7f : 2.7f));
        };
        arc(end,p.edge);
        arc(angle,colour);
    }
    if (hardware || skin == Skiffer)
    {
        const auto disc = circle(r*.82f);
        g.setColour(juce::Colours::black.withAlpha(.34f));
        g.fillEllipse(disc.translated(0,2));
        g.setGradientFill(juce::ColourGradient(rgb(0x575651),disc.getTopLeft(),
                                               rgb(0x1b1b19),disc.getBottomRight(),false));
        g.fillEllipse(disc);
        if (hardware)
        {
            g.setColour(rgb(0x1d1d1b));
            for (int i = 0; i < 48; ++i)
            {
                const auto a = float(i) * juce::MathConstants<float>::twoPi / 48;
                g.drawLine({point(a,r*.69f), point(a,r*.81f)},1.2f);
            }
        }
    }
    g.setColour(hardware ? rgb(0xffe6bc) : p.ink);
    if (skin == Pulse)
        g.fillEllipse(juce::Rectangle<float>(5,5).withCentre(point(angle, r*.68f)));
    else
        g.drawLine({point(angle,r*.28f),point(angle,r*.78f)},2.3f);
}

void SuzEQLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b,
                                            const juce::Colour&, bool hover, bool down)
{
    const auto& p = colours();
    auto bounds = b.getLocalBounds().toFloat().reduced(.5f);
    const auto radius = skin == Folio ? bounds.getHeight()*.5f : skin == Pulse ? 6.f : 3.5f;
    const auto on = b.getToggleState() && b.getComponentID()!="satControls";
    auto fill = on ? buttonAccent(b) : b.findColour(juce::TextButton::buttonColourId);
    if (down || hover) fill = fill.interpolatedWith(p.ink,down ? .21f : .10f);
    if (!on && (skin == Tape || skin == Walnut))
        g.setGradientFill(juce::ColourGradient(fill.brighter(.10f),bounds.getTopLeft(),
                                              fill.darker(.07f),bounds.getBottomLeft(),false));
    else g.setColour(fill);
    g.fillRoundedRectangle(bounds,radius);
    g.setColour(on ? fill : p.edge);
    g.drawRoundedRectangle(bounds,radius,1.f);
    if (b.hasKeyboardFocus(false))
    {
        g.setColour(on ? p.selected : p.ink);
        g.drawRoundedRectangle(bounds.reduced(1.f),radius,2.f);
    }
}

void SuzEQLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool hover, bool down)
{
    g.setFont(defaultFont.withHeight(13.f).boldened());
    const auto& theme=colours();
    const bool active=b.getToggleState() && b.getComponentID()!="satControls";
    auto fill=active ? buttonAccent(b) : b.findColour(juce::TextButton::buttonColourId);
    if (down || hover) fill=fill.interpolatedWith(theme.ink,down?.21f:.10f);
    if (!active && skin==Tape) fill=fill.darker(.07f);
    if (!active && skin==Walnut) fill=fill.brighter(.10f);
    const auto fg=b.findColour(active ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    g.setColour(theme.readable(fg,fill));
    if (!b.isEnabled()) g.setOpacity(.48f);
    if (b.getComponentID()=="satPower")
    {
        if (!active)
            g.drawText("OFF",b.getLocalBounds(),juce::Justification::centred);
        else
        {
            g.drawText("ON",6,0,24,b.getHeight(),juce::Justification::centred);
            g.setFont(defaultFont.withHeight(11.5f));
            g.drawFittedText(b.getProperties()["blend"].toString(),31,0,b.getWidth()-37,b.getHeight(),
                             juce::Justification::centred,1);
        }
    }
    else if (b.getComponentID().startsWith("filterType"))
        g.drawFittedText(b.getButtonText(),b.getLocalBounds().reduced(4,0),juce::Justification::centred,1);
    else if (b.getComponentID()=="osStatus")
    {
        auto r=b.getLocalBounds().reduced(4,0);
        if (b.getToggleState())
        {
            auto a=r.removeFromLeft(12).getCentre().toFloat();
            g.drawLine(a.x-4,a.y,a.x-1,a.y+4,1.8f);
            g.drawLine(a.x-1,a.y+4,a.x+5,a.y-5,1.8f);
        }
        g.setFont(defaultFont.withHeight(12.f).boldened());
        g.drawFittedText("Oversampling "+b.getButtonText(),r,juce::Justification::centred,1);
    }
    else if (b.getComponentID()=="satControls")
    {
        const auto& p=colours();
        const bool open=b.getToggleState();
        const auto r=b.getLocalBounds().reduced(5,0);
        g.drawFittedText(b.getButtonText(),r.withTrimmedRight(14),juce::Justification::centred,1);
        const float x=float(b.getWidth()-14),y=float(r.getCentreY()),h=open?-2.f:2.f;
        g.setColour(open?p.readable(p.accent,fill):p.muted);
        g.drawLine(x-4,y+h,x,y-h,1.6f);
        g.drawLine(x,y-h,x+4,y+h,1.6f);
    }
    else if (b.getComponentID()=="settings")
    {
        const auto centre=b.getLocalBounds().toFloat().getCentre();
        juce::Path gear;
        for (int i=0;i<32;++i)
        {
            const auto v=centre.getPointOnCircumference(i%4<2 ? 9.f : 7.f,juce::MathConstants<float>::twoPi*i/32.f);
            if (i==0) gear.startNewSubPath(v);
            else gear.lineTo(v);
        }
        gear.closeSubPath();
        gear.addEllipse(centre.x-3.5f,centre.y-3.5f,7.f,7.f);
        gear.setUsingNonZeroWinding(false);
        g.fillPath(gear);
    }
    else if (b.getName()=="Undo" || b.getName()=="Redo")
    {
        const float d=b.getName()=="Undo"?1.f:-1.f;
        const float x=13.f-5*d;
        g.drawLine(x,11,x+4*d,7,1.4f);
        g.drawLine(x,11,x+4*d,15,1.4f);
        juce::Path arrow;
        arrow.startNewSubPath(x,11);
        arrow.lineTo(x+6*d,11);
        arrow.quadraticTo(x+11*d,11,x+11*d,18);
        g.strokePath(arrow,juce::PathStrokeType(1.4f));
        g.drawText(b.getButtonText(),b.getLocalBounds().withTrimmedLeft(19),juce::Justification::centred);
    }
    else if (b.getComponentID()=="slotHistory" || b.getComponentID()=="slot1" || b.getComponentID()=="slot2")
    {
        const auto p=b.getLocalBounds().toFloat().getCentre();
        const float h=b.getToggleState() ? -2.f : 2.f;
        g.drawLine(p.x-4,p.y-h,p.x,p.y+h,1.6f);
        g.drawLine(p.x,p.y+h,p.x+4,p.y-h,1.6f);
    }
    else if (b.getComponentID()=="compare")
    {
        const auto p=b.getLocalBounds().toFloat().getCentre();
        for (float direction : {-1.f,1.f})
        {
            const float x=p.x+direction*8.f;
            g.drawLine(p.x,p.y,x,p.y,1.5f);
            g.drawLine(x-direction*4,p.y-4,x,p.y,1.5f);
            g.drawLine(x-direction*4,p.y+4,x,p.y,1.5f);
        }
    }
    else if (b.getComponentID().startsWith("listen"))
    {
        const auto text=b.getName();
        if (text.startsWith("Snapshot "))
            g.drawFittedText(text,b.getLocalBounds().reduced(3,0),juce::Justification::centred,1);
        else if (text.startsWith("Locked / "))
            g.drawText(b.getButtonText()+"   Locked",b.getLocalBounds().reduced(3,0),juce::Justification::centred,true);
        else g.drawText(text,b.getLocalBounds().reduced(4,0),juce::Justification::centred,true);
    }
    else if (b.getComponentID().length()==1 && b.getComponentID()[0]>='A' && b.getComponentID()[0]<='Z')
        g.drawText(b.getButtonText(),b.getLocalBounds().reduced(5,0),juce::Justification::centred,true);
    else if (b.getComponentID()=="preset")
    {
        // Keep the edit marker visible even when the name needs an ellipsis.
        const auto text=b.getButtonText();
        const bool changed=text.endsWith(" *");
        const auto name=changed ? text.dropLastCharacters(2) : text;
        const int room=b.getWidth()-26-(changed?10:0);
        g.drawText(name,5,0,room,b.getHeight(),juce::Justification::centredLeft);
        if (changed)
        {
            const int width=juce::GlyphArrangement::getStringWidthInt(g.getCurrentFont(),name);
            g.drawText("*",6+juce::jmin(width,room),0,10,b.getHeight(),juce::Justification::centred);
        }
        float x=float(b.getWidth()-14), y=float(b.getHeight())*.5f;
        g.drawLine(x-4,y-2,x,y+2,1.5f);
        g.drawLine(x,y+2,x+4,y-2,1.5f);
    }
    else g.drawFittedText(b.getButtonText(),b.getLocalBounds().reduced(4,0),juce::Justification::centred,1);
}

void SuzEQLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                         int x, int y, int w, int h,
                                         float sliderPos, float /*minPos*/, float /*maxPos*/,
                                         juce::Slider::SliderStyle style,
                                         juce::Slider& slider)
{
    if (style == juce::Slider::LinearHorizontal)
    {
        const float trackY = float(y) + float(h) * 0.5f;
        const float trackH = 2.0f;

        // Track
        g.setColour(colours().edge);
        g.fillRoundedRectangle(float(x), trackY - trackH * 0.5f,
                               float(w), trackH, trackH * 0.5f);

        // Fill
        g.setColour(colours().accent.withAlpha(0.5f));
        g.fillRoundedRectangle(float(x), trackY - trackH * 0.5f,
                               sliderPos - float(x), trackH, trackH * 0.5f);

        // Thumb
        g.setColour(colours().accent);
        g.fillEllipse(sliderPos - 5.0f, trackY - 5.0f, 10.0f, 10.0f);
    }

    juce::ignoreUnused(slider);
}

//==============================================================================
void SuzEQLookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    if (box.getComponentID() == "skin")
        label.setBounds(0, 24, 76, 15);
    else
        juce::LookAndFeel_V4::positionComboBoxText(box, label);
}

void SuzEQLookAndFeel::drawComboBox(juce::Graphics& g, int w, int h,
                                     bool /*isButtonDown*/,
                                     int /*btnX*/, int /*btnY*/,
                                     int /*btnW*/, int /*btnH*/,
                                     juce::ComboBox& box)
{
    if (box.getComponentID() == "skin")
    {
        g.setColour(colours().accent);
        g.setFont(juce::Font(juce::FontOptions(24.f)).boldened()
                      .withExtraKerningFactor(-.055f).withHorizontalScale(1.05f));
        g.drawText("SuzEQ",3,0,80,27,juce::Justification::centredLeft);
        g.drawLine(79,18,83,22,1.5f);
        g.drawLine(83,22,87,18,1.5f);
        if (box.hasKeyboardFocus(true))
            g.drawRoundedRectangle(box.getLocalBounds().toFloat().reduced(1.f),4.f,2.f);
        return;
    }
    auto bounds = juce::Rectangle<float>(0, 0, float(w), float(h));
    g.setColour(colours().surface);
    g.fillRoundedRectangle(bounds, 4.0f);

    const bool focus=box.hasKeyboardFocus(true);
    g.setColour(focus ? colours().accent : colours().edge);
    g.drawRoundedRectangle(bounds.reduced(focus ? 1.f : .5f), 4.0f, focus ? 2.f : 1.f);

    const float x = float(w) - 10.f, y = float(h)*.5f;
    g.setColour(colours().muted.withAlpha(box.isEnabled() ? .9f : .45f));
    g.drawLine(x-3, y-1, x, y+2, 1.2f);
    g.drawLine(x, y+2, x+3, y-1, 1.2f);
}

//==============================================================================
juce::Font SuzEQLookAndFeel::getLabelFont(juce::Label& /*label*/)
{
    return defaultFont.withHeight(13.5f);
}

//==============================================================================
namespace
{
juce::TextLayout tipLayout(const juce::String& text, const juce::Font& font, juce::Colour ink)
{
    juce::AttributedString contents;
    contents.setWordWrap(juce::AttributedString::byWord);
    contents.append(text,font.withHeight(13.5f),ink);
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths(contents,text.length()>180 ? 440.f : 280.f);
    return layout;
}
}

juce::Rectangle<int> SuzEQLookAndFeel::getTooltipBounds(const juce::String& text,
                                                          juce::Point<int> pos,
                                                          juce::Rectangle<int> area)
{
    const auto layout = tipLayout(text,defaultFont,colours().ink);
    const int w = int(std::ceil(layout.getWidth()))+22;
    const int h = int(std::ceil(layout.getHeight()))+14;
    const int x = pos.x+14+w <= area.getRight() ? pos.x+14 : pos.x-14-w;
    const int y = pos.y+22+h <= area.getBottom() ? pos.y+22 : pos.y-12-h;
    return juce::Rectangle<int>(x,y,w,h).constrainedWithin(area.reduced(3));
}

void SuzEQLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int w, int h)
{
    auto bounds = juce::Rectangle<float>(float(w), float(h));
    g.setColour(colours().surface);
    g.fillRoundedRectangle(bounds,5.f);
    g.setColour(colours().muted.withAlpha(.6f));
    g.drawRoundedRectangle(bounds.reduced(.5f),5.f,1.f);
    tipLayout(text,defaultFont,colours().ink).draw(g,bounds.reduced(10.f,6.f));
}
