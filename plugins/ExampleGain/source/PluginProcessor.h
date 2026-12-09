#pragma once

#include "DelayLine.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <tmpl/Realtime.h>
#include <tmpl/StateVersioning.h>

#include <atomic>

/** Minimal effect: smoothed gain, host-visible bypass, optional lookahead (reported latency) and an
    optional sidechain input that ducks the signal.

    Bus layouts: mono -> mono, stereo -> stereo, mono -> stereo; sidechain disabled, mono or stereo. */
class ExampleGainAudioProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    /** Version of the stored state format. History:
        1: gain, bypass
        2: added lookahead (see migrateState()) */
    static constexpr int stateVersion = 2;

    static constexpr double lookaheadSeconds = 0.005;
    static constexpr float maxDuckingAmount = 0.75f; // about -12 dB at full sidechain level

    /** Parameter IDs are stored by hosts (automation, presets). Never rename or remove one after a
        release. The number is the version hint: the release in which the parameter was added. */
    struct ParamIDs
    {
        static inline const juce::ParameterID gain { "gain", 1 };
        static inline const juce::ParameterID bypass { "bypass", 1 };
        static inline const juce::ParameterID lookahead { "lookahead", 2 };
    };

    ExampleGainAudioProcessor();
    ~ExampleGainAudioProcessor() override;

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorParameter* getBypassParameter() const override { return &bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return JucePlugin_WantsMidiInput != 0; }
    bool producesMidi() const override { return JucePlugin_ProducesMidiOutput != 0; }
    bool isMidiEffect() const override { return JucePlugin_IsMidiEffect != 0; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    /** Message thread: tells the host about a changed lookahead setting. Called by a timer; public
        so tests can run it without a message loop. The audio thread switches its delay only after
        the new latency has been reported, so the reported and the actual delay always match. */
    void updateLatencyOnMessageThread();

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts; }

private:
    static BusesProperties createBusesProperties();
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static void migrateState(juce::ValueTree& state, int fromVersion);

    void timerCallback() override { updateLatencyOnMessageThread(); }
    int wantedLatency() const noexcept;
    void process(juce::AudioBuffer<float>& buffer, bool hostBypass) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioParameterFloat& gainParam;
    juce::AudioParameterBool& bypassParam;
    juce::AudioParameterBool& lookaheadParam;

    std::atomic<int> lookaheadSamples { 0 }; // set in prepareToPlay()
    std::atomic<int> reportedLatency { 0 };  // what the host has been told
    int activeLatency = 0;                   // what the audio thread does (audio thread only)

    DelayLine delay;
    juce::SmoothedValue<float> gain;
    juce::SmoothedValue<float> bypassMix; // 0 = processed, 1 = bypassed
    float duckEnvelope = 0.0f;
    float duckAttackCoefficient = 0.0f;
    float duckReleaseCoefficient = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ExampleGainAudioProcessor)
};
