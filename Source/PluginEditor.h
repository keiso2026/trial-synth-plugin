#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
class TrialSynthAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit TrialSynthAudioProcessorEditor (TrialSynthAudioProcessor& processor);
    ~TrialSynthAudioProcessorEditor() override = default;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    TrialSynthAudioProcessor& audioProcessor;

    juce::Label titleLabel;
    juce::Label versionLabel;
    juce::Label oscLabel;
    juce::ComboBox oscBox;

    juce::Label modeLabel;
    juce::ComboBox modeBox;

    struct SliderWithLabel
    {
        juce::Slider slider;
        juce::Label label;
    };

    SliderWithLabel attackSlider, decaySlider, sustainSlider, releaseSlider;
    SliderWithLabel portaSlider, portaVelSlider, velSensSlider, lfoRateSlider;
    juce::TextButton panicButton { "PANIC - All Notes Off" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> oscAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attackAttachment,
        decayAttachment, sustainAttachment, releaseAttachment, portaAttachment,
        portaVelAttachment, velSensAttachment, lfoRateAttachment;

    void setupSlider (SliderWithLabel& item, const juce::String& name);
    void setupKnob (SliderWithLabel& item, const juce::String& name, const juce::String& suffix);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrialSynthAudioProcessorEditor)
};
