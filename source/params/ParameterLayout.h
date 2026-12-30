#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// Factory function that creates the full APVTS ParameterLayout for SuzEQ.
// 24 bands × 6 params + 3 global = 147 parameters total.
//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
