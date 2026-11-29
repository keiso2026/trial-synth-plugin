#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
TrialSynthAudioProcessor::TrialSynthAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    synth.addSound (new TrialSynthSound());

    // 16 voices of polyphony.
    for (int i = 0; i < 16; ++i)
        synth.addVoice (new TrialSynthVoice (apvts));
}

juce::AudioProcessorValueTreeState::ParameterLayout TrialSynthAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Oscillator type: 0 = Sine, 1 = Square
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "oscType", 1 }, "Oscillator",
        juce::StringArray { "Sine", "Square" }, 0));

    auto secondsRange = juce::NormalisableRange<float> (0.01f, 5.0f, 0.001f, 0.5f);

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "attack", 1 }, "Attack", secondsRange, 0.05f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "decay", 1 }, "Decay", secondsRange, 0.20f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "sustain", 1 }, "Sustain",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.80f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "release", 1 }, "Release", secondsRange, 0.30f));

    return { params.begin(), params.end() };
}

//==============================================================================
void TrialSynthAudioProcessor::prepareToPlay (double sampleRate, int)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
}

void TrialSynthAudioProcessor::releaseResources() {}

bool TrialSynthAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& output = layouts.getMainOutputChannelSet();
    return output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
}

void TrialSynthAudioProcessor::panicAllNotesOff()
{
    // Immediate stop on all channels, no release tail.
    for (int channel = 1; channel <= 16; ++channel)
        synth.allNotesOff (channel, false);
}

void TrialSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    // Panic: stop everything before rendering this block.
    if (panicRequested.exchange (false))
        panicAllNotesOff();

    // Also treat MIDI All Notes Off (CC 123) / All Sound Off (CC 120) as panic.
    for (const auto metadata : midiMessages)
    {
        const auto message = metadata.getMessage();
        if (message.isController()
            && (message.getControllerNumber() == 120 || message.getControllerNumber() == 123))
        {
            panicAllNotesOff();
        }
    }

    buffer.clear();
    synth.renderNextBlock (buffer, midiMessages, 0, buffer.getNumSamples());
}

//==============================================================================
juce::AudioProcessorEditor* TrialSynthAudioProcessor::createEditor()
{
    return new TrialSynthAudioProcessorEditor (*this);
}

void TrialSynthAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto state = apvts.copyState().createXml())
        copyXmlToBinary (*state, destData);
}

void TrialSynthAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TrialSynthAudioProcessor();
}
