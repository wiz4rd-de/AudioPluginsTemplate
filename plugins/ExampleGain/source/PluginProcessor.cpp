#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

namespace
{
/** Hosts store and automate parameters normalised to 0..1. The round trip through the parameter
    range is not exact on every platform (0 dB can come back as -0.000001 dB), so values this
    close to 0 dB count as exactly unity gain: neutral settings stay bit-transparent. */
float decibelsToGain(float decibels) noexcept
{
    return std::abs(decibels) < 1.0e-3f ? 1.0f : juce::Decibels::decibelsToGain(decibels);
}
} // namespace

ExampleGainAudioProcessor::ExampleGainAudioProcessor()
    : AudioProcessor(createBusesProperties()),
      // The state type ("ExampleGain") is written into every saved state: never change it.
      apvts(*this, nullptr, "ExampleGain", createParameterLayout()),
      gainParam(tmpl::getParameter<juce::AudioParameterFloat>(apvts, ParamIDs::gain)),
      bypassParam(tmpl::getParameter<juce::AudioParameterBool>(apvts, ParamIDs::bypass)),
      lookaheadParam(tmpl::getParameter<juce::AudioParameterBool>(apvts, ParamIDs::lookahead))
{
    startTimerHz(20);
}

ExampleGainAudioProcessor::~ExampleGainAudioProcessor()
{
    stopTimer();
}

juce::AudioProcessor::BusesProperties ExampleGainAudioProcessor::createBusesProperties()
{
    // Hosts store the bus layout in their projects: bus count and order are fixed after release.
    return BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)
        .withInput("Sidechain", juce::AudioChannelSet::stereo(), false);
}

bool ExampleGainAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    const bool mainSupported =
        (in == mono && out == mono) || (in == stereo && out == stereo) || (in == mono && out == stereo);
    if (!mainSupported)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sidechain = layouts.getChannelSet(true, 1);
        if (!sidechain.isDisabled() && sidechain != mono && sidechain != stereo)
            return false;
    }

    return true;
}

juce::AudioProcessorValueTreeState::ParameterLayout ExampleGainAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        ParamIDs::gain, "Gain", juce::NormalisableRange<float>(-60.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<juce::AudioParameterBool>(ParamIDs::bypass, "Bypass", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(ParamIDs::lookahead, "Lookahead", false));
    return layout;
}

int ExampleGainAudioProcessor::wantedLatency() const noexcept
{
    return lookaheadParam.get() ? lookaheadSamples.load() : 0;
}

void ExampleGainAudioProcessor::prepareToPlay(double sampleRate, int)
{
    const int maxLookahead = juce::roundToInt(lookaheadSeconds * sampleRate);
    lookaheadSamples.store(maxLookahead);
    delay.prepare(2, maxLookahead);

    activeLatency = wantedLatency();
    delay.setDelay(activeLatency);
    reportedLatency.store(activeLatency);
    setLatencySamples(activeLatency);

    gain.reset(sampleRate, 0.02);
    gain.setCurrentAndTargetValue(decibelsToGain(gainParam.get()));
    bypassMix.reset(sampleRate, 0.02);
    bypassMix.setCurrentAndTargetValue(bypassParam.get() ? 1.0f : 0.0f);

    duckEnvelope = 0.0f;
    duckAttackCoefficient = static_cast<float>(std::exp(-1.0 / (0.001 * sampleRate)));
    duckReleaseCoefficient = static_cast<float>(std::exp(-1.0 / (0.1 * sampleRate)));
}

void ExampleGainAudioProcessor::updateLatencyOnMessageThread()
{
    const int wanted = wantedLatency();
    if (wanted != reportedLatency.load())
    {
        setLatencySamples(wanted); // JUCE forwards this to the host
        reportedLatency.store(wanted);
    }
}

double ExampleGainAudioProcessor::getTailLengthSeconds() const
{
    const double sampleRate = getSampleRate();
    return sampleRate > 0.0 ? reportedLatency.load() / sampleRate : 0.0;
}

void ExampleGainAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process(buffer, false);
}

void ExampleGainAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // Called by hosts that bypass without using getBypassParameter(). Same path, so latency and
    // the crossfade behave identically.
    process(buffer, true);
}

