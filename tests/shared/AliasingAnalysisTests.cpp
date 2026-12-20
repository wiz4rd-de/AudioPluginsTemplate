// Tests for the aliasing meter itself (tests/harness/include/tmpl_test/Aliasing.h), on synthetic
// signals with known content. The plugin tests rely on it, so it has to be right first.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <tmpl_test/Aliasing.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace tmpl_test;

namespace
{
constexpr int fftSize = defaultAliasingFftSize;

struct Tone
{
    double frequency;
    double amplitude;
};

std::vector<float> makeTones(double sampleRate, std::initializer_list<Tone> tones)
{
    std::vector<float> samples(fftSize);
    for (int i = 0; i < fftSize; ++i)
    {
        double value = 0.0;
        for (const auto& tone : tones)
            value += tone.amplitude * std::sin(2.0 * std::numbers::pi * tone.frequency * i / sampleRate);
        samples[static_cast<size_t>(i)] = static_cast<float>(value);
    }
    return samples;
}

double dbToGain(double db)
{
    return std::pow(10.0, db / 20.0);
}
} // namespace

TEST_CASE("Aliasing meter: a pure sine has no aliasing", "[aliasing][meter]")
{
    const double sampleRate = GENERATE(44100.0, 48000.0);
    // Coherent and deliberately off-bin frequencies: the window must handle both.
    const double frequency = GENERATE(coherentFrequency(5000.0, 44100.0), 5000.0, 997.0, 15123.4);

    const auto samples = makeTones(sampleRate, { { frequency, 0.9 } });
    const auto result = analyseAliasing(samples.data(), fftSize, sampleRate, frequency);

    CAPTURE(sampleRate, result.describe());
    CHECK(result.aliasingDb < -120.0); // float quantisation only
}

TEST_CASE("Aliasing meter: in-band harmonics and DC are not aliasing", "[aliasing][meter]")
{
    const double sampleRate = 44100.0;
    const double f = 3000.0;
    auto samples = makeTones(sampleRate, { { f, 0.5 }, { 2 * f, 0.1 }, { 3 * f, 0.05 }, { 7 * f, 0.01 } });
    for (auto& s : samples)
        s += 0.2f; // DC offset, as from asymmetric saturation

    const auto result = analyseAliasing(samples.data(), fftSize, sampleRate, f);

    CAPTURE(result.describe());
    CHECK(result.aliasingDb < -120.0);
}

TEST_CASE("Aliasing meter: a folded harmonic is measured at its level and frequency", "[aliasing][meter]")
{
    const double sampleRate = 44100.0;
    const double f = coherentFrequency(5000.0, sampleRate);
    const double aliasLevelDb = GENERATE(-40.0, -60.0, -100.0);
    // The 5th harmonic (25 kHz) folds back to 44.1 kHz - 25 kHz = 19.1 kHz.
    const double folded = sampleRate - 5 * f;

    const auto samples =
        makeTones(sampleRate, { { f, 0.5 }, { 2 * f, 0.1 }, { folded, 0.5 * dbToGain(aliasLevelDb) } });
    const auto result = analyseAliasing(samples.data(), fftSize, sampleRate, f);

    CAPTURE(aliasLevelDb, result.describe());
    CHECK(result.aliasingDb == Catch::Approx(aliasLevelDb).margin(0.5));
    CHECK(result.worstSpurHz == Catch::Approx(folded).margin(sampleRate / fftSize));
}

TEST_CASE("Aliasing meter: a naive hard clipper at 44.1 kHz fails, a pure gain passes", "[aliasing][meter]")
{
    const double sampleRate = 44100.0;
    const double f = coherentFrequency(5000.0, sampleRate);

    auto clipped = makeTones(sampleRate, { { f, 4.0 } });
    for (auto& s : clipped)
        s = std::clamp(s, -1.0f, 1.0f);
    const auto clippedResult = analyseAliasing(clipped.data(), fftSize, sampleRate, f);

    auto scaled = makeTones(sampleRate, { { f, 1.0 } });
    for (auto& s : scaled)
        s *= 0.5f;
    const auto scaledResult = analyseAliasing(scaled.data(), fftSize, sampleRate, f);

    CAPTURE(clippedResult.describe(), scaledResult.describe());
    CHECK(clippedResult.aliasingDb > -40.0);
    CHECK(clippedResult.aliasingDb > aliasingThresholdDb);
    CHECK(scaledResult.aliasingDb < aliasingThresholdDb);
}

TEST_CASE("Aliasing meter: silence is reported as the worst result", "[aliasing][meter]")
{
    const std::vector<float> silence(fftSize, 0.0f);
    const auto result = analyseAliasing(silence.data(), fftSize, 44100.0, 5000.0);
    CHECK(result.aliasingDb > aliasingThresholdDb);
}

TEST_CASE("Aliasing meter: coherent frequencies sit on an odd FFT bin", "[aliasing][meter]")
{
    const double sampleRate = GENERATE(44100.0, 48000.0, 96000.0);
    const double frequency = coherentFrequency(5000.0, sampleRate);
    const double cycles = frequency * fftSize / sampleRate;

    CHECK(cycles == Catch::Approx(std::round(cycles)).margin(1.0e-9));
    CHECK(static_cast<long>(std::round(cycles)) % 2 == 1);
    CHECK(frequency == Catch::Approx(5000.0).margin(1.5 * sampleRate / fftSize)); // round, then odd
}
