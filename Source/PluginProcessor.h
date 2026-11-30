#pragma once

#include <JuceHeader.h>

//==============================================================================
// SimpleADSR: a small linear ADSR that is safe to retune while a note sounds.
//
// Why not juce::ADSR? Its documentation says "Do not change the parameters
// during playback", and its recalculateRates() derives the release rate from
// the *sustain* level: releaseRate = sustain / (release * sampleRate).
// The old voice called setParameters() on every block so slider moves would
// be heard on held notes. If sustain was lowered (or release lengthened)
// while a note was sounding, the release rate after note-off became tiny
// (e.g. sustain 0.01 with release 5 s gives a ~500 s tail), so the note
// appeared to hang forever.
//
// This class instead:
//  - derives the release rate from the envelope value at note-off, never
//    from sustain, so the tail is always bounded by the release time;
//  - recomputes that rate from the *current* envelope value if the release
//    time is changed mid-release, so the remaining tail stays bounded;
//  - computes attack/decay steps per sample from the live parameters, with
//    explicit handling for sustain >= 1 (zero decay step) etc.
class SimpleADSR
{
public:
    struct Parameters
    {
        float attack = 0.05f, decay = 0.20f, sustain = 0.80f, release = 0.30f;
    };

    void setSampleRate (double newSampleRate) noexcept { sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0; }
    double getSampleRate() const noexcept { return sampleRate; }

    void setParameters (const Parameters& newParameters) noexcept
    {
        parameters = newParameters;

        // If the release time changes mid-release, re-derive the step from
        // the current envelope value so the remaining tail is the new
        // release time at most, whatever sustain is set to.
        if (state == State::release)
            releaseRate = computeReleaseRate();
    }

    const Parameters& getParameters() const noexcept { return parameters; }
    bool isActive() const noexcept { return state != State::idle; }

    // Current envelope value, and a way to restore it for click-free
    // retriggering (see TrialSynthVoice::startNote).
    float getCurrentValue() const noexcept { return envelopeVal; }
    void setCurrentValue (float value) noexcept { envelopeVal = juce::jlimit (0.0f, 1.0f, value); }

    void reset() noexcept
    {
        envelopeVal = 0.0f;
        releaseRate = 0.0f;
        state = State::idle;
    }

    void noteOn() noexcept
    {
        if (parameters.attack > 0.0f && envelopeVal < 1.0f)
        {
            state = State::attack;
        }
        else if (parameters.decay > 0.0f && parameters.sustain < 1.0f)
        {
            envelopeVal = 1.0f;
            state = State::decay;
        }
        else
        {
            envelopeVal = parameters.sustain;
            state = State::sustain;
        }
    }

    void noteOff() noexcept
    {
        if (state == State::idle)
            return;

        if (parameters.release > 0.0f && envelopeVal > 0.0f)
        {
            releaseRate = computeReleaseRate();
            state = State::release;
        }
        else
        {
            reset();
        }
    }

    float getNextSample() noexcept
    {
        switch (state)
        {
            case State::idle:
                return 0.0f;

            case State::attack:
            {
                envelopeVal += (float) (1.0 / (juce::jmax (0.001f, parameters.attack) * sampleRate));

                if (envelopeVal >= 1.0f)
                {
                    envelopeVal = 1.0f;
                    state = (parameters.decay > 0.0f && parameters.sustain < 1.0f) ? State::decay : State::sustain;
                }
                break;
            }

            case State::decay:
            {
                if (parameters.sustain >= 1.0f || parameters.decay <= 0.0f)
                {
                    envelopeVal = parameters.sustain;
                    state = State::sustain;
                    break;
                }

                envelopeVal -= (float) ((1.0f - parameters.sustain) / (parameters.decay * sampleRate));

                if (envelopeVal <= parameters.sustain)
                {
                    envelopeVal = parameters.sustain;
                    state = State::sustain;
                }
                break;
            }

            case State::sustain:
                envelopeVal = parameters.sustain;
                break;

            case State::release:
            {
                envelopeVal -= releaseRate;

                if (envelopeVal <= 0.0f)
                {
                    reset();
                    return 0.0f;
                }
                break;
            }
        }

        return envelopeVal;
    }

private:
    float computeReleaseRate() const noexcept
    {
        if (parameters.release <= 0.0f || envelopeVal <= 0.0f)
            return 0.0f;

        return (float) (envelopeVal / (parameters.release * sampleRate));
    }

    enum class State { idle, attack, decay, sustain, release };

    State state = State::idle;
    Parameters parameters;
    double sampleRate = 44100.0;
    float envelopeVal = 0.0f, releaseRate = 0.0f;
};

