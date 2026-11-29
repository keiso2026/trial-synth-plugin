#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
TrialSynthAudioProcessor::TrialSynthAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    synth.addSound (new TrialSynthSound());

    // 16 voices of polyphony (Poly mode).
    for (int i = 0; i < 16; ++i)
        synth.addVoice (new TrialSynthVoice (apvts, &voiceSharedState));
}

juce::AudioProcessorValueTreeState::ParameterLayout TrialSynthAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Oscillator type: 0 = Sine, 1 = Square, 2 = Triangle, 3 = Sawtooth
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "oscType", 1 }, "Oscillator",
        juce::StringArray { "Sine", "Square", "Triangle", "Sawtooth" }, 0));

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

    // Voice mode: 0 = Poly (16 voices), 1 = Mono (single voice, legato)
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "voiceMode", 1 }, "Voice Mode",
        juce::StringArray { "Poly", "Mono" }, 0));

    // Portamento time (Mono mode only): 0 = off, otherwise the time taken
    // to glide to the next note during legato playing.
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "portaTime", 1 }, "Portamento Time",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f, 0.5f), 0.0f));

    return { params.begin(), params.end() };
}

SimpleADSR::Parameters TrialSynthAudioProcessor::getEnvelopeParameters() const
{
    SimpleADSR::Parameters params;
    params.attack  = *apvts.getRawParameterValue ("attack");
    params.decay   = *apvts.getRawParameterValue ("decay");
    params.sustain = *apvts.getRawParameterValue ("sustain");
    params.release = *apvts.getRawParameterValue ("release");
    return params;
}

//==============================================================================
void TrialSynthAudioProcessor::prepareToPlay (double sampleRate, int)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
    monoAdsr.setSampleRate (sampleRate);
    resetMonoState();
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

    // Invalidate the voices' saved envelope values, so the next note
    // after a panic starts cleanly instead of click-free-retriggering
    // from a stale value (see TrialSynthVoice::stopNote / startNote).
    voiceSharedState.stopGeneration++;

    resetMonoState();
}

//==============================================================================
// Mono mode
//==============================================================================
void TrialSynthAudioProcessor::resetMonoState()
{
    monoHeldNotes.clear();
    monoAdsr.reset();
    monoPhase = 0.0;
    monoGliding = false;
    glideTotalSamples = 0;
    glideElapsedSamples = 0;
    monoLevel = 0.0f;
    monoTargetLevel = 0.0f;
    monoSounding = false;
}

void TrialSynthAudioProcessor::startGlideTo (double targetPitch)
{
    const float portaTime = *apvts.getRawParameterValue ("portaTime");

    if (portaTime <= 0.0f || getSampleRate() <= 0.0)
    {
        // Portamento off: jump instantly.
        monoPitch = targetPitch;
        glideTargetPitch = targetPitch;
        monoGliding = false;
        return;
    }

    glideStartPitch = monoPitch;
    glideTargetPitch = targetPitch;
    glideTotalSamples = juce::jmax (1, (int) std::round ((double) portaTime * getSampleRate()));
    glideElapsedSamples = 0;
    monoGliding = true;
}

void TrialSynthAudioProcessor::monoNoteOn (int midiNoteNumber, float velocity)
{
    const bool wasHeld = ! monoHeldNotes.empty();

    // Last-note priority: move the note to the end if it was already held.
    monoHeldNotes.erase (std::remove (monoHeldNotes.begin(), monoHeldNotes.end(), midiNoteNumber),
                         monoHeldNotes.end());
    monoHeldNotes.push_back (midiNoteNumber);

    if (! wasHeld)
    {
        monoPitch = (double) midiNoteNumber;
        glideTargetPitch = monoPitch;
        monoGliding = false;
        monoTargetLevel = velocity;

        monoAdsr.setSampleRate (getSampleRate());
        monoAdsr.setParameters (getEnvelopeParameters());

        if (monoAdsr.isActive())
        {
            // The previous note's release tail is still sounding.
            // Resetting the envelope and phase here would cut the tail
            // to zero in one sample and click. Instead, attack again
            // from the current envelope value with the phase kept
            // running; the velocity level is smoothed in the render.
            monoAdsr.noteOn();
        }
        else
        {
            // Fresh attack from silence: no glide, phase restarts.
            monoPhase = 0.0;
            monoLevel = velocity;
            monoAdsr.reset();
            monoAdsr.noteOn();
        }

        monoSounding = true;
    }
    else
    {
        // Legato: glide the pitch only. The envelope is NOT retriggered
        // and the oscillator phase keeps running.
        startGlideTo ((double) midiNoteNumber);
        monoSounding = true;
    }
}