void ExampleGainAudioProcessor::process(juce::AudioBuffer<float>& buffer, bool hostBypass) noexcept
{
    const juce::ScopedNoDenormals noDenormals;

    // Switch the lookahead only once the host knows about the new latency.
    const int wanted = wantedLatency();
    if (wanted != activeLatency && wanted == reportedLatency.load())
    {
        activeLatency = wanted;
        delay.setDelay(activeLatency);
    }

    gain.setTargetValue(decibelsToGain(gainParam.get()));
    bypassMix.setTargetValue(hostBypass || bypassParam.get() ? 1.0f : 0.0f);

    const int numInputs = std::min(getMainBusNumInputChannels(), 2);
    const int numOutputs = std::min(getMainBusNumOutputChannels(), 2);
    const int numSidechain = getBusCount(true) > 1 ? std::min(getChannelCountOfBus(true, 1), 2) : 0;

    if (numInputs == 0 || numOutputs == 0)
        return;

    // Pointers into the shared process buffer. With mono -> stereo plus a sidechain, output
    // channel 1 is the same memory as sidechain channel 0: everything of sample i is read
    // before anything of sample i is written.
    std::array<const float*, 2> in {};
    std::array<float*, 2> out {};
    std::array<const float*, 2> sidechain {};
    for (int ch = 0; ch < numInputs; ++ch)
        in[static_cast<size_t>(ch)] = buffer.getReadPointer(ch);
    for (int ch = 0; ch < numOutputs; ++ch)
        out[static_cast<size_t>(ch)] = buffer.getWritePointer(ch);
    for (int ch = 0; ch < numSidechain; ++ch)
        sidechain[static_cast<size_t>(ch)] =
            buffer.getReadPointer(getChannelIndexInProcessBlockBuffer(true, 1, ch));

    const int numSamples = buffer.getNumSamples();
    for (int i = 0; i < numSamples; ++i)
    {
        std::array<float, 2> frame {};
        for (int ch = 0; ch < numInputs; ++ch)
            frame[static_cast<size_t>(ch)] = in[static_cast<size_t>(ch)][i];

        float duck = 1.0f;
        if (numSidechain > 0)
        {
            float level = 0.0f;
            for (int ch = 0; ch < numSidechain; ++ch)
                level = std::max(level, std::abs(sidechain[static_cast<size_t>(ch)][i]));

            const float coefficient = level > duckEnvelope ? duckAttackCoefficient : duckReleaseCoefficient;
            duckEnvelope = level + coefficient * (duckEnvelope - level);
            duck = 1.0f - maxDuckingAmount * std::min(duckEnvelope, 1.0f);
        }

        // The sidechain is not delayed, so with lookahead on, ducking starts before the signal.
        for (int ch = 0; ch < numInputs; ++ch)
            frame[static_cast<size_t>(ch)] = delay.processSample(ch, frame[static_cast<size_t>(ch)]);
        delay.advance();

        const float sampleGain = gain.getNextValue() * duck;
        const float mix = bypassMix.getNextValue();

        for (int ch = 0; ch < numOutputs; ++ch)
        {
            // Mono -> stereo: both outputs come from the single input channel.
            const float dry = frame[static_cast<size_t>(std::min(ch, numInputs - 1))];
            const float wet = dry * sampleGain;

            // Exact at both ends (0 dB is bit-identical, bypass returns the delayed input),
            // crossfade while the bypass state changes.
            float result = wet;
            if (mix >= 1.0f)
                result = dry;
            else if (mix > 0.0f)
                result = wet + mix * (dry - wet);

            out[static_cast<size_t>(ch)][i] = result;
        }
    }
}

void ExampleGainAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    tmpl::saveVersionedState(apvts, stateVersion, destData);
}

void ExampleGainAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    tmpl::loadVersionedState(apvts, data, sizeInBytes, stateVersion, migrateState);
}

void ExampleGainAudioProcessor::migrateState(juce::ValueTree& state, int fromVersion)
{
    if (fromVersion == 1)
    {
        // Version 2 added "lookahead". Projects saved with version 1 must keep sounding (and
        // being delayed) as before, so they get lookahead explicitly off, whatever the default.
        const auto id = ParamIDs::lookahead.getParamID();
        if (!state.getChildWithProperty("id", id).isValid())
        {
            juce::ValueTree parameter("PARAM");
            parameter.setProperty("id", id, nullptr);
            parameter.setProperty("value", 0.0f, nullptr);
            state.appendChild(parameter, nullptr);
        }
    }
}

juce::AudioProcessorEditor* ExampleGainAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ExampleGainAudioProcessor();
}
