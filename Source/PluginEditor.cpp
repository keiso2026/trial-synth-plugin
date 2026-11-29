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
    oscBox.addItem ("Triangle", 3);
    oscBox.addItem ("Sawtooth", 4);
    addAndMakeVisible (oscBox);
    oscAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "oscType", oscBox);

    modeLabel.setText ("Voice Mode", juce::dontSendNotification);
    modeLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (modeLabel);

    modeBox.addItem ("Poly", 1);
    modeBox.addItem ("Mono", 2);
    addAndMakeVisible (modeBox);
    modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "voiceMode", modeBox);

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

    // Portamento time: a rotary knob (Mono mode only; 0 = off).
    portaSlider.label.setText ("Porta Time", juce::dontSendNotification);
    portaSlider.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (portaSlider.label);

    portaSlider.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    portaSlider.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    portaSlider.slider.setTextValueSuffix (" s");
    addAndMakeVisible (portaSlider.slider);
    portaAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "portaTime", portaSlider.slider);

    versionLabel.setText ("v1.3.0", juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);

    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colours::darkred);
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    panicButton.onClick = [this] { audioProcessor.requestPanic(); };
    addAndMakeVisible (panicButton);

    setSize (540, 380);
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
    area.removeFromTop (10);

    auto modeRow = area.removeFromTop (28);
    modeLabel.setBounds (modeRow.removeFromLeft (110));
    modeBox.setBounds (modeRow.removeFromLeft (180));
    area.removeFromTop (18);

    auto adsrArea = area.removeFromTop (190);
    const int columnWidth = adsrArea.getWidth() / 5;
    for (auto* item : { &attackSlider, &decaySlider, &sustainSlider, &releaseSlider })
    {
        auto column = adsrArea.removeFromLeft (columnWidth);
        item->label.setBounds (column.removeFromTop (22));
        item->slider.setBounds (column.withSizeKeepingCentre (70, column.getHeight()));
    }

    {
        auto column = adsrArea.removeFromLeft (columnWidth);
        portaSlider.label.setBounds (column.removeFromTop (22));
        portaSlider.slider.setBounds (column.withSizeKeepingCentre (86, 110));
    }

    area.removeFromTop (12);
    panicButton.setBounds (area.removeFromTop (36).withSizeKeepingCentre (240, 36));

    versionLabel.setBounds (getLocalBounds().reduced (8).removeFromBottom (18).removeFromRight (70));
}