//==============================================================================
// Oscillator waveforms, shared by the Poly voices and the Mono engine.
// Types: 0 = Sine, 1 = Square, 2 = Triangle, 3 = Sawtooth.
// (The order matters: existing presets/automation keep their meaning.)
// Phase is in radians, 0..2*pi. Triangle and sawtooth both start at 0 and
// rise first, like the sine, so note onsets have no extra step.
inline double oscillatorSample (int oscType, double phase)
{
    switch (oscType)
    {
        case 1: // Square
            return phase < juce::MathConstants<double>::pi ? 1.0 : -1.0;

        case 2: // Triangle (asin(sin) is an exact triangle wave)
            return std::asin (std::sin (phase)) * (2.0 / juce::MathConstants<double>::pi);

        case 3: // Sawtooth, shifted so it starts at 0 and rises
        {
            const double t = phase / juce::MathConstants<double>::twoPi;
            return t < 0.5 ? 2.0 * t : 2.0 * t - 2.0;
        }

        default: // Sine
            return std::sin (phase);
    }
}

// Per-waveform level trim: square and sawtooth are much louder
// perceptually at the same peak, so they are scaled down a little.
inline double oscillatorLevel (int oscType)
{
    switch (oscType)
    {
        case 1: return 0.5;  // Square
        case 3: return 0.5;  // Sawtooth
        case 2: return 0.7;  // Triangle
        default: return 0.8; // Sine
    }
}

//==============================================================================
// Velocity helpers (shared by the Poly voices and the Mono engine).

// Volume level from a note velocity and the Vel Vol knob (0..100 %).
// 0 % = fixed full level, 100 % = level is the velocity itself.
inline double velocityToLevel (float velocity, float velSensPercent)
{
    const double amount = juce::jlimit (0.0, 1.0, (double) velSensPercent / 100.0);
    return (1.0 - amount) + amount * (double) velocity;
}

// Portamento time modulated by velocity (Porta Vel knob, 0..100 %).
// 0 % = the Porta Time value as-is. At 100 %: velocity 127 -> x0 (instant),
// velocity 64 -> x1 (the Porta Time value), velocity 1 -> x2.
inline double effectivePortaTime (double baseSeconds, float velocity, float portaVelPercent)
{
    const double amount = juce::jlimit (0.0, 1.0, (double) portaVelPercent / 100.0);
    const double factor = (1.0 - amount) + amount * 2.0 * (1.0 - (double) velocity);
    return juce::jmax (0.0, baseSeconds * factor);
}

// Pitch bend: wheel 0..16383, centre 8192, range +/-12 semitones (1 octave).
inline double pitchBendSemitones (int wheelValue)
{
    return ((double) wheelValue - 8192.0) / 8192.0 * 12.0;
}

// Mod wheel (CC1) vibrato depth at full wheel: +/-50 cents (0.5 semitone),
// a typical musical vibrato depth.
constexpr double modWheelMaxDepthSemitones = 0.5;

//==============================================================================
// Sound: a single synth sound that applies to all notes and channels.
class TrialSynthSound final : public juce::SynthesiserSound
{
public:
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

//==============================================================================
// Shared between the processor and its voices: panicAllNotesOff() bumps
// stopGeneration *after* stopping all voices, so a voice that was stopped
// as part of a voice-steal (where startNote follows immediately, with no
// generation change) can be told apart from one stopped by a panic.
struct VoiceSharedState
{
    std::atomic<int> stopGeneration { 0 };
};

//==============================================================================
// Voice: one oscillator + one ADSR envelope (the VCA).
// Used in Poly mode via juce::Synthesiser.
class TrialSynthVoice final : public juce::SynthesiserVoice
{
public:
    TrialSynthVoice (juce::AudioProcessorValueTreeState& stateToUse,
                     VoiceSharedState* sharedStateToUse)
        : apvts (stateToUse), sharedState (sharedStateToUse)
    {
    }

    bool canPlaySound (juce::SynthesiserSound* sound) override
    {
        return dynamic_cast<TrialSynthSound*> (sound) != nullptr;
    }

    void startNote (int midiNoteNumber, float velocity,
                    juce::SynthesiserSound*, int currentPitchWheelPosition) override
    {
        frequency = juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber);
        pitchWheel = currentPitchWheelPosition;
        level = velocityToLevel (velocity, *apvts.getRawParameterValue ("velSens"));
        tailOff = false;

        adsr.setSampleRate (getSampleRate());
        adsr.setParameters (getEnvelopeParameters());

        // Click-free stealing: if this voice was just stopped to be stolen
        // while its envelope was still audible (e.g. a release tail), do
        // not reset the envelope or the phase. The attack restarts from
        // the current envelope value and the waveform continues from the
        // current phase, so the output has no step. The velocity change
        // is smoothed in renderNextBlock.
        const bool softRetrigger = hasEnvAtStop
            && sharedState != nullptr
            && generationAtStop == sharedState->stopGeneration.load()
            && envAtStop > 0.003f;

        if (softRetrigger)
        {
            adsr.setCurrentValue (envAtStop);
            adsr.noteOn();
            // phase, LFO phase and smoothedLevel are kept as they were.
        }
        else
        {
            phase = 0.0;
            lfoPhase = 0.0;
            smoothedLevel = level;
            adsr.reset();
            adsr.noteOn();
        }

