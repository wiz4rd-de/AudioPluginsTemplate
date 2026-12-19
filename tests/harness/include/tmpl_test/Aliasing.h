#pragma once

// Aliasing measurement: render a pure tone through a processor, FFT the output and compare the
// energy that is neither the fundamental nor one of its (in-band) harmonics with the fundamental.
//
//   const auto result = tmpl_test::measureEffectAliasing(processor, layout, 44100.0, 5000.0);
//   CHECK(result.aliasingDb < tmpl_test::aliasingThresholdDb);
//
// Real harmonics of a nonlinearity sit at k * f. Harmonics above Nyquist fold back to frequencies
// that are not multiples of f, so everything that is not k * f (or DC) counts as aliasing. Noise,
// hum or intermodulation also count: for a deterministic plugin that is what you want to catch.

#include "OfflineRenderer.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef TMPL_ALIASING_THRESHOLD_DB
#define TMPL_ALIASING_THRESHOLD_DB -90.0
#endif

namespace tmpl_test
{

/** Default limit in dB relative to the fundamental. Set it for the whole repository with the CMake
    cache variable TEMPLATE_ALIASING_THRESHOLD_DB, or pass a value of your own in a test. */
inline constexpr double aliasingThresholdDb = TMPL_ALIASING_THRESHOLD_DB;

/** 2^14 samples: 2.7 Hz per bin at 44.1 kHz, fine enough to separate aliases from harmonics. */
inline constexpr int defaultAliasingFftSize = 16384;

struct AliasingResult
{
    double fundamentalHz = 0.0;
    /** Total non-harmonic power relative to the fundamental, in dB. Lower is better. */
    double aliasingDb = 0.0;
    /** Strongest single non-harmonic component, relative to the fundamental. */
    double worstSpurDb = 0.0;
    double worstSpurHz = 0.0;
    /** Output channel the result belongs to (the worst one when several are measured). */
    int channel = 0;

    std::string describe() const
    {
        std::ostringstream text;
        text.precision(1);
        text << std::fixed << "aliasing " << aliasingDb << " dB (channel " << channel << ", fundamental "
             << fundamentalHz << " Hz, worst spur " << worstSpurDb << " dB at " << worstSpurHz << " Hz)";
        return text.str();
    }
};

namespace detail
{
/** In-place iterative radix-2 FFT. Double precision, so the analysis floor (~ -250 dB) is far below
    anything float audio can produce. */
inline void fft(std::vector<std::complex<double>>& data)
{
    const size_t n = data.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(data[i], data[j]);
    }
    for (size_t length = 2; length <= n; length <<= 1)
    {
        const double angle = -2.0 * std::numbers::pi / static_cast<double>(length);
        for (size_t start = 0; start < n; start += length)
            for (size_t k = 0; k < length / 2; ++k)
            {
                const auto w = std::polar(1.0, angle * static_cast<double>(k));
                const auto a = data[start + k];
                const auto b = data[start + k + length / 2] * w;
                data[start + k] = a + b;
                data[start + k + length / 2] = a - b;
            }
    }
}

/** 7-term Blackman-Harris: side lobes below -180 dB, so leakage of a loud fundamental can never be
    mistaken for aliasing, even when the tone does not sit exactly on an FFT bin. */
inline double blackmanHarris7(int i, int n)
{
    static constexpr double a[] = { 0.27105140069342, 0.43329793923448, 0.21812299954311, 0.06592544638803,
                                    0.01081174209837, 0.00077658482522, 0.00001388721735 };
    const double x = 2.0 * std::numbers::pi * i / n;
    double w = 0.0;
    for (int k = 0; k < 7; ++k)
        w += ((k % 2 == 0) ? a[k] : -a[k]) * std::cos(k * x);
    return w;
}

/** Bins on either side of a tone that belong to it (main lobe of the window is +-7 bins). */
inline constexpr int toneHalfWidthBins = 8;

inline double toDb(double powerRatio)
{
    return 10.0 * std::log10(std::max(powerRatio, 1.0e-30));
}
} // namespace detail

/** The frequency closest to `targetHz` that completes an odd number of periods in `fftSize`
    samples. On such a frequency the tone falls exactly on one FFT bin, and folded harmonics can
    never land on an in-band harmonic. */
inline double coherentFrequency(double targetHz, double sampleRate, int fftSize = defaultAliasingFftSize)
{
    auto cycles = static_cast<int>(std::round(targetHz * fftSize / sampleRate));
    if (cycles % 2 == 0)
        ++cycles;
    return cycles * sampleRate / fftSize;
}

