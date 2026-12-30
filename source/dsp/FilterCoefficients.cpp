#include "FilterCoefficients.h"

#include <juce_core/juce_core.h>
#include <algorithm>
#include <cassert>

// Use JUCE's pi constant for portability (avoids _USE_MATH_DEFINES on MSVC)
static constexpr double kPi = juce::MathConstants<double>::pi;

namespace SuzEQ
{

//==============================================================================
// Pole count table indexed by slopeIndex 0..7
// Slopes: 6, 12, 18, 24, 36, 48, 72, 96 dB/oct
static constexpr int kPoles[8] = { 1, 2, 3, 4, 6, 8, 12, 16 };

int slopeIndexToPoles(int idx) noexcept
{
    idx = std::clamp(idx, 0, 7);
    return kPoles[idx];
}

//==============================================================================
// BiquadCoeffs::magnitudeAt
// Evaluates |H(e^jw)| directly using the DFT of the difference equation.
// H(e^jw) = (b0 + b1*e^{-jw} + b2*e^{-2jw}) / (1 + a1*e^{-jw} + a2*e^{-2jw})
double BiquadCoeffs::magnitudeAt(double w) const noexcept
{
    const double cos1 = std::cos(w);
    const double cos2 = std::cos(2.0 * w);
    const double sin1 = std::sin(w);
    const double sin2 = std::sin(2.0 * w);

    const double re_num = b0 + b1 * cos1 + b2 * cos2;
    const double im_num =    - b1 * sin1 - b2 * sin2;
    const double re_den = 1.0 + a1 * cos1 + a2 * cos2;
    const double im_den =     - a1 * sin1 - a2 * sin2;

    const double num_sq = re_num * re_num + im_num * im_num;
    const double den_sq = re_den * re_den + im_den * im_den;

    return std::sqrt(num_sq / (den_sq + 1e-30));
}

double FirstOrderCoeffs::magnitudeAt(double w) const noexcept
{
    const double cos1 = std::cos(w);
    const double sin1 = std::sin(w);

    const double re_num = b0 + b1 * cos1;
    const double im_num =    - b1 * sin1;
    const double re_den = 1.0 + a1 * cos1;
    const double im_den =     - a1 * sin1;

    const double num_sq = re_num * re_num + im_num * im_num;
    const double den_sq = re_den * re_den + im_den * im_den;

    return std::sqrt(num_sq / (den_sq + 1e-30));
}

//==============================================================================
// Internal helper: safe clamp of frequency to [1, sampleRate/2 - 1]
static double clampFreq(double hz, double sampleRate) noexcept
{
    return std::clamp(hz, 1.0, sampleRate * 0.5 - 1.0);
}

// v1 uses the Q knob as RBJ shelf slope S. For large slopes the radicand
// can reach zero (undamped poles) or turn negative. Bound the damping at
// every smoothed step, keeping the v1 expression outside that narrow region.
// The display, both shelves and both halves of Tilt share this calculation.
static double shelfAlpha(double sinW0, double A, double slope) noexcept
{
    const double dampingSquared = (A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0;
    constexpr double minDampingSquared = 0.04; // equivalent biquad Q <= 5
    return sinW0 / 2.0 * std::sqrt(std::max(minDampingSquared, dampingSquared));
}

//==============================================================================
// computeSingleSectionBiquad
// Computes RBJ Audio EQ Cookbook biquad coefficients.
BiquadCoeffs computeSingleSectionBiquad(const FilterParams& p) noexcept
{
    const double fs  = p.sampleRate;
    const double f0  = clampFreq(p.freqHz, fs);
    const double q   = std::clamp(p.q, 0.001, 100.0);
    const double dB  = std::clamp(p.gainDb, -60.0, 60.0);

    const double w0    = 2.0 * kPi * f0 / fs;
    const double cosW0 = std::cos(w0);
    const double sinW0 = std::sin(w0);

    double b0, b1, b2, a0, a1, a2;

    switch (p.type)
    {
        // ── Bell (Peaking EQ) ─────────────────────────────────────────────
        case FilterType::Bell:
        {
            // A = 10^(dBgain/40)  — amplitude (not power) gain factor
            const double A     = std::pow(10.0, dB / 40.0);
            const double alpha = sinW0 / (2.0 * q);

            b0 = 1.0 + alpha * A;
            b1 = -2.0 * cosW0;
            b2 = 1.0 - alpha * A;
            a0 = 1.0 + alpha / A;
            a1 = -2.0 * cosW0;
            a2 = 1.0 - alpha / A;
            break;
        }

        // ── Low Shelf ─────────────────────────────────────────────────────
        case FilterType::LowShelf:
        {
            const double A     = std::pow(10.0, dB / 40.0);
            const double alpha = shelfAlpha(sinW0, A, q);
            const double sqrtA2 = 2.0 * std::sqrt(A) * alpha;

            b0 =  A * ((A + 1.0) - (A - 1.0) * cosW0 + sqrtA2);
            b1 =  2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
            b2 =  A * ((A + 1.0) - (A - 1.0) * cosW0 - sqrtA2);
            a0 =       (A + 1.0) + (A - 1.0) * cosW0 + sqrtA2;
            a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW0);
            a2 =        (A + 1.0) + (A - 1.0) * cosW0 - sqrtA2;
            break;
        }

        // ── High Shelf ────────────────────────────────────────────────────
        case FilterType::HighShelf:
        {
            const double A     = std::pow(10.0, dB / 40.0);
            const double alpha = shelfAlpha(sinW0, A, q);
            const double sqrtA2 = 2.0 * std::sqrt(A) * alpha;

            b0 =  A * ((A + 1.0) + (A - 1.0) * cosW0 + sqrtA2);
            b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
            b2 =  A * ((A + 1.0) + (A - 1.0) * cosW0 - sqrtA2);
            a0 =       (A + 1.0) - (A - 1.0) * cosW0 + sqrtA2;
            a1 =  2.0 * ((A - 1.0) - (A + 1.0) * cosW0);
            a2 =        (A + 1.0) - (A - 1.0) * cosW0 - sqrtA2;
            break;
        }

        // ── Notch ─────────────────────────────────────────────────────────
        case FilterType::Notch:
        {
            const double alpha = sinW0 / (2.0 * q);

            b0 =  1.0;
            b1 = -2.0 * cosW0;
            b2 =  1.0;
            a0 =  1.0 + alpha;
            a1 = -2.0 * cosW0;
            a2 =  1.0 - alpha;
            break;
        }

        // ── Band Pass (constant skirt gain, peak gain = Q) ────────────────
        case FilterType::BandPass:
        {
            const double alpha = sinW0 / (2.0 * q);

            b0 =  sinW0 / 2.0;
            b1 =  0.0;
            b2 = -sinW0 / 2.0;
            a0 =  1.0 + alpha;
            a1 = -2.0 * cosW0;
            a2 =  1.0 - alpha;
            break;
        }

        // ── LowCut / HighCut: handled by cascade functions, but if called
        //    here use a single two-pole section with the supplied Q.
        case FilterType::HighCut:
        {
            const double alpha = sinW0 / (2.0 * q);

            b0 = (1.0 - cosW0) / 2.0;
            b1 =  1.0 - cosW0;
            b2 = (1.0 - cosW0) / 2.0;
            a0 =  1.0 + alpha;
            a1 = -2.0 * cosW0;
            a2 =  1.0 - alpha;
            break;
        }

        case FilterType::LowCut:
        {
            const double alpha = sinW0 / (2.0 * q);

            b0 = (1.0 + cosW0) / 2.0;
            b1 = -(1.0 + cosW0);
            b2 = (1.0 + cosW0) / 2.0;
            a0 =  1.0 + alpha;
            a1 = -2.0 * cosW0;
            a2 =  1.0 - alpha;
            break;
        }

        // ── TiltShelf: caller should use computeTiltShelf() instead ───────
        default:
            return BiquadCoeffs::identity();
    }

    // Normalise so a0 = 1
    BiquadCoeffs c;
    c.b0 = b0 / a0;
    c.b1 = b1 / a0;
    c.b2 = b2 / a0;
    c.a1 = a1 / a0;
    c.a2 = a2 / a0;
    return c;
}

//==============================================================================
// Butterworth cascade coefficient computation
//
// For an N-pole Butterworth filter, the poles in the s-plane are at:
//   s_k = e^{j*pi*(2k+N+1)/(2N)}   k=0..N-1
// Each conjugate pair gives a biquad section with Q_k:
//   Q_k = -1 / (2 * Re(s_k)) = 1 / (2 * sin((2k+1)*pi/(2N)))
//
// This is then mapped to digital domain via bilinear transform applied
// to a standard 2-pole prototype LPF or HPF.
//==============================================================================
BiquadCoeffs computeCutBiquadSection(const FilterParams& p,
                                     int sectionIndex,
                                     int totalPoles) noexcept
{
    const double fs         = p.sampleRate;
    const double f0         = clampFreq(p.freqHz, fs);
    const double w0         = 2.0 * kPi * f0 / fs;
    const double cosW0      = std::cos(w0);
    const double sinW0      = std::sin(w0);

    // Butterworth Q for section k (0-based), total poles N
    // Q_k = 1 / (2 * sin((2k+1)*pi / (2N)))
    const double k  = static_cast<double>(sectionIndex);
    const double N  = static_cast<double>(totalPoles);
    const double Qk = 1.0 / (2.0 * std::sin((2.0 * k + 1.0) * kPi / (2.0 * N)));

    const double alpha = sinW0 / (2.0 * Qk);

    double b0, b1, b2, a0, a1, a2;

    if (p.type == FilterType::LowCut)
    {
        // High-pass biquad section
        b0 = (1.0 + cosW0) / 2.0;
        b1 = -(1.0 + cosW0);
        b2 = (1.0 + cosW0) / 2.0;
    }
    else
    {
        // Low-pass biquad section
        b0 = (1.0 - cosW0) / 2.0;
        b1 =  1.0 - cosW0;
        b2 = (1.0 - cosW0) / 2.0;
    }

    a0 =  1.0 + alpha;
    a1 = -2.0 * cosW0;
    a2 =  1.0 - alpha;

    BiquadCoeffs c;
    c.b0 = b0 / a0;
    c.b1 = b1 / a0;
    c.b2 = b2 / a0;
    c.a1 = a1 / a0;
    c.a2 = a2 / a0;
    return c;
}

//==============================================================================
// First-order section for odd-pole LowCut/HighCut (e.g. 6, 18 dB/oct)
// This is a simple RC filter:
//   HPF: H(z) = (1 - z^-1) / (1 - a*z^-1)  where a = (1 - tan(w0/2))/(1 + tan(w0/2))
//   LPF: H(z) = (1-a)/2 * (1 + z^-1) / (1 - a*z^-1)
FirstOrderCoeffs computeCutFirstOrder(const FilterParams& p) noexcept
{
    const double fs = p.sampleRate;
    const double f0 = clampFreq(p.freqHz, fs);

    // Bilinear transform of first-order analog prototype
    const double wd  = 2.0 * kPi * f0;
    const double T   = 1.0 / fs;
    const double wa  = (2.0 / T) * std::tan(wd * T / 2.0);  // pre-warped
    const double a1d = (1.0 - wa * T / 2.0) / (1.0 + wa * T / 2.0);

    FirstOrderCoeffs c;

    if (p.type == FilterType::LowCut)
    {
        // First-order HPF
        c.b0 = (1.0 + a1d) / 2.0;   // = (1 + a1d) / 2
        c.b1 = -(1.0 + a1d) / 2.0;
        c.a1 = -a1d;
    }
    else
    {
        // First-order LPF
        c.b0 = (1.0 - a1d) / 2.0;
        c.b1 = (1.0 - a1d) / 2.0;
        c.a1 = -a1d;
    }

    return c;
}

//==============================================================================
// TiltShelf: cascade of low shelf at -gainDb/2 and high shelf at +gainDb/2
std::array<BiquadCoeffs, 2> computeTiltShelf(const FilterParams& p) noexcept
{
    FilterParams loParams = p;
    loParams.type   = FilterType::LowShelf;
    loParams.gainDb = -p.gainDb / 2.0;

    FilterParams hiParams = p;
    hiParams.type   = FilterType::HighShelf;
    hiParams.gainDb = +p.gainDb / 2.0;

    return {
        computeSingleSectionBiquad(loParams),
        computeSingleSectionBiquad(hiParams)
    };
}

} // namespace SuzEQ
