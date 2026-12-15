#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Keep the plug-in's parameter IDs, state and host interface independent of the views.
class AdvancedVSTiAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit AdvancedVSTiAudioProcessorEditor (AdvancedVSTiAudioProcessor&);
    ~AdvancedVSTiAudioProcessorEditor() override;
    void resized() override;

private:
    class Surface;
    std::unique_ptr<Surface> surface;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AdvancedVSTiAudioProcessorEditor)
};
