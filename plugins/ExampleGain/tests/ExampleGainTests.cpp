#include "../source/PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <tmpl_test/Aliasing.h>
#include <tmpl_test/OfflineRenderer.h>

using Processor = ExampleGainAudioProcessor;
using namespace tmpl_test;
using Catch::Generators::from_range;

namespace
{
const auto mono = juce::AudioChannelSet::mono();
const auto stereo = juce::AudioChannelSet::stereo();
const auto disabled = juce::AudioChannelSet::disabled();

const auto stereoLayout = makeLayout({ stereo, disabled }, { stereo });

int lookaheadFor(double sampleRate)
{
    return juce::roundToInt(Processor::lookaheadSeconds * sampleRate);
}

juce::AudioBuffer<float> impulse(int numChannels, int numSamples, int position)
{
    juce::AudioBuffer<float> buffer(numChannels, numSamples);
    buffer.clear();
    for (int ch = 0; ch < numChannels; ++ch)
        buffer.setSample(ch, position, 1.0f);
    return buffer;
}
} // namespace

// ---- State ---------------------------------------------------------------------------------------

TEST_CASE("ExampleGain: state save -> load restores identical parameters", "[state]")
{
    Processor original;
    setParameter(original, "gain", -6.5f);
    setParameter(original, "bypass", 1.0f);
    setParameter(original, "lookahead", 1.0f);
    const auto saved = saveState(original);

    Processor restored;
    loadState(restored, saved);

    CHECK(parameterValues(restored) == parameterValues(original));
    CHECK(saveState(restored) == saved);
}

TEST_CASE("ExampleGain: version 1 state (before lookahead existed) loads", "[state]")
{
    Processor processor;
    setParameter(processor, "lookahead", 1.0f);

    loadState(processor, stateFromXml(R"(<ExampleGain stateVersion="1">
                                             <PARAM id="gain" value="-6.0"/>
                                             <PARAM id="bypass" value="1.0"/>
                                           </ExampleGain>)"));

    auto& apvts = processor.getValueTreeState();
    CHECK(apvts.getRawParameterValue("gain")->load() == Catch::Approx(-6.0f).margin(1.0e-4));
    CHECK(apvts.getRawParameterValue("bypass")->load() == 1.0f);
    CHECK(apvts.getRawParameterValue("lookahead")->load() == 0.0f); // migration: v1 had no lookahead

    // Saving again writes the current version.
    const auto saved = saveState(processor);
    const auto xml =
        juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("stateVersion") == Processor::stateVersion);
}

TEST_CASE("ExampleGain: invalid state data is ignored", "[state]")
{
    Processor processor;
    setParameter(processor, "gain", -7.0f);
    const auto before = parameterValues(processor);

    const char garbage[] = "definitely not a plugin state";
    processor.setStateInformation(garbage, sizeof(garbage));
    CHECK(parameterValues(processor) == before);
}

// ---- Bus layouts ---------------------------------------------------------------------------------

TEST_CASE("ExampleGain: bus layouts", "[buses]")
{
    Processor processor;

    for (const auto& sidechain : { disabled, mono, stereo })
    {
        CAPTURE(sidechain.getDescription());
        CHECK(processor.checkBusesLayoutSupported(makeLayout({ mono, sidechain }, { mono })));
        CHECK(processor.checkBusesLayoutSupported(makeLayout({ stereo, sidechain }, { stereo })));
        CHECK(processor.checkBusesLayoutSupported(makeLayout({ mono, sidechain }, { stereo })));

        CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({ stereo, sidechain }, { mono })));
        CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({ disabled, sidechain }, { stereo })));
        CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({ stereo, sidechain }, { disabled })));
    }

    const auto surround = juce::AudioChannelSet::create5point1();
    CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({ surround, disabled }, { surround })));
    CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({ stereo, surround }, { stereo })));
}

// ---- Rendering -----------------------------------------------------------------------------------

