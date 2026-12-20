#include "../source/PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <tmpl_test/Aliasing.h>
#include <tmpl_test/OfflineRenderer.h>

using Processor = ExampleSynthAudioProcessor;
using namespace tmpl_test;
using Catch::Generators::from_range;

namespace
{
const auto stereo = juce::AudioChannelSet::stereo();
const auto mono = juce::AudioChannelSet::mono();
const auto disabled = juce::AudioChannelSet::disabled();

const auto mainOnly = makeLayout({}, { stereo, disabled, disabled });
const auto allOutputs = makeLayout({}, { stereo, stereo, stereo });

juce::MidiBuffer noteOn(int samplePosition, int note = 60, int channel = 1)
{
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(channel, note, 0.8f), samplePosition);
    return midi;
}

float rms(const juce::AudioBuffer<float>& buffer, int channel)
{
    return buffer.getRMSLevel(channel, 0, buffer.getNumSamples());
}
} // namespace

// ---- State ---------------------------------------------------------------------------------------

TEST_CASE("ExampleSynth: state save -> load restores identical parameters", "[state]")
{
    Processor original;
    setParameter(original, "gain", -3.5f);
    setParameter(original, "attack", 120.0f);
    setParameter(original, "release", 900.0f);
    const auto saved = saveState(original);

    Processor restored;
    loadState(restored, saved);

    CHECK(parameterValues(restored) == parameterValues(original));
    CHECK(saveState(restored) == saved);
}

TEST_CASE("ExampleSynth: unversioned state from before versioning loads", "[state]")
{
    // Version 0: no stateVersion attribute, "release" missing -> default.
    Processor processor;
    setParameter(processor, "release", 4000.0f);
    loadState(processor, stateFromXml(R"(<ExampleSynth>
                                             <PARAM id="gain" value="-3.0"/>
                                             <PARAM id="attack" value="10.0"/>
                                           </ExampleSynth>)"));

    auto& apvts = processor.getValueTreeState();
    // Stored values pass through the normalised range, which is not bit-exact on every platform.
    CHECK(apvts.getRawParameterValue("gain")->load() == Catch::Approx(-3.0f).margin(1.0e-4));
    CHECK(apvts.getRawParameterValue("attack")->load() == Catch::Approx(10.0f).margin(1.0e-4));
    CHECK(apvts.getRawParameterValue("release")->load() == Catch::Approx(200.0f).margin(1.0e-4));
}

TEST_CASE("ExampleSynth: invalid state data is ignored", "[state]")
{
    Processor processor;
    setParameter(processor, "gain", -7.0f);
    const auto before = parameterValues(processor);

    const char garbage[] = "definitely not a plugin state";
    processor.setStateInformation(garbage, sizeof(garbage));
    loadState(processor,
              stateFromXml(R"(<SomeOtherPlugin><PARAM id="gain" value="0.0"/></SomeOtherPlugin>)"));

    CHECK(parameterValues(processor) == before);
}

// ---- Bus layouts ---------------------------------------------------------------------------------

TEST_CASE("ExampleSynth: bus layouts", "[buses]")
{
    Processor processor;

    CHECK(processor.checkBusesLayoutSupported(mainOnly));
    CHECK(processor.checkBusesLayoutSupported(allOutputs));
    CHECK(processor.checkBusesLayoutSupported(makeLayout({}, { stereo, stereo, disabled })));
    CHECK(processor.checkBusesLayoutSupported(makeLayout({}, { stereo, disabled, stereo })));

    CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({}, { mono, disabled, disabled })));
    CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({}, { disabled, stereo, stereo })));
    CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({}, { stereo, mono, disabled })));
    CHECK_FALSE(processor.checkBusesLayoutSupported(
        makeLayout({}, { juce::AudioChannelSet::create5point1(), disabled, disabled })));
    CHECK_FALSE(processor.checkBusesLayoutSupported(makeLayout({ stereo }, { stereo, disabled, disabled })));
}

// ---- Rendering -----------------------------------------------------------------------------------

TEST_CASE("ExampleSynth: silence without notes", "[render]")
{
    const auto sampleRate = GENERATE(from_range(sampleRates));
    Processor processor;
    OfflineRenderer renderer(processor, allOutputs, sampleRate, oddBlockSizes);

    const auto output = renderer.render({}, {}, 4096);

    for (int ch = 0; ch < output.getNumChannels(); ++ch)
        CHECK(isSilent(output, ch)); // also proves that host garbage in the buffer is cleared
}

TEST_CASE("ExampleSynth: a note produces signal and stops after its release", "[render]")
{
    const auto sampleRate = GENERATE(from_range(sampleRates));
    Processor processor;
    setParameter(processor, "release", 50.0f);
    OfflineRenderer renderer(processor, mainOnly, sampleRate, oddBlockSizes);

    juce::MidiBuffer midi = noteOn(0);
    const int noteLength = static_cast<int>(sampleRate * 0.2);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), noteLength);

    const auto output = renderer.render({}, midi, noteLength * 2);

    CHECK(output.getRMSLevel(0, 0, noteLength) > 0.01f);
    CHECK(output.getRMSLevel(1, 0, noteLength) > 0.01f);

    const int releaseEnd = noteLength + static_cast<int>(sampleRate * 0.05) + 2;
    CHECK(isSilent(output, 0, releaseEnd));
    CHECK(processor.getTailLengthSeconds() == Catch::Approx(0.05));
}

