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

    // Rotary knobs: portamento time (Mono only; 0 = off), how much
    // velocity changes the portamento time, how much velocity changes
    // the volume, and the mod-wheel LFO (vibrato) rate.
    setupKnob (portaSlider, "Porta Time", " s");
    setupKnob (portaVelSlider, "Porta Vel", " %");
    setupKnob (velSensSlider, "Vel Vol", " %");
    setupKnob (lfoRateSlider, "LFO Rate", " Hz");

    portaAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "portaTime", portaSlider.slider);
    portaVelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "portaVel", portaVelSlider.slider);
    velSensAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "velSens", velSensSlider.slider);
    lfoRateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "lfoRate", lfoRateSlider.slider);

    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);

    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colours::darkred);
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    panicButton.onClick = [this] { audioProcessor.requestPanic(); };
    addAndMakeVisible (panicButton);

    setSize (720, 380);
}

void TrialSynthAudioProcessorEditor::setupKnob (SliderWithLabel& item, const juce::String& name,
                                                const juce::String& suffix)
{
    item.label.setText (name, juce::dontSendNotification);
    item.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (item.label);

    item.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    item.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    item.slider.setTextValueSuffix (suffix);
    addAndMakeVisible (item.slider);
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
    const int columnWidth = adsrArea.getWidth() / 8;
    for (auto* item : { &attackSlider, &decaySlider, &sustainSlider, &releaseSlider })
    {
        auto column = adsrArea.removeFromLeft (columnWidth);
        item->label.setBounds (column.removeFromTop (22));
        item->slider.setBounds (column.withSizeKeepingCentre (70, column.getHeight()));
    }

    for (auto* item : { &portaSlider, &portaVelSlider, &velSensSlider, &lfoRateSlider })
    {
        auto column = adsrArea.removeFromLeft (columnWidth);
        item->label.setBounds (column.removeFromTop (22));
        item->slider.setBounds (column.withSizeKeepingCentre (86, 110));
    }

    area.removeFromTop (12);
    panicButton.setBounds (area.removeFromTop (36).withSizeKeepingCentre (240, 36));

    versionLabel.setBounds (getLocalBounds().reduced (8).removeFromBottom (18).removeFromRight (70));
}
