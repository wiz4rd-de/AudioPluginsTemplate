# Fetches AudioPluginsCore at TEMPLATE_CORE_VERSION (cmake/Versions.cmake) and sets TEMPLATE_CORE_DIR.
#
# The checkout lives in the dependency cache (.cache/deps/AudioPluginsCore-<tag>/), next to JUCE and
# Catch2, and is reused by every build directory.
#
# Working on the core itself: point at a local checkout instead of the pinned tag, either with
#   cmake --preset linux-debug -DTEMPLATE_CORE_SOURCE_DIR=/path/to/AudioPluginsCore
# or with the environment variable of the same name (also passed through by scripts/docker-build.sh).

include(FetchContent)

set(_template_default_deps_cache "$ENV{TEMPLATE_DEPS_CACHE_DIR}")
if(NOT _template_default_deps_cache)
    set(_template_default_deps_cache "${PROJECT_SOURCE_DIR}/.cache/deps")
endif()
set(TEMPLATE_DEPS_CACHE_DIR "${_template_default_deps_cache}" CACHE PATH
    "Download cache for third-party sources, shared between build directories")

set(TEMPLATE_CORE_SOURCE_DIR "$ENV{TEMPLATE_CORE_SOURCE_DIR}" CACHE PATH
    "Use this AudioPluginsCore checkout instead of fetching TEMPLATE_CORE_VERSION")

if(TEMPLATE_CORE_SOURCE_DIR)
    get_filename_component(TEMPLATE_CORE_DIR "${TEMPLATE_CORE_SOURCE_DIR}" ABSOLUTE)
    message(STATUS "AudioPluginsCore: local checkout ${TEMPLATE_CORE_DIR} (TEMPLATE_CORE_SOURCE_DIR)")
else()
    set(_core_src "${TEMPLATE_DEPS_CACHE_DIR}/AudioPluginsCore-${TEMPLATE_CORE_VERSION}")
    if(EXISTS "${_core_src}/.template-fetch-complete")
        set(FETCHCONTENT_SOURCE_DIR_AUDIOPLUGINSCORE "${_core_src}")
    else()
        message(STATUS "Fetching AudioPluginsCore ${TEMPLATE_CORE_VERSION} into ${_core_src}")
    endif()
    # SOURCE_SUBDIR points at a directory that does not exist, so FetchContent only downloads the
    # core and does not add_subdirectory() it: the plugin repository includes TemplateCore.cmake.
    FetchContent_Declare(AudioPluginsCore
        GIT_REPOSITORY "${TEMPLATE_CORE_REPOSITORY}"
        GIT_TAG        "${TEMPLATE_CORE_VERSION}"
        GIT_SHALLOW    TRUE
        SOURCE_DIR     "${_core_src}"
        SOURCE_SUBDIR  "not-a-subproject")
    FetchContent_MakeAvailable(AudioPluginsCore)
    file(TOUCH "${_core_src}/.template-fetch-complete")
    set(TEMPLATE_CORE_DIR "${_core_src}")
endif()

if(NOT EXISTS "${TEMPLATE_CORE_DIR}/cmake/TemplateCore.cmake")
    message(FATAL_ERROR "${TEMPLATE_CORE_DIR} is not an AudioPluginsCore checkout")
endif()
