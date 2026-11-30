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

    // How much the destination note's velocity changes the portamento
    // time (Mono mode only): 0 % = no influence, 100 % = strongest
    // (hard hit = shorter glide, soft hit = longer glide).
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "portaVel", 1 }, "Portamento Velocity",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f));

    // How much velocity changes the note volume: 0 % = fixed volume,
    // 100 % = volume follows velocity fully (the behaviour up to v1.3).
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "velSens", 1 }, "Velocity Volume",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f));

    // Vibrato LFO rate for the mod wheel (CC1). 1-10 Hz covers the usual
    // vibrato range; the wheel itself controls the depth (max +/-50 cents).
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lfoRate", 1 }, "LFO Rate",
        juce::NormalisableRange<float> (1.0f, 10.0f, 0.01f, 0.5f), 5.0f));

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
    monoLfoPhase = 0.0;
    // Note: pitch wheel / mod wheel positions are NOT reset here; they
    // describe the physical controllers, not the sounding note.
}

void TrialSynthAudioProcessor::startGlideTo (double targetPitch, float velocity)
{
    const float portaTime = *apvts.getRawParameterValue ("portaTime");
    const float portaVel = *apvts.getRawParameterValue ("portaVel");
    const double glideSeconds = effectivePortaTime ((double) portaTime, velocity, portaVel);

    if (glideSeconds <= 0.0005 || getSampleRate() <= 0.0)
    {
        // Portamento off (or velocity shortened it to nothing): jump instantly.
        monoPitch = targetPitch;
        glideTargetPitch = targetPitch;
        monoGliding = false;
        return;
    }

    glideStartPitch = monoPitch;
    glideTargetPitch = targetPitch;
    glideTotalSamples = juce::jmax (1, (int) std::round (glideSeconds * getSampleRate()));
    glideElapsedSamples = 0;
    monoGliding = true;
}

void TrialSynthAudioProcessor::monoNoteOn (int midiNoteNumber, float velocity)
{
    const bool wasHeld = ! monoHeldNotes.empty();

    // Last-note priority: move the note to the end if it was already held.
    monoHeldNotes.erase (std::remove_if (monoHeldNotes.begin(), monoHeldNotes.end(),
                                         [midiNoteNumber] (const HeldNote& held) { return held.note == midiNoteNumber; }),
                         monoHeldNotes.end());
    monoHeldNotes.push_back ({ midiNoteNumber, velocity });

    if (! wasHeld)
    {
        monoPitch = (double) midiNoteNumber;
        glideTargetPitch = monoPitch;
        monoGliding = false;
        monoTargetLevel = (float) velocityToLevel (velocity, *apvts.getRawParameterValue ("velSens"));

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
            monoLfoPhase = 0.0;
            monoLevel = monoTargetLevel;
            monoAdsr.reset();
            monoAdsr.noteOn();
        }

        monoSounding = true;
    }
    else
    {
        // Legato: glide the pitch only. The envelope is NOT retriggered
        // and the oscillator phase keeps running. The glide time follows
        // the new note's velocity (see the Porta Vel knob).
        startGlideTo ((double) midiNoteNumber, velocity);
        monoSounding = true;
    }
}

void TrialSynthAudioProcessor::monoNoteOff (int midiNoteNumber)
{
    const bool wasSounding = ! monoHeldNotes.empty() && monoHeldNotes.back().note == midiNoteNumber;

    monoHeldNotes.erase (std::remove_if (monoHeldNotes.begin(), monoHeldNotes.end(),
                                         [midiNoteNumber] (const HeldNote& held) { return held.note == midiNoteNumber; }),
                         monoHeldNotes.end());

    if (! wasSounding)
        return;

    if (! monoHeldNotes.empty())
    {
        // Legato back to the note still held underneath; its glide time
        // follows that note's own velocity.
        const auto back = monoHeldNotes.back();
        startGlideTo ((double) back.note, back.velocity);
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

            double pitchOffset = pitchBendSemitones (monoPitchWheel);
            if (monoModWheel > 0.0f)
                pitchOffset += std::sin (monoLfoPhase) * (double) monoModWheel * modWheelMaxDepthSemitones;

            monoLfoPhase += juce::MathConstants<double>::twoPi
                            * (double) *apvts.getRawParameterValue ("lfoRate") / sampleRate;
            if (monoLfoPhase >= juce::MathConstants<double>::twoPi)
                monoLfoPhase -= juce::MathConstants<double>::twoPi;

            const double frequency = 440.0 * std::pow (2.0, (monoPitch + pitchOffset - 69.0) / 12.0);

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
        else if (message.isPitchWheel())
            monoPitchWheel = message.getPitchWheelValue();
        else if (message.isController() && message.getControllerNumber() == 1)
            monoModWheel = (float) message.getControllerValue() / 127.0f;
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