TEST_CASE("ExampleSynth: note starts exactly at its MIDI timestamp", "[render]")
{
    const auto sampleRate = GENERATE(from_range(sampleRates));
    const auto blockSizes = GENERATE(std::vector<int> { 512 }, std::vector<int> { 1 }, oddBlockSizes);
    const auto timestamp = GENERATE(0, 1, 16, 17, 100, 511, 1000);

    Processor processor;
    OfflineRenderer renderer(processor, mainOnly, sampleRate, blockSizes);

    const auto output = renderer.render({}, noteOn(timestamp), 2048);

    CAPTURE(sampleRate, blockSizes, timestamp);
    CHECK(firstSampleAbove(output, 0) == timestamp);
    CHECK(firstSampleAbove(output, 1) == timestamp);
}

TEST_CASE("ExampleSynth: polyphony and voice stealing", "[render]")
{
    Processor processor;
    OfflineRenderer renderer(processor, mainOnly, 48000.0, oddBlockSizes);

    juce::MidiBuffer chord;
    for (int note = 40; note < 40 + Processor::maxVoices + 8; ++note) // more notes than voices
        chord.addEvent(juce::MidiMessage::noteOn(1, note, 0.5f), note);

    const auto output = renderer.render({}, chord, 8192);
    CHECK(rms(output, 0) > 0.01f);
    CHECK(output.getMagnitude(0, output.getNumSamples()) < 1.0f); // 16 voices at most, with headroom
}

TEST_CASE("ExampleSynth: aux outputs receive their MIDI channel", "[render][buses]")
{
    Processor processor;
    OfflineRenderer renderer(processor, allOutputs, 48000.0, oddBlockSizes);

    for (int midiChannel = 1; midiChannel <= 3; ++midiChannel)
    {
        auto output = renderer.render({}, noteOn(0, 60, midiChannel), 4096);

        const int expectedBus = midiChannel - 1;
        for (int bus = 0; bus < Processor::numOutputBuses; ++bus)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const int index = processor.getChannelIndexInProcessBlockBuffer(false, bus, ch);
                CAPTURE(midiChannel, bus, ch);
                if (bus == expectedBus)
                    CHECK(rms(output, index) > 0.01f);
                else
                    CHECK(isSilent(output, index));
            }
        }

        // Stop the note before the next channel is tested.
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::allSoundOff(midiChannel), 0);
        renderer.render({}, off, 16);
    }
}

TEST_CASE("ExampleSynth: notes for a disabled aux bus play on the main output", "[render][buses]")
{
    Processor processor;
    OfflineRenderer renderer(processor, makeLayout({}, { stereo, disabled, stereo }), 48000.0, oddBlockSizes);

    const auto output = renderer.render({}, noteOn(0, 60, 2), 4096); // channel 2 = aux 1 (disabled)

    CHECK(rms(output, 0) > 0.01f);
    CHECK(rms(output, 1) > 0.01f);
    const int aux2 = processor.getChannelIndexInProcessBlockBuffer(false, 2, 0);
    CHECK(isSilent(output, aux2));
}

TEST_CASE("ExampleSynth: MIDI from the message thread reaches the audio thread", "[render][realtime]")
{
    Processor processor;
    OfflineRenderer renderer(processor, mainOnly, 48000.0, oddBlockSizes);

    CHECK(processor.addMidiFromMessageThread(juce::MidiMessage::noteOn(1, 64, 1.0f)));
    CHECK_FALSE(processor.addMidiFromMessageThread(juce::MidiMessage::createSysExMessage("abcd", 4)));

    const auto output = renderer.render({}, {}, 2048);
    CHECK(firstSampleAbove(output, 0) == 0);
}

// ---- Aliasing ------------------------------------------------------------------------------------
// High notes at the lowest common sample rate are the worst case for aliasing. Keep this test when
// you replace the sine with saw/square oscillators, wavetables or FM: naive oscillators fail it.

TEST_CASE("ExampleSynth: high notes do not alias", "[render][aliasing]")
{
    const auto sampleRate = GENERATE(44100.0, 48000.0);
    const int note = GENERATE(96, 108, 120); // C7 (2.1 kHz), C8 (4.2 kHz), C9 (8.4 kHz)

    Processor processor;
    setParameter(processor, "gain", 6.0f);
    const auto result = measureInstrumentAliasing(processor, mainOnly, sampleRate, note, 1.0f);

    CAPTURE(sampleRate, note, result.describe());
    CHECK(result.aliasingDb < aliasingThresholdDb);
}