TEST_CASE("ExampleGain: 0 dB is bit-identical to the input (null test)", "[render]")
{
    const auto sampleRate = GENERATE(from_range(sampleRates));
    const auto layout =
        GENERATE(makeLayout({ stereo, disabled }, { stereo }), makeLayout({ mono, disabled }, { mono }),
                 makeLayout({ stereo, stereo }, { stereo }));

    Processor processor;
    setParameter(processor, "gain", 0.0f);
    OfflineRenderer renderer(processor, layout, sampleRate, oddBlockSizes);

    const int numInputs = processor.getTotalNumInputChannels();
    const int mainInputs = processor.getMainBusNumInputChannels();
    auto input = makeNoise(numInputs, 10000);
    for (int ch = mainInputs; ch < numInputs; ++ch)
        input.clear(ch, 0, input.getNumSamples()); // silent sidechain must not change anything

    const auto output = renderer.render(input, {}, input.getNumSamples());

    for (int ch = 0; ch < processor.getMainBusNumOutputChannels(); ++ch)
    {
        CAPTURE(sampleRate, ch, numInputs);
        CHECK(isIdentical(output, ch, 0, input, ch, 0, input.getNumSamples()));
    }
}

TEST_CASE("ExampleGain: mono -> stereo copies the input to both outputs", "[render][buses]")
{
    Processor processor;
    OfflineRenderer renderer(processor, makeLayout({ mono, disabled }, { stereo }), 48000.0, oddBlockSizes);

    const auto input = makeNoise(1, 5000);
    const auto output = renderer.render(input, {}, input.getNumSamples());

    CHECK(isIdentical(output, 0, 0, input, 0, 0, input.getNumSamples()));
    CHECK(isIdentical(output, 1, 0, input, 0, 0, input.getNumSamples()));
}

TEST_CASE("ExampleGain: gain is applied", "[render]")
{
    Processor processor;
    setParameter(processor, "gain", -6.0f);
    OfflineRenderer renderer(processor, stereoLayout, 48000.0, oddBlockSizes);

    const auto input = makeNoise(2, 4000);
    const auto output = renderer.render(input, {}, input.getNumSamples());
    const float expectedGain = juce::Decibels::decibelsToGain(-6.0f);

    for (int i = 0; i < input.getNumSamples(); ++i)
        REQUIRE(output.getSample(0, i) == Catch::Approx(input.getSample(0, i) * expectedGain).margin(1.0e-6));
}

TEST_CASE("ExampleGain: reported latency matches the actual delay", "[render][latency]")
{
    const auto sampleRate = GENERATE(from_range(sampleRates));
    const bool lookahead = GENERATE(false, true);

    Processor processor;
    setParameter(processor, "lookahead", lookahead ? 1.0f : 0.0f);
    OfflineRenderer renderer(processor, stereoLayout, sampleRate, oddBlockSizes);

    const int latency = processor.getLatencySamples();
    CHECK(latency == (lookahead ? lookaheadFor(sampleRate) : 0));

    const int impulsePosition = 1000;
    const auto output = renderer.render(impulse(2, 4000, impulsePosition), {}, 4000);

    CAPTURE(sampleRate, lookahead, latency);
    CHECK(firstSampleAbove(output, 0) == impulsePosition + latency);
    CHECK(firstSampleAbove(output, 1) == impulsePosition + latency);
    CHECK(processor.getTailLengthSeconds() == Catch::Approx(latency / sampleRate));
}

TEST_CASE("ExampleGain: switching lookahead while running keeps latency and delay in sync",
          "[render][latency]")
{
    Processor processor;
    OfflineRenderer renderer(processor, stereoLayout, 48000.0, oddBlockSizes);
    REQUIRE(processor.getLatencySamples() == 0);

    setParameter(processor, "lookahead", 1.0f);

    // Until the message thread has reported the new latency, the audio keeps the old delay.
    auto output = renderer.render(impulse(2, 2000, 100), {}, 2000);
    CHECK(processor.getLatencySamples() == 0);
    CHECK(firstSampleAbove(output, 0) == 100);

    processor.updateLatencyOnMessageThread(); // normally a timer on the message thread
    const int latency = processor.getLatencySamples();
    CHECK(latency == lookaheadFor(48000.0));

    output = renderer.render(impulse(2, 2000, 100), {}, 2000);
    CHECK(firstSampleAbove(output, 0) == 100 + latency);
}

