#pragma once

#include "Voice.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <tmpl/Realtime.h>
#include <tmpl/StateVersioning.h>

#include <array>
#include <cstdint>

/** Minimal polyphonic instrument: MIDI in, stereo main out plus two optional stereo aux outs.

    MIDI channel 1 plays on the main output, channel 2 on "Aux 1", channel 3 on "Aux 2". If the
    target aux bus is disabled, the note plays on the main output instead. */
class ExampleSynthAudioProcessor final : public juce::AudioProcessor
{
public:
    /** Version of the stored state format. Increase it and add a step to migrateState() whenever
        the stored state changes in a way old versions cannot read as-is. */
    static constexpr int stateVersion = 1;

    static constexpr int maxVoices = 16;
    static constexpr int numOutputBuses = 3; // main, aux 1, aux 2

    /** Parameter IDs are stored by hosts (automation, presets). Never rename or remove one after a
        release. The number is the version hint: the release in which the parameter was added. */
    struct ParamIDs
    {
        static inline const juce::ParameterID gain { "gain", 1 };
        static inline const juce::ParameterID attack { "attack", 1 };
        static inline const juce::ParameterID release { "release", 1 };
    };

    ExampleSynthAudioProcessor();

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;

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

    /** Sends a short MIDI message (note on/off, controller) from the message thread to the audio
        thread, e.g. from an on-screen keyboard or a panic button in a custom editor. Lock-free.
        Returns false for messages longer than 3 bytes or when the queue is full. */
    bool addMidiFromMessageThread(const juce::MidiMessage& message);

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts; }

private:
    struct ShortMidiMessage
    {
        std::array<std::uint8_t, 3> bytes {};
        int size = 0;
    };

    using BusChannels = std::array<std::array<float*, 2>, numOutputBuses>;

    static BusesProperties createBusesProperties();
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void handleMidiEvent(const juce::MidiMessage& message) noexcept;
    void startVoice(int note, int channel, float velocity) noexcept;
    void render(const BusChannels& channels, int startSample, int endSample) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioParameterFloat& gainParam;
    juce::AudioParameterFloat& attackParam;
    juce::AudioParameterFloat& releaseParam;

    tmpl::SpscQueue<ShortMidiMessage, 256> midiFromMessageThread;

    std::array<SineVoice, maxVoices> voices;
    std::array<bool, numOutputBuses> busEnabled {};
    std::uint64_t noteCounter = 0;
    float attackSamples = 0.0f;
    float releaseSamples = 0.0f;
    juce::SmoothedValue<float> gain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ExampleSynthAudioProcessor)
};
