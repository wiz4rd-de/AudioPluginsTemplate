#pragma once

// Versioned plugin state on top of juce::AudioProcessorValueTreeState.
//
// The state is stored as XML (AudioProcessor::copyXmlToBinary) whose root element is the APVTS
// state tree plus a "stateVersion" attribute. When an older state is loaded, a migration hook is
// called once per version step before the tree replaces the current state.
//
// Message thread only (getStateInformation / setStateInformation). See docs/FIXED_DECISIONS.md.

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace tmpl
{

/** Attribute of the root tree that holds the state format version. States saved before
    versioning existed have no attribute and count as version 0. */
inline const juce::Identifier stateVersionAttribute { "stateVersion" };

/** Converts `state` from `fromVersion` to `fromVersion + 1`. Called once per step, oldest first. */
using StateMigration = std::function<void(juce::ValueTree& state, int fromVersion)>;

enum class StateLoadResult
{
    loaded,          ///< Same version or migrated from an older one.
    loadedFromNewer, ///< Written by a newer plugin version: known parameters were applied.
    invalidData,     ///< Not a state of this plugin; nothing changed.
};

/** Serialises the APVTS state together with `currentVersion`. */
inline void saveVersionedState(juce::AudioProcessorValueTreeState& apvts, int currentVersion,
                               juce::MemoryBlock& destination)
{
    auto state = apvts.copyState();
    state.setProperty(stateVersionAttribute, currentVersion, nullptr);

    if (const auto xml = state.createXml())
        juce::AudioProcessor::copyXmlToBinary(*xml, destination);
}

/** Restores a state written by saveVersionedState(), migrating older versions first.
    Parameters missing from the stored state are reset to their defaults by the APVTS. */
inline StateLoadResult loadVersionedState(juce::AudioProcessorValueTreeState& apvts, const void* data,
                                          int sizeInBytes, int currentVersion,
                                          const StateMigration& migrate = {})
{
    const auto xml = juce::AudioProcessor::getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr)
        return StateLoadResult::invalidData;

    auto state = juce::ValueTree::fromXml(*xml);
    if (!state.hasType(apvts.state.getType()))
        return StateLoadResult::invalidData;

    const int storedVersion = state.getProperty(stateVersionAttribute, 0);

    for (int version = storedVersion; version < currentVersion; ++version)
        if (migrate)
            migrate(state, version);

    state.setProperty(stateVersionAttribute, currentVersion, nullptr);
    apvts.replaceState(state);

    return storedVersion > currentVersion ? StateLoadResult::loadedFromNewer : StateLoadResult::loaded;
}

} // namespace tmpl