TEST_CASE("ExampleGain: bypass returns the input, delayed by the reported latency", "[render][bypass]")
{
    const auto sampleRate = GENERATE(from_range(sampleRates));
    const bool lookahead = GENERATE(false, true);
    const bool hostBypass = GENERATE(false, true); // bypass parameter vs. processBlockBypassed()

    Processor processor;
    setParameter(processor, "gain", -12.0f);
    setParameter(processor, "lookahead", lookahead ? 1.0f : 0.0f);
    if (!hostBypass)
        setParameter(processor, "bypass", 1.0f);
    OfflineRenderer renderer(processor, stereoLayout, sampleRate, oddBlockSizes);

    const int latency = processor.getLatencySamples();
    const auto input = makeNoise(2, 8000);
    const auto output = renderer.render(input, {}, input.getNumSamples(), hostBypass);

    // With the bypass parameter set before prepareToPlay() the output is bypassed from the first
    // sample. processBlockBypassed() switches at run time, so it crossfades for 20 ms first.
    const int crossfade = hostBypass ? juce::roundToInt(0.02 * sampleRate) : 0;
    const int start = latency + crossfade;

    CAPTURE(sampleRate, lookahead, hostBypass, latency);
    for (int ch = 0; ch < 2; ++ch)
    {
        CHECK(isSilent(output, ch, 0, latency));
        CHECK(isIdentical(output, ch, start, input, ch, start - latency, input.getNumSamples() - start));
    }
}

TEST_CASE("ExampleGain: toggling bypass does not click", "[render][bypass]")
{
    Processor processor;
    setParameter(processor, "gain", -20.0f);
    OfflineRenderer renderer(processor, stereoLayout, 48000.0, oddBlockSizes);

    juce::AudioBuffer<float> dc(2, 4800);
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill(dc.getWritePointer(ch), 0.5f, dc.getNumSamples());

    auto first = renderer.render(dc, {}, dc.getNumSamples());
    setParameter(processor, "bypass", 1.0f);
    auto second = renderer.render(dc, {}, dc.getNumSamples());

    // From 0.05 (-20 dB) to 0.5 (bypassed): no jump larger than a 20 ms crossfade step.
    float previous = first.getSample(0, first.getNumSamples() - 1);
    float largestStep = 0.0f;
    for (int i = 0; i < second.getNumSamples(); ++i)
    {
        largestStep = std::max(largestStep, std::abs(second.getSample(0, i) - previous));
        previous = second.getSample(0, i);
    }
    CHECK(largestStep < 0.001f);
    CHECK(second.getSample(0, second.getNumSamples() - 1) == 0.5f);
}

TEST_CASE("ExampleGain: sidechain signal ducks the output", "[render][buses]")
{
    Processor processor;
    OfflineRenderer renderer(processor, makeLayout({ stereo, stereo }, { stereo }), 48000.0, oddBlockSizes);

    auto input = makeNoise(4, 9600);
    for (int ch = 2; ch < 4; ++ch) // loud sidechain in the second half only
    {
        input.clear(ch, 0, 4800);
        juce::FloatVectorOperations::fill(input.getWritePointer(ch, 4800), 1.0f, 4800);
    }

    const auto output = renderer.render(input, {}, input.getNumSamples());

    CHECK(isIdentical(output, 0, 0, input, 0, 0, 4800));
    const float reduction = output.getRMSLevel(0, 6000, 3000) / input.getRMSLevel(0, 6000, 3000);
    CHECK(reduction == Catch::Approx(1.0f - Processor::maxDuckingAmount).margin(0.01));
}

// ---- Aliasing ------------------------------------------------------------------------------------
// A full-scale high sine at the lowest common sample rate is the worst case for aliasing. Keep this
// test when you turn the gain into a saturator, clipper or compressor: it fails as soon as the
// nonlinearity creates harmonics above Nyquist without enough oversampling.

TEST_CASE("ExampleGain: no aliasing at full drive", "[render][aliasing]")
{
    const auto sampleRate = GENERATE(44100.0, 48000.0);
    const auto frequency = GENERATE(5000.0, 10000.0, 15000.0);
    const bool lookahead = GENERATE(false, true);

    Processor processor;
    setParameter(processor, "gain", 12.0f);
    setParameter(processor, "lookahead", lookahead ? 1.0f : 0.0f);

    // -12 dBFS in, +12 dB gain: a 0 dBFS sine out.
    const auto result = measureEffectAliasing(processor, stereoLayout, sampleRate, frequency,
                                              juce::Decibels::decibelsToGain(-12.0f));

    CAPTURE(sampleRate, frequency, lookahead, result.describe());
    CHECK(result.aliasingDb < aliasingThresholdDb);
}
