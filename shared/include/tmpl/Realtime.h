#pragma once

// Helpers for code that runs on the audio thread. Rules: docs/REALTIME_RULES.md
// (no allocation, no locks, no file or console I/O, no waiting on other threads).

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <type_traits>

namespace tmpl
{

/** Looks up a parameter of a known type. Call once on the message thread (e.g. in the processor
    constructor) and keep the reference: the APVTS owns the parameter for the processor's lifetime.
    On the audio thread, read it with `param.get()`, which is a lock-free atomic load. */
template <typename ParameterType>
ParameterType& getParameter(juce::AudioProcessorValueTreeState& apvts, const juce::ParameterID& id)
{
    auto* parameter = dynamic_cast<ParameterType*>(apvts.getParameter(id.getParamID()));
    jassert(parameter != nullptr); // wrong ID or wrong parameter type
    return *parameter;
}

/** Lock-free single-producer/single-consumer queue built on juce::AbstractFifo.

    Exactly one thread may push and exactly one other thread may pop. Storage is allocated once,
    inside the object, so push() and pop() never allocate, lock or block. If the queue is full,
    push() fails and the caller decides what to drop.

    T must be trivially copyable: copying it must not allocate (juce::MidiMessage does for SysEx,
    so pass raw bytes instead). */
template <typename T, int Capacity>
class SpscQueue
{
    static_assert(std::is_trivially_copyable_v<T>, "SpscQueue elements must be trivially copyable");
    static_assert(Capacity > 0);

public:
    /** Producer thread only. Returns false if the queue is full. */
    bool push(const T& item) noexcept
    {
        const auto scope = fifo.write(1);
        if (scope.blockSize1 == 0)
            return false;
        storage[static_cast<size_t>(scope.startIndex1)] = item;
        return true;
    }

    /** Consumer thread only. Returns false if the queue is empty. */
    bool pop(T& item) noexcept
    {
        const auto scope = fifo.read(1);
        if (scope.blockSize1 == 0)
            return false;
        item = storage[static_cast<size_t>(scope.startIndex1)];
        return true;
    }

    /** Approximate when the other thread is active. */
    int getNumReady() const noexcept { return fifo.getNumReady(); }

    static constexpr int capacity() noexcept { return Capacity; }

private:
    // AbstractFifo keeps one slot free to tell "full" from "empty".
    juce::AbstractFifo fifo { Capacity + 1 };
    std::array<T, static_cast<size_t>(Capacity + 1)> storage {};
};

} // namespace tmpl