/** Analyses `fftSize` samples (a power of two) of a steady tone with the given fundamental. */
inline AliasingResult analyseAliasing(const float* samples, int fftSize, double sampleRate,
                                      double fundamentalHz)
{
    if (fftSize < 1024 || (fftSize & (fftSize - 1)) != 0)
        throw std::invalid_argument("fftSize must be a power of two >= 1024");
    if (fundamentalHz <= 0.0 || fundamentalHz >= sampleRate / 2)
        throw std::invalid_argument("fundamental must lie between 0 Hz and Nyquist");

    std::vector<std::complex<double>> spectrum(static_cast<size_t>(fftSize));
    for (int i = 0; i < fftSize; ++i)
        spectrum[static_cast<size_t>(i)] = samples[i] * detail::blackmanHarris7(i, fftSize);
    detail::fft(spectrum);

    const int numBins = fftSize / 2 + 1;
    const double binHz = sampleRate / fftSize;
    const int width = detail::toneHalfWidthBins;

    // Every bin near DC, the fundamental or an in-band harmonic is "wanted".
    std::vector<bool> harmonic(static_cast<size_t>(numBins), false);
    for (int k = 0; k * fundamentalHz < sampleRate / 2; ++k)
    {
        const auto centre = static_cast<int>(std::round(k * fundamentalHz / binHz));
        for (int b = std::max(0, centre - width); b <= std::min(numBins - 1, centre + width); ++b)
            harmonic[static_cast<size_t>(b)] = true;
    }

    const auto fundamentalBin = static_cast<int>(std::round(fundamentalHz / binHz));
    double fundamentalPower = 0.0;
    for (int b = std::max(0, fundamentalBin - width); b <= std::min(numBins - 1, fundamentalBin + width); ++b)
        fundamentalPower += std::norm(spectrum[static_cast<size_t>(b)]);

    AliasingResult result;
    result.fundamentalHz = fundamentalHz;
    if (fundamentalPower <= 0.0)
    {
        // No fundamental at all (silence or a broken render): report the worst possible result.
        result.aliasingDb = result.worstSpurDb = std::numeric_limits<double>::infinity();
        return result;
    }

    double aliasPower = 0.0;
    double worstPower = 0.0;
    int worstBin = 0;
    for (int b = 0; b < numBins; ++b)
    {
        if (harmonic[static_cast<size_t>(b)])
            continue;
        const double power = std::norm(spectrum[static_cast<size_t>(b)]);
        aliasPower += power;
        if (power > worstPower)
        {
            worstPower = power;
            worstBin = b;
        }
    }

    result.aliasingDb = detail::toDb(aliasPower / fundamentalPower);
    result.worstSpurDb = detail::toDb(worstPower / fundamentalPower);
    result.worstSpurHz = worstBin * binHz;
    return result;
}

/** Measures every main output channel, from `start` on, and returns the worst one. */
inline AliasingResult analyseAliasing(const juce::AudioBuffer<float>& output, int numChannels, int start,
                                      int fftSize, double sampleRate, double fundamentalHz)
{
    if (start + fftSize > output.getNumSamples())
        throw std::invalid_argument("output is too short for the analysis window");

    AliasingResult worst;
    worst.aliasingDb = -std::numeric_limits<double>::infinity();
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto result = analyseAliasing(output.getReadPointer(ch, start), fftSize, sampleRate, fundamentalHz);
        result.channel = ch;
        if (result.aliasingDb > worst.aliasingDb)
            worst = result;
    }
    return worst;
}

/** Effects: feeds a sine of `amplitude` (linear, 1.0 = 0 dBFS) near `targetHz` into every main input
    channel (sidechains stay silent) and measures the main outputs once the processor has settled.
    Set parameters (drive, oversampling, ...) on the processor before calling. */
inline AliasingResult measureEffectAliasing(juce::AudioProcessor& processor,
                                            const juce::AudioProcessor::BusesLayout& layout,
                                            double sampleRate, double targetHz, float amplitude = 1.0f,
                                            int fftSize = defaultAliasingFftSize, double settleSeconds = 0.25)
{
    OfflineRenderer renderer(processor, layout, sampleRate, { 512 });
    const double frequency = coherentFrequency(targetHz, sampleRate, fftSize);
    const int start = processor.getLatencySamples() + static_cast<int>(settleSeconds * sampleRate);
    const int numSamples = start + fftSize;

    juce::AudioBuffer<float> input(processor.getTotalNumInputChannels(), numSamples);
    input.clear();
    for (int ch = 0; ch < processor.getMainBusNumInputChannels(); ++ch)
        for (int i = 0; i < numSamples; ++i)
            input.setSample(ch, i,
                            amplitude * static_cast<float>(
                                            std::sin(2.0 * std::numbers::pi * frequency * i / sampleRate)));

    const auto output = renderer.render(input, {}, numSamples);
    return analyseAliasing(output, processor.getMainBusNumOutputChannels(), start, fftSize, sampleRate,
                           frequency);
}

/** Instruments: holds `midiNote` and measures the main outputs after `settleSeconds` (raise it
    for slow attacks). The fundamental is the equal-tempered note frequency (A4 = 440 Hz); pass
    `fundamentalHz` if the instrument is tuned differently. */
inline AliasingResult measureInstrumentAliasing(juce::AudioProcessor& processor,
                                                const juce::AudioProcessor::BusesLayout& layout,
                                                double sampleRate, int midiNote, float velocity = 0.8f,
                                                int fftSize = defaultAliasingFftSize,
                                                double settleSeconds = 0.25, double fundamentalHz = 0.0)
{
    if (fundamentalHz <= 0.0)
        fundamentalHz = juce::MidiMessage::getMidiNoteInHertz(midiNote);

    OfflineRenderer renderer(processor, layout, sampleRate, { 512 });
    const int start = processor.getLatencySamples() + static_cast<int>(settleSeconds * sampleRate);
    const int numSamples = start + fftSize;

    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, midiNote, velocity), 0);

    const auto output = renderer.render({}, midi, numSamples);
    return analyseAliasing(output, processor.getMainBusNumOutputChannels(), start, fftSize, sampleRate,
                           fundamentalHz);
}

} // namespace tmpl_test
