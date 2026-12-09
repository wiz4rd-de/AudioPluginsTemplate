#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <cstdint>
#include <numbers>

/** One sine voice with a linear attack/release envelope. Audio thread only, never allocates. */
class SineVoice
{
public:
    void start(int noteNumber, int midiChannel, int busIndex, float velocity, double sampleRate,
               float attackSamples, std::uint64_t startOrder) noexcept
    {
        note = noteNumber;
        channel = midiChannel;
        outputBus = busIndex;
        amplitude = velocity * 0.25f; // headroom for several voices
        phase = 0.0;
        phaseIncrement = juce::MidiMessage::getMidiNoteInHertz(noteNumber) / sampleRate;
        level = 0.0f;
        attackStep = attackSamples < 1.0f ? 1.0f : 1.0f / attackSamples;
        stage = Stage::attack;
        order = startOrder;
    }

    void release(float releaseSamples) noexcept
    {
        if (stage == Stage::attack || stage == Stage::sustain)
        {
            releaseStep = releaseSamples < 1.0f ? level : level / releaseSamples;
            stage = Stage::release;
        }
    }

    void kill() noexcept { stage = Stage::idle; }

    bool isActive() const noexcept { return stage != Stage::idle; }

    bool isHeld(int noteNumber, int midiChannel) const noexcept
    {
        return (stage == Stage::attack || stage == Stage::sustain) && note == noteNumber &&
               channel == midiChannel;
    }

    int getOutputBus() const noexcept { return outputBus; }
    std::uint64_t getStartOrder() const noexcept { return order; }

    /** Advances by one sample. The phase moves first, so the very first sample after a note-on is
        already non-zero: tests can check that a note starts exactly at its MIDI timestamp. */
    float nextSample() noexcept
    {
        switch (stage)
        {
            case Stage::idle:
                return 0.0f;

            case Stage::attack:
                level += attackStep;
                if (level >= 1.0f)
                {
                    level = 1.0f;
                    stage = Stage::sustain;
                }
                break;

            case Stage::sustain:
                break;

            case Stage::release:
                level -= releaseStep;
                if (level <= 0.0f)
                {
                    level = 0.0f;
                    stage = Stage::idle;
                    return 0.0f;
                }
                break;
        }

        phase += phaseIncrement;
        if (phase >= 1.0)
            phase -= 1.0;

        return static_cast<float>(std::sin(2.0 * std::numbers::pi * phase)) * level * amplitude;
    }

private:
    enum class Stage
    {
        idle,
        attack,
        sustain,
        release
    };

    Stage stage = Stage::idle;
    int note = -1;
    int channel = 0;
    int outputBus = 0;
    float amplitude = 0.0f;
    double phase = 0.0;
    double phaseIncrement = 0.0;
    float level = 0.0f;
    float attackStep = 1.0f;
    float releaseStep = 1.0f;
    std::uint64_t order = 0;
};