void TrialSynthAudioProcessor::monoNoteOff (int midiNoteNumber)
{
    const bool wasSounding = ! monoHeldNotes.empty() && monoHeldNotes.back() == midiNoteNumber;

    monoHeldNotes.erase (std::remove (monoHeldNotes.begin(), monoHeldNotes.end(), midiNoteNumber),
                         monoHeldNotes.end());

    if (! wasSounding)
        return;

    if (! monoHeldNotes.empty())
    {
        // Legato back to the note still held underneath.
        startGlideTo ((double) monoHeldNotes.back());
    }
    else
    {
        monoAdsr.noteOff();
    }
}

void TrialSynthAudioProcessor::renderMonoBlock (juce::AudioBuffer<float>& buffer,
                                                  juce::MidiBuffer& midiMessages)
{
    const int numSamples = buffer.getNumSamples();
    const int oscType = (int) *apvts.getRawParameterValue ("oscType");
    const double oscLevel = oscillatorLevel (oscType);
    const double sampleRate = getSampleRate();

    // Slider moves are heard on the held note; SimpleADSR handles
    // mid-release changes safely.
    monoAdsr.setSampleRate (sampleRate);
    monoAdsr.setParameters (getEnvelopeParameters());

    // ~4 ms one-pole smoothing of the velocity level (see the Poly voice).
    const double levelAlpha = 1.0 - std::exp (-1.0 / (0.004 * sampleRate));

    int currentSample = 0;

    auto renderSegment = [&] (int fromSample, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            if (monoGliding)
            {
                ++glideElapsedSamples;
                if (glideElapsedSamples >= glideTotalSamples)
                {
                    monoPitch = glideTargetPitch;
                    monoGliding = false;
                }
                else
                {
                    const double t = (double) glideElapsedSamples / (double) glideTotalSamples;
                    monoPitch = glideStartPitch + (glideTargetPitch - glideStartPitch) * t;
                }
            }

            const float env = monoSounding ? monoAdsr.getNextSample() : 0.0f;

            if (! monoAdsr.isActive())
                monoSounding = false;

            monoLevel += (float) (((double) monoTargetLevel - (double) monoLevel) * levelAlpha);

            const double frequency = 440.0 * std::pow (2.0, (monoPitch - 69.0) / 12.0);

            const double wave = oscillatorSample (oscType, monoPhase);
            const float sample = (float) (wave * (double) env * (double) monoLevel * oscLevel);

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                buffer.addSample (channel, fromSample + i, sample);

            monoPhase += juce::MathConstants<double>::twoPi * frequency / sampleRate;
            if (monoPhase >= juce::MathConstants<double>::twoPi)
                monoPhase -= juce::MathConstants<double>::twoPi;
        }
    };

    for (const auto metadata : midiMessages)
    {
        const auto message = metadata.getMessage();
        const int eventSample = juce::jlimit (0, numSamples, metadata.samplePosition);

        if (eventSample > currentSample)
        {
            renderSegment (currentSample, eventSample - currentSample);
            currentSample = eventSample;
        }

        if (message.isNoteOn())
            monoNoteOn (message.getNoteNumber(), message.getFloatVelocity());
        else if (message.isNoteOff())
            monoNoteOff (message.getNoteNumber());
        else if (message.isAllNotesOff() || message.isAllSoundOff())
            resetMonoState();
    }

    if (currentSample < numSamples)
        renderSegment (currentSample, numSamples - currentSample);
}

//==============================================================================
void TrialSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const bool monoMode = (int) *apvts.getRawParameterValue ("voiceMode") == 1;

    // Switching modes mid-note would strand voices in the other engine,
    // so stop everything cleanly on a mode change.
    if (! monoModeInitialised || monoMode != lastMonoMode)
    {
        panicAllNotesOff();
        monoModeInitialised = true;
        lastMonoMode = monoMode;
    }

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

    if (monoMode)
        renderMonoBlock (buffer, midiMessages);
    else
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
