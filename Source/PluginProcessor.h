#pragma once

#include <JuceHeader.h>

//==============================================================================
// Sound: a single synth sound that applies to all notes and channels.
class TrialSynthSound final : public juce::SynthesiserSound
{
public:
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

//==============================================================================
// Voice: one oscillator (sine / square) + one ADSR envelope (the VCA).
class TrialSynthVoice final : public juce::SynthesiserVoice
{
public:
    explicit TrialSynthVoice (juce::AudioProcessorValueTreeState& stateToUse)
        : apvts (stateToUse)
    {
    }

    bool canPlaySound (juce::SynthesiserSound* sound) override
    {
        return dynamic_cast<TrialSynthSound*> (sound) != nullptr;
    }

    void startNote (int midiNoteNumber, float velocity,
                    juce::SynthesiserSound*, int) override
    {
        frequency = juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber);
        phase = 0.0;
        level = (double) velocity;
        tailOff = false;

        adsr.setSampleRate (getSampleRate());
        adsr.setParameters (getEnvelopeParameters());
        adsr.reset();
        adsr.noteOn();
    }

    void stopNote (float, bool allowTailOff) override
    {
        if (allowTailOff)
        {
            adsr.noteOff();
            tailOff = true;
        }
        else
        {
            adsr.reset();
            clearCurrentNote();
        }
    }

    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}

    void renderNextBlock (juce::AudioBuffer<float>& outputBuffer,
                          int startSample, int numSamples) override
    {
        if (! isVoiceActive())
            return;

        // Refresh the envelope shape so slider moves are heard on held notes too.
        adsr.setParameters (getEnvelopeParameters());

        const int oscType = (int) *apvts.getRawParameterValue ("oscType");
        const double phaseDelta = juce::MathConstants<double>::twoPi * frequency / getSampleRate();

        for (int i = 0; i < numSamples; ++i)
        {
            const float env = adsr.getNextSample();

            double wave = 0.0;
            if (oscType == 1) // Square
                wave = (phase < juce::MathConstants<double>::pi) ? 1.0 : -1.0;
            else // Sine
                wave = std::sin (phase);

            // Square waves are much louder perceptually, so scale them down a little.
            const double oscLevel = (oscType == 1) ? 0.5 : 0.8;
            const float sample = (float) (wave * (double) env * level * oscLevel);

            for (int channel = 0; channel < outputBuffer.getNumChannels(); ++channel)
                outputBuffer.addSample (channel, startSample + i, sample);

            phase += phaseDelta;
            if (phase >= juce::MathConstants<double>::twoPi)
                phase -= juce::MathConstants<double>::twoPi;

            if (tailOff && ! adsr.isActive())
            {
                clearCurrentNote();
                break;
            }
        }

        if (! adsr.isActive())
            clearCurrentNote();
    }

private:
    juce::ADSR::Parameters getEnvelopeParameters() const
    {
        juce::ADSR::Parameters params;
        params.attack  = *apvts.getRawParameterValue ("attack");
        params.decay   = *apvts.getRawParameterValue ("decay");
        params.sustain = *apvts.getRawParameterValue ("sustain");
        params.release = *apvts.getRawParameterValue ("release");
        return params;
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::ADSR adsr;
    double phase = 0.0;
    double frequency = 440.0;
    double level = 0.0;
    bool tailOff = false;
};

//==============================================================================
class TrialSynthAudioProcessor final : public juce::AudioProcessor
{
public:
    TrialSynthAudioProcessor();
    ~TrialSynthAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Called from the editor's Panic button (message thread).
    // The actual all-notes-off happens on the audio thread in processBlock.
    void requestPanic() { panicRequested.store (true); }
    void panicAllNotesOff();

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::Synthesiser synth;
    std::atomic<bool> panicRequested { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrialSynthAudioProcessor)
};
