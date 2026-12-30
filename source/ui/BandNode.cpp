#include "BandNode.h"
#include "BandEditing.h"
#include "EQGraphComponent.h"
#include "ParameterIDs.h"
#include <cmath>

//==============================================================================
BandNode::BandNode(int idx, EQGraphComponent* g)
    : bandIndex(idx), graph(g)
{
    setSize(int(NODE_DIAMETER + 20), int(NODE_DIAMETER + 20)); // extra for glow
    setRepaintsOnMouseActivity(true);
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
}

//==============================================================================
void BandNode::setParamsFromAPVTS(const Params& p)
{
    params = p;
    repaint();
}

//==============================================================================
void BandNode::setActive(bool a)
{
    if (active != a)
    {
        active = a;
        repaint();
    }
}

//==============================================================================
juce::Point<float> BandNode::getCentreInGraph() const
{
    // The node's position is set by EQGraphComponent so our centre
    // is at our local centre transformed to graph coordinates
    return getBounds().getCentre().toFloat();
}

//==============================================================================
juce::String BandNode::tooltipText() const
{
    static const char* typeNames[] = {
        "Bell", "Low Cut", "High Cut", "Low Shelf",
        "High Shelf", "Notch", "Band Pass", "Tilt Shelf"
    };
    static const char* slopeNames[] = {
        "6", "12", "18", "24", "36", "48", "72", "96"
    };

    const int typeIdx  = juce::jlimit(0, 7, params.type);
    const int slopeIdx = juce::jlimit(0, 7, params.slope);

    juce::String tip;
    tip << typeNames[typeIdx];

    if (params.type == 1 || params.type == 2)  // LowCut or HighCut
        tip << "  " << slopeNames[slopeIdx] << " dB/oct";

    if (params.freq < 1000.0f)
        tip << "\n" << juce::String(params.freq, 1) << " Hz";
    else
        tip << "\n" << juce::String(params.freq / 1000.0f, 2) << " kHz";

    // Only show gain for gain-affecting types
    if (BandEditing::gain(params.type))
        tip << "  " << juce::String(params.gain, 1) << " dB";

    if (params.type == ParamIDs::BandPass)
        tip << "  Centre gain " << juce::String(BandEditing::nodeGain(params.type, 0, params.q), 2) << " dB";
    if (!BandEditing::cut(params.type))
        tip << "\n" << BandEditing::qLabel(params.type) << " = " << juce::String(params.q, 3);

    if(graph)tip << "\n" << SuzEQ::BandChannels::name(graph->laneFor(bandIndex));
    tip << "   /   Click for Mid, Side and Band Solo.";
    return tip;
}

//==============================================================================
void BandNode::placeAt(float x, float y)
{
    // Keep the entire hit target inside the graph. Taper the last few
    // pixels so nearby bands don't all collapse onto the same handle.
    constexpr int size = int(NODE_DIAMETER + 20);
    auto origin = [](int v, int extent)
    {
        if (v < size) return juce::jmax(0, v / 2);
        if (v > extent-size) return extent-size-juce::jmax(0, (extent-v)/2);
        return v-size/2;
    };
    const bool narrow=params.q>=8 && (params.type==ParamIDs::Bell || params.type==ParamIDs::Notch
                                      || params.type==ParamIDs::BandPass);
    const int left = origin(int(x),graph->getWidth());
    // Keep both the centre and the number inside the original hit target.
    const int top = narrow ? juce::jlimit(0,juce::jmax(0,graph->getHeight()-size),int(y)-size+3)
                           : origin(int(y),graph->getHeight());
    anchor = {x-left,y-top};
    setBounds(left,top,size,size);
}

