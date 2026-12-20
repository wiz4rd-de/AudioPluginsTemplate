# Pinned versions. This file is the single place where they are set.
#
# JUCE, Catch2, pluginval and clap-juce-extensions are pinned by AudioPluginsCore
# (its cmake/CoreVersions.cmake). Moving to a newer core release moves them too.

# AudioPluginsCore release tag (https://github.com/wiz4rd-de/AudioPluginsCore/releases).
# Use a tag, not a branch: the checkout is cached in .cache/deps/ by this name.
set(TEMPLATE_CORE_REPOSITORY "https://github.com/wiz4rd-de/AudioPluginsCore.git")
set(TEMPLATE_CORE_VERSION "v1.0.0")