        hasEnvAtStop = false;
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
            // Remember how loud this voice was, so a following steal can
            // retrigger click-free (see startNote). A panic also passes
            // through here, but panicAllNotesOff() bumps the generation
            // afterwards, which invalidates the saved value.
            envAtStop = adsr.getCurrentValue();
            generationAtStop = sharedState != nullptr ? sharedState->stopGeneration.load() : -1;
            hasEnvAtStop = true;

            adsr.reset();
            clearCurrentNote();
        }
    }

    void pitchWheelMoved (int newPitchWheelValue) override
    {
        pitchWheel = newPitchWheelValue;
    }

    void controllerMoved (int controllerNumber, int controllerValue) override
    {
        if (controllerNumber == 1) // Mod wheel: vibrato depth
            modWheel = (float) controllerValue / 127.0f;
    }

    void renderNextBlock (juce::AudioBuffer<float>& outputBuffer,
                          int startSample, int numSamples) override
    {
        if (! isVoiceActive())
            return;

        // Refresh the envelope shape so slider moves are heard on held notes.
        // Safe with SimpleADSR even during release (see class comment).
        adsr.setParameters (getEnvelopeParameters());

        const int oscType = (int) *apvts.getRawParameterValue ("oscType");

        // Pitch bend is constant within a block; the mod-wheel LFO is not.
        const double bendSemitones = pitchBendSemitones (pitchWheel);
        const double lfoRate = (double) *apvts.getRawParameterValue ("lfoRate");
        const double lfoPhaseDelta = juce::MathConstants<double>::twoPi * lfoRate / getSampleRate();
        const bool lfoActive = modWheel > 0.0f;

        // ~4 ms one-pole smoothing of the velocity level, so a stolen
        // voice does not step in gain when the new note's velocity differs.
        const double levelAlpha = 1.0 - std::exp (-1.0 / (0.004 * getSampleRate()));

        for (int i = 0; i < numSamples; ++i)
        {
            const float env = adsr.getNextSample();

            smoothedLevel += (level - smoothedLevel) * levelAlpha;

            double pitchOffset = bendSemitones;
            if (lfoActive)
                pitchOffset += std::sin (lfoPhase) * (double) modWheel * modWheelMaxDepthSemitones;

            lfoPhase += lfoPhaseDelta;
            if (lfoPhase >= juce::MathConstants<double>::twoPi)
                lfoPhase -= juce::MathConstants<double>::twoPi;

            const double wave = oscillatorSample (oscType, phase);
            const float sample = (float) (wave * (double) env * smoothedLevel * oscillatorLevel (oscType));

            for (int channel = 0; channel < outputBuffer.getNumChannels(); ++channel)
                outputBuffer.addSample (channel, startSample + i, sample);

            phase += juce::MathConstants<double>::twoPi
                     * frequency * std::exp2 (pitchOffset / 12.0) / getSampleRate();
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
    SimpleADSR::Parameters getEnvelopeParameters() const
    {
        SimpleADSR::Parameters params;
        params.attack  = *apvts.getRawParameterValue ("attack");
        params.decay   = *apvts.getRawParameterValue ("decay");
        params.sustain = *apvts.getRawParameterValue ("sustain");
        params.release = *apvts.getRawParameterValue ("release");
        return params;
    }

    juce::AudioProcessorValueTreeState& apvts;
    VoiceSharedState* sharedState;
    SimpleADSR adsr;
    double phase = 0.0;
    double frequency = 440.0;
    double level = 0.0;
    double smoothedLevel = 0.0;
    bool tailOff = false;

    int pitchWheel = 8192;
    float modWheel = 0.0f;
    double lfoPhase = 0.0;

    float envAtStop = 0.0f;
    int generationAtStop = -1;
    bool hasEnvAtStop = false;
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

    // ---- Mono mode engine (single voice, last-note priority) ----
    struct HeldNote
    {
        int note;
        float velocity;
    };

    void resetMonoState();
    void monoNoteOn (int midiNoteNumber, float velocity);
    void monoNoteOff (int midiNoteNumber);
    void startGlideTo (double targetPitch, float velocity);
    void renderMonoBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages);

    SimpleADSR::Parameters getEnvelopeParameters() const;

    juce::Synthesiser synth;
    VoiceSharedState voiceSharedState;
    std::atomic<bool> panicRequested { false };

    bool lastMonoMode = false;
    bool monoModeInitialised = false;

    // Mono state (audio thread only)
    std::vector<HeldNote> monoHeldNotes; // in press order; back() is sounding
    int monoPitchWheel = 8192;
    float monoModWheel = 0.0f;
    double monoLfoPhase = 0.0;
    SimpleADSR monoAdsr;
    double monoPhase = 0.0;
    double monoPitch = 69.0;             // current pitch in MIDI-note units
    double glideStartPitch = 69.0;
    double glideTargetPitch = 69.0;
    int glideTotalSamples = 0;
    int glideElapsedSamples = 0;
    bool monoGliding = false;
    float monoLevel = 0.0f;       // smoothed velocity level
    float monoTargetLevel = 0.0f; // velocity of the current note
    bool monoSounding = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrialSynthAudioProcessor)
};
