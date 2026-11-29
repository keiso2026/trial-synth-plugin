#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
TrialSynthAudioProcessorEditor::TrialSynthAudioProcessorEditor (TrialSynthAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    titleLabel.setText ("TrialSynth - keiso", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (titleLabel);

    oscLabel.setText ("Oscillator", juce::dontSendNotification);
    oscLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (oscLabel);

    oscBox.addItem ("Sine", 1);
    oscBox.addItem ("Square", 2);
    addAndMakeVisible (oscBox);
    oscAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "oscType", oscBox);

    setupSlider (attackSlider, "Attack");
    setupSlider (decaySlider, "Decay");
    setupSlider (sustainSlider, "Sustain");
    setupSlider (releaseSlider, "Release");

    attackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "attack", attackSlider.slider);
    decayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "decay", decaySlider.slider);
    sustainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "sustain", sustainSlider.slider);
    releaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "release", releaseSlider.slider);

    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colours::darkred);
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    panicButton.onClick = [this] { audioProcessor.requestPanic(); };
    addAndMakeVisible (panicButton);

    setSize (460, 340);
}

void TrialSynthAudioProcessorEditor::setupSlider (SliderWithLabel& item, const juce::String& name)
{
    item.slider.setSliderStyle (juce::Slider::LinearVertical);
    item.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    addAndMakeVisible (item.slider);

    item.label.setText (name, juce::dontSendNotification);
    item.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (item.label);
}

//==============================================================================
void TrialSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void TrialSynthAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    titleLabel.setBounds (area.removeFromTop (30));
    area.removeFromTop (10);

    auto oscRow = area.removeFromTop (28);
    oscLabel.setBounds (oscRow.removeFromLeft (110));
    oscBox.setBounds (oscRow.removeFromLeft (180));
    area.removeFromTop (18);

    auto adsrArea = area.removeFromTop (170);
    const int sliderWidth = adsrArea.getWidth() / 4;
    for (auto* item : { &attackSlider, &decaySlider, &sustainSlider, &releaseSlider })
    {
        auto column = adsrArea.removeFromLeft (sliderWidth);
        item->label.setBounds (column.removeFromTop (22));
        item->slider.setBounds (column.withSizeKeepingCentre (70, column.getHeight()));
    }

    area.removeFromTop (12);
    panicButton.setBounds (area.removeFromTop (36).withSizeKeepingCentre (240, 36));
}
