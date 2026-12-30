#pragma once

#include <cmath>
#include <array>

//==============================================================================
// FilterCoefficients.h
//
// Pure-math, stateless filter coefficient computation.
// All calculations are in double precision.
//
// Formulas: RBJ Audio EQ Cookbook (Robert Bristow-Johnson) for Bell/Shelf/Notch/BPF
//           Butterworth cascade for LowCut / HighCut
//           Tilt Shelf as cascaded shelves
//==============================================================================

namespace SuzEQ
{

//==============================================================================
enum class FilterType : int
{
    Bell = 0,
    LowCut,
    HighCut,
    LowShelf,
    HighShelf,
    Notch,
    BandPass,
    TiltShelf
};

//==============================================================================
// Biquad coefficients for Direct Form II Transposed implementation.
// H(z) = (b0 + b1*z^-1 + b2*z^-2) / (1 + a1*z^-1 + a2*z^-2)
// Note: a0 is always normalised to 1; a1,a2 here include the sign convention
//       used in DF2-T: y[n] = b0*x[n] + s1; s1 = b1*x[n] - a1*y[n] + s2; etc.
//==============================================================================
struct BiquadCoeffs
{
    double b0 { 1.0 };
    double b1 { 0.0 };
    double b2 { 0.0 };
    double a1 { 0.0 };  // coefficient on y[n-1] with POSITIVE sign as stored
    double a2 { 0.0 };  // coefficient on y[n-2]

    // Identity / pass-through coefficients
    static BiquadCoeffs identity()
    {
        return { 1.0, 0.0, 0.0, 0.0, 0.0 };
    }

    // Compute linear magnitude response |H(e^jw)| at normalised angular
    // frequency w in [0, pi].  Used by the UI for EQ curve rendering.
    // NOT called on the audio thread.
    double magnitudeAt(double w) const noexcept;
};

//==============================================================================
// First-order IIR coefficients (for 6 dB/oct / 18 dB/oct etc. filters
// that have an odd pole count and need a first-order section alongside biquads).
//
// Transfer function: H(z) = (b0 + b1*z^-1) / (1 + a1*z^-1)
//==============================================================================
struct FirstOrderCoeffs
{
    double b0 { 1.0 };
    double b1 { 0.0 };
    double a1 { 0.0 };

    static FirstOrderCoeffs identity()
    {
        return { 1.0, 0.0, 0.0 };
    }

    double magnitudeAt(double w) const noexcept;
};

//==============================================================================
// Input parameters for coefficient computation
//==============================================================================
struct FilterParams
{
    double     sampleRate { 44100.0 };
    FilterType type       { FilterType::Bell };
    double     freqHz     { 1000.0 };   // Centre / corner frequency, Hz
    double     gainDb     { 0.0 };      // Peaking / shelf gain, dB
    double     q          { 0.707 };    // Q factor
    bool       legacyCuts { false };   // Saved v1 sessions retain the old odd-order cascade
    int        slopeIndex { 1 };        // 0..7, only used for LowCut/HighCut
    bool exactFlat { false };
};

//==============================================================================
// Maximum cascade depth (96 dB/oct = 16 poles = 8 biquads)
static constexpr int MAX_BIQUAD_SECTIONS = 8;

//==============================================================================
// Returns number of second-order (biquad) sections needed for the slope.
// The total pole count is: slopeIndexToPoles(idx).
// Pole count / 2 rounded down = number of biquad sections.
// Remainder 1 = needs an additional first-order section.
int  slopeIndexToPoles(int slopeIndex) noexcept;

//==============================================================================
// Compute a single biquad section for Bell, LowShelf, HighShelf, Notch, BandPass.
// (These are single-section filters regardless of slope.)
BiquadCoeffs computeSingleSectionBiquad(const FilterParams& p) noexcept;

// Compute the k-th biquad section (0-based) for a Butterworth LowCut or HighCut.
// totalPoles includes any first-order section for the Butterworth Q calculation.
// All sections share the same corner frequency but have different Q values
// derived from the Butterworth pole positions.
BiquadCoeffs computeCutBiquadSection(const FilterParams& p,
                                     int sectionIndex,
                                     int totalPoles) noexcept;

// Compute the first-order section for odd-pole LowCut/HighCut.
FirstOrderCoeffs computeCutFirstOrder(const FilterParams& p) noexcept;

// Compute TiltShelf as two cascaded shelves:
//   LowShelf  at freqHz with gain = -gainDb/2
//   HighShelf at freqHz with gain = +gainDb/2
// Returns two BiquadCoeffs (index 0 = lowshelf, index 1 = highshelf).
std::array<BiquadCoeffs, 2> computeTiltShelf(const FilterParams& p) noexcept;

} // namespace SuzEQ
