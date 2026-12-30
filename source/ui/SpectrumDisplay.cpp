#include "SpectrumDisplay.h"
#include <cmath>

//==============================================================================
SpectrumDisplay::SpectrumDisplay()
{
    setInterceptsMouseClicks(false, false);  // transparent to mouse events
}

//==============================================================================
void SpectrumDisplay::setFrequencyRange(float minHz, float maxHz)
{
    mappedCount = 0;
    minFreq = minHz;
    maxFreq = maxHz;
    previousTop = 0;
    flatLastFrame = false;
}

void SpectrumDisplay::setGainRange(float minDb_, float maxDb_)
{
    minDb = minDb_;
    maxDb = maxDb_;
    previousTop = 0;
    flatLastFrame = false;
}

//==============================================================================
void SpectrumDisplay::mapPeaks(int count, float rate)
{
    if (count==mappedCount && rate==mappedRate) return;
    mappedCount=count;
    mappedRate=rate;
    for (int i=0;i<count;++i)
    {
        const float t=float(i)/float(juce::jmax(1,count-1));
        const float hz=minFreq*std::pow(maxFreq/minFreq,t);
        peakBins[size_t(i)]=rate>0 ? int(hz*float(SuzEQ::FFT_SIZE)/rate) : 0;
    }
}

float SpectrumDisplay::magToNorm(float linearMag) const noexcept
{
    if (linearMag <= 0.0f) return 0.0f;
    const float dB = juce::Decibels::gainToDecibels(linearMag, minDb - 6.0f);
    return juce::jlimit(0.0f, 1.0f, (dB - minDb) / (maxDb - minDb));
}

//==============================================================================
// buildSpectrumPath
//
// Samples the spectrum at N log-spaced frequency points (one per display pixel
// column), linearly interpolating between adjacent FFT bins.  The resulting
// points are connected with quadratic Bézier curves through their midpoints,
// producing a smooth, spline-like contour with no straight-line artifacts.
//
// Returns an OPEN path (the top contour only).  The caller closes it to the
// bottom for the filled gradient, and strokes it separately for the line.
//==============================================================================
juce::Path SpectrumDisplay::buildSpectrumPath(
    const std::array<float, SuzEQ::SPECTRUM_SIZE>& binData,
    float sr) const
{
    const float w = float(getWidth());
    const float h = float(getHeight());

    // One sample point per pixel column, capped at 512 for lightweight paths
    const int N = juce::jmin(512, juce::jmax(2, getWidth()));

    std::vector<juce::Point<float>> pts;
    pts.reserve(size_t(N));

    for (int i = 0; i < N; ++i)
    {
        // t is uniform in log-frequency space so px == i*(w/(N-1))
        const float t  = float(i) / float(N - 1);
        const float hz = minFreq * std::pow(maxFreq / minFreq, t);

        // Map frequency → fractional bin index, then lerp between adjacent bins
        const float binF = hz * float(SuzEQ::FFT_SIZE) / sr;
        const int   b0   = int(binF);
        const int   b1   = b0 + 1;

        if (b0 < 0 || b1 >= SuzEQ::SPECTRUM_SIZE)
            continue;

        const float frac = binF - float(b0);
        const float mag  = binData[size_t(b0)] * (1.0f - frac)
                         + binData[size_t(b1)] * frac;

        const float px = t * w;
        const float py = h - magToNorm(mag) * h;
        pts.push_back({ px, py });
    }

    if (pts.size() < 2)
        return {};

    // Smooth quadratic Bézier: for each consecutive pair use their midpoint as
    // the "landing" vertex, keeping each original point as the control point.
    // This guarantees G1 continuity (tangent-continuous) everywhere.
    juce::Path path;
    path.preallocateSpace(5*N+12);
    path.startNewSubPath(pts[0].x, pts[0].y);

    for (size_t i = 0; i + 1 < pts.size(); ++i)
    {
        const float mx = (pts[i].x + pts[i + 1].x) * 0.5f;
        const float my = (pts[i].y + pts[i + 1].y) * 0.5f;
        path.quadraticTo(pts[i].x, pts[i].y, mx, my);
    }
    path.lineTo(pts.back().x, pts.back().y);

    return path;   // open — caller closes for fill
}

//==============================================================================
bool SpectrumDisplay::belowDisplayFloor() const noexcept
{
    // At -110 dB or above every interpolated value below 1e-6
    // maps to the bottom edge. The peak pass also rejects those bins.
    if (minDb < -110.f) return false;
    for (size_t i=0;i<SuzEQ::SPECTRUM_SIZE;++i)
    {
        if (showPreEQ && (bins.preEQ[i]>=1.e-6f || bins.peakPreEQ[i]>=1.e-6f)) return false;
        if (showPostEQ && (bins.postEQ[i]>=1.e-6f || bins.peakPostEQ[i]>=1.e-6f)) return false;
    }
    return true;
}

