#include "PluginProcessor.h"

#include <algorithm>

ExampleSynthAudioProcessor::ExampleSynthAudioProcessor()
    : AudioProcessor(createBusesProperties()),
      // The state type ("ExampleSynth") is written into every saved state: never change it.
      apvts(*this, nullptr, "ExampleSynth", createParameterLayout()),
      gainParam(tmpl::getParameter<juce::AudioParameterFloat>(apvts, ParamIDs::gain)),
      attackParam(tmpl::getParameter<juce::AudioParameterFloat>(apvts, ParamIDs::attack)),
      releaseParam(tmpl::getParameter<juce::AudioParameterFloat>(apvts, ParamIDs::release))
{
}

juce::AudioProcessor::BusesProperties ExampleSynthAudioProcessor::createBusesProperties()
{
    // Hosts store the bus layout in their projects: bus count and order are fixed after release.
    return BusesProperties()
        .withOutput("Main", juce::AudioChannelSet::stereo(), true)
        .withOutput("Aux 1", juce::AudioChannelSet::stereo(), false)
        .withOutput("Aux 2", juce::AudioChannelSet::stereo(), false);
}

bool ExampleSynthAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (!layouts.inputBuses.isEmpty())
        return false;

    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    for (int bus = 1; bus < layouts.outputBuses.size(); ++bus)
    {
        const auto& set = layouts.outputBuses.getReference(bus);
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

juce::AudioProcessorValueTreeState::ParameterLayout ExampleSynthAudioProcessor::createParameterLayout()
{
    using Range = juce::NormalisableRange<float>;
    const auto dB = juce::AudioParameterFloatAttributes().withLabel("dB");
    const auto ms = juce::AudioParameterFloatAttributes().withLabel("ms");

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(ParamIDs::gain, "Gain", Range(-60.0f, 6.0f, 0.1f),
                                                           -12.0f, dB));
    layout.add(std::make_unique<juce::AudioParameterFloat>(ParamIDs::attack, "Attack",
                                                           Range(0.0f, 2000.0f, 0.1f, 0.3f), 5.0f, ms));
    layout.add(std::make_unique<juce::AudioParameterFloat>(ParamIDs::release, "Release",
                                                           Range(0.0f, 5000.0f, 0.1f, 0.3f), 200.0f, ms));
    return layout;
}

void ExampleSynthAudioProcessor::prepareToPlay(double sampleRate, int)
{
    for (auto& voice : voices)
        voice.kill();

    for (int bus = 0; bus < numOutputBuses; ++bus)
        busEnabled[static_cast<size_t>(bus)] = getChannelCountOfBus(false, bus) == 2;

    gain.reset(sampleRate, 0.02);
    gain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(gainParam.get()));
}

double ExampleSynthAudioProcessor::getTailLengthSeconds() const
{
    return static_cast<double>(releaseParam.get()) / 1000.0;
}

void ExampleSynthAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                              juce::MidiBuffer& midiMessages)
{
    const juce::ScopedNoDenormals noDenormals;

    // No inputs: every channel is an output and may contain garbage from the host.
    buffer.clear();

    const auto samplesPerMs = static_cast<float>(getSampleRate() / 1000.0);
    attackSamples = attackParam.get() * samplesPerMs;
    releaseSamples = releaseParam.get() * samplesPerMs;
    gain.setTargetValue(juce::Decibels::decibelsToGain(gainParam.get()));

    BusChannels channels {};
    for (int bus = 0; bus < numOutputBuses; ++bus)
        if (busEnabled[static_cast<size_t>(bus)])
            for (int ch = 0; ch < 2; ++ch)
                channels[static_cast<size_t>(bus)][static_cast<size_t>(ch)] =
                    buffer.getWritePointer(getChannelIndexInProcessBlockBuffer(false, bus, ch));

    // Events from the message thread have no timestamp: they start at the beginning of the block.
    ShortMidiMessage queued;
    while (midiFromMessageThread.pop(queued))
        handleMidiEvent(juce::MidiMessage(queued.bytes.data(), queued.size));

    // Sample-accurate MIDI: render up to each event, apply it, continue.
    const int numSamples = buffer.getNumSamples();
    int position = 0;
    for (const auto metadata : midiMessages)
    {
        const int eventPosition = std::clamp(metadata.samplePosition, position, numSamples);
        render(channels, position, eventPosition);
        position = eventPosition;
        handleMidiEvent(metadata.getMessage());
    }
    render(channels, position, numSamples);
}

void ExampleSynthAudioProcessor::render(const BusChannels& channels, int startSample, int endSample) noexcept
{
    for (int i = startSample; i < endSample; ++i)
    {
        const float sampleGain = gain.getNextValue();

        for (auto& voice : voices)
        {
            if (!voice.isActive())
                continue;

            const float sample = voice.nextSample() * sampleGain;
            const auto& out = channels[static_cast<size_t>(voice.getOutputBus())];
            out[0][i] += sample;
            out[1][i] += sample;
        }
    }
}

void ExampleSynthAudioProcessor::handleMidiEvent(const juce::MidiMessage& message) noexcept
{
    if (message.isNoteOn())
    {
        startVoice(message.getNoteNumber(), message.getChannel(), message.getFloatVelocity());
    }
    else if (message.isNoteOff())
    {
        for (auto& voice : voices)
            if (voice.isHeld(message.getNoteNumber(), message.getChannel()))
                voice.release(releaseSamples);
    }
    else if (message.isAllSoundOff())
    {
        for (auto& voice : voices)
            voice.kill();
    }
    else if (message.isAllNotesOff())
    {
        for (auto& voice : voices)
            voice.release(releaseSamples);
    }
}

void ExampleSynthAudioProcessor::startVoice(int note, int channel, float velocity) noexcept
{
    // Channel 1 -> main, 2 -> aux 1, 3 -> aux 2; disabled buses fall back to main.
    int bus = channel - 1;
    if (bus < 0 || bus >= numOutputBuses || !busEnabled[static_cast<size_t>(bus)])
        bus = 0;

    // A free voice, or else the one that started first (voice stealing).
    auto* voice = std::find_if(voices.begin(), voices.end(), [](const auto& v) { return !v.isActive(); });
    if (voice == voices.end())
        voice = std::min_element(voices.begin(), voices.end(), [](const auto& a, const auto& b)
                                 { return a.getStartOrder() < b.getStartOrder(); });

    voice->start(note, channel, bus, velocity, getSampleRate(), attackSamples, noteCounter++);
}

bool ExampleSynthAudioProcessor::addMidiFromMessageThread(const juce::MidiMessage& message)
{
    const int size = message.getRawDataSize();
    if (size <= 0 || size > 3)
        return false;

    ShortMidiMessage shortMessage;
    shortMessage.size = size;
    std::copy_n(message.getRawData(), size, shortMessage.bytes.begin());
    return midiFromMessageThread.push(shortMessage);
}

void ExampleSynthAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    tmpl::saveVersionedState(apvts, stateVersion, destData);
}

void ExampleSynthAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    // Version 1 is the first versioned format; unversioned states (version 0) load unchanged.
    tmpl::loadVersionedState(apvts, data, sizeInBytes, stateVersion);
}

juce::AudioProcessorEditor* ExampleSynthAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ExampleSynthAudioProcessor();
}
