#include "ParameterLayout.h"
#include "ParameterIDs.h"

#include <cmath>

using APVTS  = juce::AudioProcessorValueTreeState;
using Layout = APVTS::ParameterLayout;
using NRange = juce::NormalisableRange<float>;

//==============================================================================
// Filter type names (must match ParamIDs::FilterTypeIndex order)
static const juce::StringArray kFilterTypeNames {
    "Bell", "Low Cut", "High Cut", "Low Shelf",
    "High Shelf", "Notch", "Band Pass", "Tilt Shelf"
};

// Slope display names
static const juce::StringArray kSlopeNames {
    "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct",
    "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct"
};

//==============================================================================
// Logarithmic NormalisableRange helpers
// These give true log-scale mapping for frequency and Q, so host automation
// feels perceptually linear.

static NRange makeLogRange(float lo, float hi)
{
    const float logLo = std::log10(lo);
    const float logHi = std::log10(hi);
    const float logSpan = logHi - logLo;

    return NRange(
        lo, hi,
        // convertFrom0to1: normalised [0,1] -> actual value
        [logLo, logSpan](float /*start*/, float /*end*/, float v) -> float {
            return std::pow(10.0f, logLo + v * logSpan);
        },
        // convertTo0to1: actual -> normalised [0,1]
        [logLo, logSpan](float /*start*/, float /*end*/, float v) -> float {
            return (std::log10(juce::jmax(v, 1e-6f)) - logLo) / logSpan;
        },
        // snapToLegalValue: continuous
        [](float /*start*/, float /*end*/, float v) -> float { return v; }
    );
}

//==============================================================================
// Frequency display string
static juce::String freqToString(float hz, int /*maxLen*/)
{
    if (hz < 1000.0f)
        return juce::String(hz, 1) + " Hz";
    return juce::String(hz / 1000.0f, 2) + " kHz";
}

// Gain display string
static juce::String gainToString(float dB, int /*maxLen*/)
{
    return juce::String(dB, 2) + " dB";
}

// Q display string
static juce::String qToString(float q, int /*maxLen*/)
{
    return juce::String(q, 3);
}

//==============================================================================
Layout createParameterLayout()
{
    Layout layout;

    const NRange freqRange = makeLogRange(20.0f, 20000.0f);
    const NRange qRange    = makeLogRange(0.025f, 40.0f);

    // Default frequencies: logarithmically spread across 24 bands.
    // Formula: 20 * 1000^(i/23) maps band 1 (i=0) to 20 Hz and band 24 (i=23)
    // to 20 kHz with equal log spacing in between.  Band 12 (i=11) lands at
    // ~544 Hz, sitting correctly between band 11 (~403 Hz) and band 13 (~734 Hz).
    auto defaultFreq = [](int i) -> float {
        return 20.0f * std::pow(1000.0f, float(i) / float(ParamIDs::NUM_BANDS - 1));
    };

    for (int i = 0; i < ParamIDs::NUM_BANDS; ++i)
    {
        auto group = std::make_unique<juce::AudioProcessorParameterGroup>(
            ParamIDs::bandGroupID(i),
            "Band " + juce::String(i + 1),
            "|"
        );

        // ── Frequency ────────────────────────────────────────────────────────
        auto freqParam = std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { ParamIDs::bandParam(i, ParamIDs::Band::FREQ), 1 },
            "Band " + juce::String(i + 1) + " Frequency",
            freqRange,
            defaultFreq(i),
            juce::AudioParameterFloatAttributes()
                .withLabel("Hz")
                .withStringFromValueFunction(freqToString)
        );
        group->addChild(std::move(freqParam));

        // ── Gain ─────────────────────────────────────────────────────────────
        auto gainParam = std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { ParamIDs::bandParam(i, ParamIDs::Band::GAIN), 1 },
            "Band " + juce::String(i + 1) + " Gain",
            NRange(-30.0f, 30.0f, 0.01f),
            0.0f,
            juce::AudioParameterFloatAttributes()
                .withLabel("dB")
                .withStringFromValueFunction(gainToString)
        );
        group->addChild(std::move(gainParam));

        // ── Q ────────────────────────────────────────────────────────────────
        auto qParam = std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { ParamIDs::bandParam(i, ParamIDs::Band::Q), 1 },
            "Band " + juce::String(i + 1) + " Q",
            qRange,
            0.707f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction(qToString)
        );
        group->addChild(std::move(qParam));

        // ── Filter type ───────────────────────────────────────────────────────
        auto typeParam = std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { ParamIDs::bandParam(i, ParamIDs::Band::TYPE), 1 },
            "Band " + juce::String(i + 1) + " Type",
            kFilterTypeNames,
            0   // default: Bell
        );
        group->addChild(std::move(typeParam));

        // ── Slope ─────────────────────────────────────────────────────────────
        auto slopeParam = std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { ParamIDs::bandParam(i, ParamIDs::Band::SLOPE), 1 },
            "Band " + juce::String(i + 1) + " Slope",
            kSlopeNames,
            1   // default: 12 dB/oct
        );
        group->addChild(std::move(slopeParam));

        // ── Enabled ───────────────────────────────────────────────────────────
        // Band 12 (index 11) starts enabled — it's the centre band in the
        // numbered selector strip.  All other bands start disabled.
        auto enabledParam = std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { ParamIDs::bandParam(i, ParamIDs::Band::ENABLED), 1 },
            "Band " + juce::String(i + 1) + " On",
            (i == 11)  // band 12 on by default
        );
        group->addChild(std::move(enabledParam));

        layout.add(std::move(group));
    }

    // ── Global parameters ─────────────────────────────────────────────────────

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::OUTPUT_GAIN, 1 },
        "Output Gain",
        NRange(-24.0f, 24.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes()
            .withLabel("dB")
            .withStringFromValueFunction(gainToString)
    ));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::ANALYZER_PRE, 1 },
        "Show Pre-EQ Spectrum",
        true
    ));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::ANALYZER_POST, 1 },
        "Show Post-EQ Spectrum",
        true
    ));

    // ── Saturation parameters ─────────────────────────────────────────────────

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::Saturation::ON, 1 },
        "Saturation On",
        false
    ));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::Saturation::DRIVE, 1 },
        "Saturation Drive",
        NRange(0.0f, 24.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")
    ));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::Saturation::MIX, 1 },
        "Saturation Mix",
        NRange(0.0f, 1.0f, 0.01f),
        1.0f
    ));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::Saturation::OUT, 1 },
        "Saturation Output",
        NRange(-12.0f, 6.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")
    ));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::Saturation::CHAR, 1 },
        "Saturation Character",
        NRange(0.0f, 1.0f, 0.01f),
        0.0f
    ));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::Saturation::POS, 1 },
        "Saturation Pre-EQ",
        false   // false = POST (default), true = PRE
    ));

    return layout;
}
