#pragma once
#include <juce_core/juce_core.h>

class MastermindAudioProcessor;

namespace mm
{
juce::StringArray presetNames();
void applyPreset (MastermindAudioProcessor& p, int index);
} // namespace mm