void BandNode::paint(juce::Graphics& g)
{
    if (!params.enabled) return;

    const auto& theme = SuzEQLookAndFeel::of(*this);
    const int lane=graph?graph->laneFor(bandIndex):0;
    const auto ink = lane ? SuzEQ::laneInk(*this,lane) : theme.band(bandIndex);
    const auto radius = NODE_RADIUS + (active ? 2.f : 0.f);
    auto disc = juce::Rectangle<float>(2*radius, 2*radius).withCentre(getLocalBounds().toFloat().getCentre());
    if (anchor.getDistanceFrom(disc.getCentre()) > radius)
    {
        g.setColour(ink);
        g.drawLine({disc.getCentre(),anchor},1.6f);
        g.fillEllipse(anchor.x-2.5f,anchor.y-2.5f,5.f,5.f);
    }
    g.setColour(active ? ink : theme.graph);
    g.fillEllipse(disc);
    g.setColour(ink);
    g.drawEllipse(disc, 1.6f);
    if (active) g.drawEllipse(disc.expanded(3), 1.f);
    g.setColour(active ? theme.graph : ink);
    g.setFont(juce::Font(juce::FontOptions(12.f).withStyle("Bold")));
    g.drawText(juce::String(bandIndex+1), getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
void BandNode::mouseEnter(const juce::MouseEvent&)
{
    if (graph) graph->repaint();
}

void BandNode::mouseExit(const juce::MouseEvent&)
{
    if (graph) graph->repaint();
}

bool BandNode::hitTest(int x, int y)
{
    return graph && graph->bandAt(getPosition() + juce::Point<int>(x,y)) == bandIndex;
}

void BandNode::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isRightButtonDown())
    {
        if (graph) graph->bandNodeClicked(bandIndex);
        showTypeMenu();
        return;
    }

    dragging = true;
    dragStart        = e.getEventRelativeTo(graph).getPosition();
    lastDelta        = {};

    if (graph)
    {
        // A previous edit or automation may be newer than the last paint.
        const auto start = graph->notifyDragStarted(bandIndex);
        freqAtDragStart = start.freq;
        gainAtDragStart = start.gain;
        graph->bandNodeClicked(bandIndex);
    }
}

//==============================================================================
void BandNode::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragging || !graph) return;

    const juce::Point<int> delta = e.getEventRelativeTo(graph).getPosition() - dragStart;

    // Precision modifier: Shift = fine control (10x slower)
    const float precisionFactor = e.mods.isShiftDown() ? 0.1f : 1.0f;

    // Leave an untouched axis to the host. The graph guards off-scale gain.
    std::optional<float> newFreq, newGain;
    if (delta.x != lastDelta.x)
    {
        const float span = std::log10(20000.0f) - std::log10(20.0f);
        const float logFreq = std::log10(freqAtDragStart)
                            + float(delta.x) * (span / float(graph->getWidth())) * precisionFactor;
        newFreq = delta.x == 0 ? freqAtDragStart
                               : juce::jlimit(20.0f, 20000.0f, std::pow(10.0f, logFreq));
    }
    if (delta.y != lastDelta.y)
    {
        const float limit = graph->getGainLimit();
        const float gain = gainAtDragStart - float(delta.y) * graph->dbPerPixel() * precisionFactor;
        newGain = delta.y == 0 ? gainAtDragStart : juce::jlimit(-limit, limit, gain);
    }
    lastDelta = delta;
    graph->bandNodeDragged(bandIndex, newFreq, newGain);
}

//==============================================================================
void BandNode::mouseUp(const juce::MouseEvent& e)
{
    const bool tap=dragging && !e.mouseWasDraggedSinceMouseDown() && lastDelta.isOrigin()
                   && e.getNumberOfClicks()==1;
    dragging = false;
    // Resume normal timer-driven repositioning
    if (graph)
        graph->notifyDragEnded(bandIndex);
    if(tap && graph) graph->toggleTools(bandIndex);
}

//==============================================================================
void BandNode::mouseDoubleClick(const juce::MouseEvent& /*e*/)
{
    // Double-click resets gain to 0 dB
    if (graph && BandEditing::gain(params.type))
        graph->bandNodeDragged(bandIndex, std::nullopt, 0.0f);
}

//==============================================================================
void BandNode::mouseWheelMove(const juce::MouseEvent& /*e*/,
                               const juce::MouseWheelDetails& wheel)
{
    if (!graph) return;

    graph->bandNodeClicked(bandIndex);
    // Scroll wheel adjusts Q logarithmically
    // Each "notch" (wheelDeltaY = ±1) multiplies Q by ~1.12
    const float factor = std::pow(1.12f, wheel.deltaY * 3.0f);
    const float newQ   = juce::jlimit(0.025f, 40.0f, params.q * factor);

    graph->bandNodeQChanged(bandIndex, newQ);
}

//==============================================================================
void BandNode::showTypeMenu()
{
    if (graph && graph->showTypes) graph->showTypes(*this,bandIndex);
}
