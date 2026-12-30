#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// Parameter ID system for SuzEQ
//
// Each of the 24 bands gets 6 parameters with IDs of the form:
//   "b<N>_<suffix>"   where N = 0..23
//
// Example: band 0 frequency = "b0_freq", band 7 type = "b7_type"
//
// Global parameters use plain string IDs.
//==============================================================================

namespace ParamIDs
{
    static constexpr int NUM_BANDS = 24;

    // Per-band parameter suffixes
    namespace Band
    {
        static constexpr const char* FREQ    = "freq";   // 20–20000 Hz (log)
        static constexpr const char* GAIN    = "gain";   // -30 to +30 dB
        static constexpr const char* Q       = "q";      // 0.025–40 (log)
        static constexpr const char* TYPE    = "type";   // AudioParameterChoice
        static constexpr const char* SLOPE   = "slope";  // AudioParameterChoice
        static constexpr const char* ENABLED = "on";     // AudioParameterBool
    }

    // Global parameter IDs
    static constexpr const char* OUTPUT_GAIN    = "out_gain";
    static constexpr const char* ANALYZER_PRE   = "an_pre";
    static constexpr const char* ANALYZER_POST  = "an_post";

    // Returns the full parameter ID string for a band parameter
    // e.g. bandParam(3, Band::FREQ) -> "b3_freq"
    inline juce::String bandParam(int bandIndex, const char* suffix)
    {
        return "b" + juce::String(bandIndex) + "_" + suffix;
    }

    // Returns the parameter group name for a band
    inline juce::String bandGroupID(int bandIndex)
    {
        return "band" + juce::String(bandIndex);
    }

    // Saturation stage parameter IDs
    namespace Saturation
    {
        static constexpr const char* ON    = "sat_on";     // AudioParameterBool  — enable/bypass
        static constexpr const char* DRIVE = "sat_drive";  // AudioParameterFloat — 0–24 dB
        static constexpr const char* MIX   = "sat_mix";    // AudioParameterFloat — 0–1 wet/dry
        static constexpr const char* OUT   = "sat_out";    // AudioParameterFloat — -12 to +6 dB
        static constexpr const char* CHAR  = "sat_char";   // AudioParameterFloat — 0–1 asymmetry
        static constexpr const char* POS   = "sat_pos";    // AudioParameterBool  — false=POST, true=PRE
    }

    // Filter type indices (must match FilterCoefficients::FilterType enum)
    enum FilterTypeIndex : int
    {
        Bell = 0,
        LowCut,
        HighCut,
        LowShelf,
        HighShelf,
        Notch,
        BandPass,
        TiltShelf,
        NumFilterTypes
    };

    // Slope indices — maps index to pole count
    // 0=6dB/oct(1p), 1=12(2p), 2=18(3p), 3=24(4p),
    // 4=36(6p), 5=48(8p), 6=72(12p), 7=96(16p)
    enum SlopeIndex : int
    {
        Slope_6  = 0,
        Slope_12 = 1,
        Slope_18 = 2,
        Slope_24 = 3,
        Slope_36 = 4,
        Slope_48 = 5,
        Slope_72 = 6,
        Slope_96 = 7,
        NumSlopes
    };

    // Convert slope index to number of poles
    inline int slopeToPoles(int slopeIndex)
    {
        static constexpr int poles[] = { 1, 2, 3, 4, 6, 8, 12, 16 };
        return (slopeIndex >= 0 && slopeIndex < NumSlopes) ? poles[slopeIndex] : 2;
    }

} // namespace ParamIDs
