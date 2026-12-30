#pragma once
#include "LookAndFeel.h"

namespace SuzEQ
{
// Static previews use only palette colours. They never subscribe to the analyzer.
inline void paintSkin(juce::Graphics& g,juce::Rectangle<int> r,int index)
{
    const auto& p=SuzEQLookAndFeel::palette(index);
    juce::Graphics::ScopedSaveState save(g);
    g.addTransform(juce::AffineTransform::scale(r.getWidth()/180.f,r.getHeight()/96.f)
                   .translated(float(r.getX()),float(r.getY())));
    g.setColour(p.panel);
    g.fillRoundedRectangle(0,0,180,96,3);
    g.setColour(p.graph);
    g.fillRect(2,14,176,62);
    g.setColour(p.grid(.2f));
    for (int i=1;i<9;++i) g.drawVerticalLine(i*20,14,76);
    for (int y:{25,45,65}) g.drawHorizontalLine(y,2,178);
    juce::Path eq;
    eq.startNewSubPath(2,45);
    eq.cubicTo(32,45,35,31,49,31);
    eq.cubicTo(62,31,67,61,79,61);
    eq.cubicTo(89,61,90,45,105,45);
    eq.cubicTo(139,45,127,23,154,37);
    eq.quadraticTo(161,45,178,45);
    g.setColour(p.line);
    g.strokePath(eq,juce::PathStrokeType(1.6f));
    eq.lineTo(178,45);
    eq.closeSubPath();
    g.setColour(p.line.withAlpha(.15f));
    g.fillPath(eq);
    for (int i=0;i<24;++i)
    {
        g.setColour(i==11?p.bandButton(i):p.edge);
        g.fillRect(3+i*6,78,5,5);
    }
    for (int i=0;i<9;++i)
    {
        g.setColour(i==0 || i==7?p.accent:p.edge);
        g.fillRoundedRectangle(3.f+19.5f*i,4,17,6,1);
    }
    for (int i=0;i<4;++i)
    {
        g.setColour(p.accent);
        g.drawEllipse(61.f+i*34,86,7,7,1);
        g.setColour(p.muted);
        g.fillRect(71+i*34,89,13,2);
    }
}

inline void paintFilter(juce::Graphics& g,juce::Rectangle<int> r,int type,int slope,juce::Colour ink)
{
    juce::Path curve;
    for (int i=0;i<=36;++i)
    {
        const float x=i/18.f-1;
        const float bell=std::exp(-10*x*x);
        float y=0;
        switch(type)
        {
            case 0: y=bell-.4f; break;
            case 1: case 2:
                y=.55f-juce::jlimit(0.f,1.35f,((type==1?-x:x)-.1f)*(1.4f+.62f*slope)); break;
            case 3: case 4: y=std::tanh(5*x)*(type==3?-.55f:.55f); break;
            case 5: y=.3f-bell*bell*1.1f; break;
            case 6: y=.6f-1.3f*x*x; break;
            default: y=-x*.55f;
        }
        const float py=r.getCentreY()-y*10;
        if (i==0) curve.startNewSubPath(float(r.getX()),py);
        else curve.lineTo(float(r.getX()+i),py);
    }
    g.setColour(ink);
    g.strokePath(curve,juce::PathStrokeType(1.6f));
}
}
