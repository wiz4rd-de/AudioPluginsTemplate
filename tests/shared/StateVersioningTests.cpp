#include <catch2/catch_test_macros.hpp>
#include <tmpl/StateVersioning.h>
#include <tmpl_test/OfflineRenderer.h>

#include <vector>

namespace
{
/** Minimal processor with an APVTS, so the state helpers can be tested on their own. */
class StateTestProcessor final : public juce::AudioProcessor
{
public:
    StateTestProcessor()
        : apvts(
              *this, nullptr, "StateTest",
              { std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { "level", 1 }, "Level",
                                                            juce::NormalisableRange<float>(0.0f, 10.0f),
                                                            1.0f),
                std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "flag", 2 }, "Flag", false) })
    {
    }

    juce::AudioProcessorValueTreeState apvts;

    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "StateTest"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    float level() const { return apvts.getRawParameterValue("level")->load(); }
    bool flag() const { return apvts.getRawParameterValue("flag")->load() >= 0.5f; }
};

tmpl::StateLoadResult load(StateTestProcessor& processor, const juce::MemoryBlock& block, int currentVersion,
                           const tmpl::StateMigration& migrate = {})
{
    return tmpl::loadVersionedState(processor.apvts, block.getData(), static_cast<int>(block.getSize()),
                                    currentVersion, migrate);
}
} // namespace

TEST_CASE("StateVersioning: save writes the version, load restores the parameters", "[shared][state]")
{
    StateTestProcessor original;
    tmpl_test::setParameter(original, "level", 7.5f);
    tmpl_test::setParameter(original, "flag", 1.0f);

    juce::MemoryBlock block;
    tmpl::saveVersionedState(original.apvts, 3, block);

    const auto xml =
        juce::AudioProcessor::getXmlFromBinary(block.getData(), static_cast<int>(block.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("stateVersion") == 3);

    StateTestProcessor restored;
    CHECK(load(restored, block, 3) == tmpl::StateLoadResult::loaded);
    CHECK(restored.level() == 7.5f);
    CHECK(restored.flag());
}

TEST_CASE("StateVersioning: migrations run once per version step, oldest first", "[shared][state]")
{
    // Version 0 (no attribute) stored "level" in tenths; version 1 changed it to plain units,
    // version 2 added "flag" with default false, version 3 changed nothing.
    const auto old = tmpl_test::stateFromXml(R"(<StateTest><PARAM id="level" value="0.5"/></StateTest>)");

    std::vector<int> steps;
    const tmpl::StateMigration migrate = [&steps](juce::ValueTree& state, int fromVersion)
    {
        steps.push_back(fromVersion);
        if (fromVersion == 0)
        {
            auto level = state.getChildWithProperty("id", "level");
            level.setProperty("value", static_cast<float>(level.getProperty("value")) * 10.0f, nullptr);
        }
    };

    StateTestProcessor processor;
    tmpl_test::setParameter(processor, "flag", 1.0f);
    CHECK(load(processor, old, 3, migrate) == tmpl::StateLoadResult::loaded);

    CHECK(steps == std::vector<int> { 0, 1, 2 });
    CHECK(processor.level() == 5.0f);
    CHECK_FALSE(processor.flag()); // missing in the old state -> default
}

TEST_CASE("StateVersioning: a state from a newer version loads what it can", "[shared][state]")
{
    const auto newer = tmpl_test::stateFromXml(R"(<StateTest stateVersion="9">
                                                    <PARAM id="level" value="2.0"/>
                                                    <PARAM id="addedInVersion9" value="1.0"/>
                                                  </StateTest>)");
    StateTestProcessor processor;
    bool migrated = false;
    const auto result = load(processor, newer, 3, [&migrated](juce::ValueTree&, int) { migrated = true; });

    CHECK(result == tmpl::StateLoadResult::loadedFromNewer);
    CHECK_FALSE(migrated);
    CHECK(processor.level() == 2.0f);
}

TEST_CASE("StateVersioning: foreign or broken data changes nothing", "[shared][state]")
{
    StateTestProcessor processor;
    tmpl_test::setParameter(processor, "level", 4.0f);

    const auto foreign =
        tmpl_test::stateFromXml(R"(<OtherPlugin><PARAM id="level" value="9.0"/></OtherPlugin>)");
    CHECK(load(processor, foreign, 1) == tmpl::StateLoadResult::invalidData);

    juce::MemoryBlock garbage("not a state", 11);
    CHECK(load(processor, garbage, 1) == tmpl::StateLoadResult::invalidData);
    CHECK(load(processor, {}, 1) == tmpl::StateLoadResult::invalidData);

    CHECK(processor.level() == 4.0f);
}
