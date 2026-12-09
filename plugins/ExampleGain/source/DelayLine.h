#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>

/** Integer-sample delay for a few channels. Memory is reserved in prepare() (message thread);
    setDelay() and processSample() never allocate and are safe on the audio thread. */
class DelayLine
{
public:
    void prepare(int numChannels, int maximumDelaySamples)
    {
        buffer.setSize(numChannels, std::max(1, maximumDelaySamples));
        setDelay(0);
    }

    /** Changes the delay and clears the stored history. */
    void setDelay(int delaySamples) noexcept
    {
        jassert(delaySamples >= 0 && delaySamples <= buffer.getNumSamples());
        delay = std::clamp(delaySamples, 0, buffer.getNumSamples());
        buffer.clear();
        writePosition = 0;
    }

    int getDelay() const noexcept { return delay; }

    /** Returns the sample pushed `delay` samples ago on this channel. Call advance() once after
        all channels of a frame have been processed. */
    float processSample(int channel, float input) noexcept
    {
        if (delay == 0)
            return input;

        auto* data = buffer.getWritePointer(channel);
        const float output = data[writePosition];
        data[writePosition] = input;
        return output;
    }

    void advance() noexcept
    {
        if (delay != 0 && ++writePosition == delay)
            writePosition = 0;
    }

private:
    juce::AudioBuffer<float> buffer;
    int delay = 0;
    int writePosition = 0;
};