bool SpectrumDisplay::updateSpectrum(SuzEQ::SpectrumAnalyzer& analyzer,
                                      bool showPre, bool showPost)
{
    const bool changed = showPre != showPreEQ || showPost != showPostEQ;
    if (changed)
    {
        analyzer.clearHistory();
        bins = {};
    }
    showPreEQ  = showPre;
    showPostEQ = showPost;
    const auto rate = analyzer.getSampleRate();
    const bool newRate = rate != sampleRate;
    sampleRate = rate;
    // Always consume the next window and advance the peak/decay clocks.
    if (!analyzer.processFFTOnUIThread(bins, 0.85f, 25) && !changed && !newRate) return false;
    const bool flat = belowDisplayFloor();
    const bool redraw = changed || newRate || !flat || !flatLastFrame;
    flatLastFrame = flat;
    if (redraw)
    {
        // The entire trace lies below its highest bin: interpolation and
        // quadratic Bezier segments are bounded by their control points.
        // Include held peaks, the old trace, the stroke and AA at every zoom.
        float highest=0;
        for (size_t i=0;i<SuzEQ::SPECTRUM_SIZE;++i)
        {
            if (showPre) highest=std::max(highest,std::max(bins.preEQ[i],bins.peakPreEQ[i]));
            if (showPost) highest=std::max(highest,std::max(bins.postEQ[i],bins.peakPostEQ[i]));
        }
        const int h=getHeight();
        const int top=std::max(0,int(float(h)*(1.f-magToNorm(highest)))-6);
        const int dirty=changed || newRate ? 0 : std::min(previousTop,top);
        previousTop=top;
        repaint(0,dirty,getWidth(),h-dirty);
    }
    return redraw;
}

//==============================================================================
void SpectrumDisplay::resized()
{
    previousTop = 0;
    flatLastFrame = false;
    spectrumImage = juce::Image(juce::Image::ARGB,
                                juce::jmax(1, getWidth()),
                                juce::jmax(1, getHeight()), true);
}

//==============================================================================
void SpectrumDisplay::paint(juce::Graphics& g)
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    const float w  = float(getWidth());
    const float h  = float(getHeight());
    const float sr = float(sampleRate);

    mapPeaks(juce::jmin(512,getWidth()),sr);
    g.saveState();
    g.setOpacity(opacity);

    // ── Colour palette ────────────────────────────────────────────────────────
    const auto& skin = SuzEQLookAndFeel::of(*this);
    const auto preColour = skin.pre;
    const auto postColour = skin.post;

    // ── Pre-EQ spectrum ──────────────────────────────────────────────────────
    if (showPreEQ)
    {
        const juce::Path linePath = buildSpectrumPath(bins.preEQ, sr);

        if (!linePath.isEmpty())
        {
            // Filled gradient below the curve
            juce::Path fillPath = linePath;
            fillPath.lineTo(w, h);
            fillPath.lineTo(0.0f, h);
            fillPath.closeSubPath();

            juce::ColourGradient fillGrad(
                preColour.withAlpha(0.28f), 0.0f, 0.0f,
                preColour.withAlpha(0.0f),  0.0f, h, false);
            g.setGradientFill(fillGrad);
            g.fillPath(fillPath);

            // Smooth stroke line (top contour only)
            g.setColour(preColour.withAlpha(0.70f));
            g.strokePath(linePath, juce::PathStrokeType(1.2f,
                         juce::PathStrokeType::curved,
                         juce::PathStrokeType::rounded));

            // Peak hold dots — iterate in log-frequency space to match the curve
            const int N = getWidth()<2 ? 0 : mappedCount;
            g.setColour(preColour.withAlpha(0.55f));
            for (int i = 0; i < N; ++i)
            {
                const float t  = float(i) / float(N - 1);
                const int b = peakBins[size_t(i)];
                if (b < 1 || b >= SuzEQ::SPECTRUM_SIZE - 1) continue;

                const float peak = bins.peakPreEQ[size_t(b)];
                if (peak < 1e-6f) continue;

                const float px = t * w;
                const float py = h - magToNorm(peak) * h;
                g.drawLine(px, py, px + 1.5f, py, 1.0f);
            }
        }
    }

    // ── Post-EQ spectrum ─────────────────────────────────────────────────────
    if (showPostEQ)
    {
        const juce::Path linePath = buildSpectrumPath(bins.postEQ, sr);

        if (!linePath.isEmpty())
        {
            // Filled gradient below the curve
            juce::Path fillPath = linePath;
            fillPath.lineTo(w, h);
            fillPath.lineTo(0.0f, h);
            fillPath.closeSubPath();

            juce::ColourGradient fillGrad(
                postColour.withAlpha(0.35f), 0.0f, 0.0f,
                postColour.withAlpha(0.0f),  0.0f, h, false);
            g.setGradientFill(fillGrad);
            g.fillPath(fillPath);

            // Smooth stroke line (top contour only)
            g.setColour(postColour.withAlpha(0.85f));
            g.strokePath(linePath, juce::PathStrokeType(1.5f,
                         juce::PathStrokeType::curved,
                         juce::PathStrokeType::rounded));

            // Peak hold dots
            const int N = getWidth()<2 ? 0 : mappedCount;
            g.setColour(postColour.withAlpha(0.65f));
            for (int i = 0; i < N; ++i)
            {
                const float t  = float(i) / float(N - 1);
                const int b = peakBins[size_t(i)];
                if (b < 1 || b >= SuzEQ::SPECTRUM_SIZE - 1) continue;

                const float peak = bins.peakPostEQ[size_t(b)];
                if (peak < 1e-6f) continue;

                const float px = t * w;
                const float py = h - magToNorm(peak) * h;
                g.drawLine(px, py, px + 1.5f, py, 1.0f);
            }
        }
    }

    g.restoreState();
}
