cmake_minimum_required(VERSION 3.25)

project(AudioPluginsTemplate
    VERSION 0.1.0
    DESCRIPTION "Template for JUCE audio plugins (instruments and effects)"
    LANGUAGES C CXX)

# =================================================================================================
# Vendor settings: one place for every plugin in this repository.
#
# Hosts store these values in projects and presets. After the first public release they must
# never change (see docs/FIXED_DECISIONS.md).
# =================================================================================================
set(TEMPLATE_COMPANY_NAME      "Example Audio")
set(TEMPLATE_COMPANY_WEBSITE   "https://example.com")
set(TEMPLATE_BUNDLE_ID_PREFIX  "com.example")                 # -> com.example.<PluginName>
set(TEMPLATE_LV2_URI_PREFIX    "https://example.com/plugins") # -> .../<PluginName>
# Four characters, at least one upper case (Apple reserves all-lower-case codes).
# Register yours at https://developer.apple.com/contact/request/audio-unit (free) to avoid clashes.
set(TEMPLATE_MANUFACTURER_CODE "Xmpl")

set(_template_placeholder_manufacturer_code "Xmpl")
if(TEMPLATE_MANUFACTURER_CODE STREQUAL _template_placeholder_manufacturer_code
   OR TEMPLATE_BUNDLE_ID_PREFIX STREQUAL "com.example")
    message(WARNING
        "\n"
        "  ***************************************************************************\n"
        "  *  PLACEHOLDER VENDOR SETTINGS                                            *\n"
        "  *  TEMPLATE_MANUFACTURER_CODE = '${TEMPLATE_MANUFACTURER_CODE}', bundle IDs = '${TEMPLATE_BUNDLE_ID_PREFIX}.*'\n"
        "  *  Set your own values in the top-level CMakeLists.txt BEFORE releasing   *\n"
        "  *  anything. Hosts store them; changing them later breaks user projects.  *\n"
        "  ***************************************************************************\n")
endif()

string(LENGTH "${TEMPLATE_MANUFACTURER_CODE}" _template_code_length)
if(NOT _template_code_length EQUAL 4 OR NOT TEMPLATE_MANUFACTURER_CODE MATCHES "[A-Z]")
    message(FATAL_ERROR "TEMPLATE_MANUFACTURER_CODE must have 4 characters, at least one upper case")
endif()

# =================================================================================================
# Options
# =================================================================================================
option(TEMPLATE_BUILD_TESTS "Build unit tests and register them with CTest" ${PROJECT_IS_TOP_LEVEL})
option(TEMPLATE_ENABLE_PLUGINVAL "Download pluginval and run it as CTest tests" ON)
option(TEMPLATE_ENABLE_CLAP "Also build CLAP plugins (clap-juce-extensions)" OFF)
option(TEMPLATE_ENABLE_SANITIZERS "Build everything with AddressSanitizer + UBSan (GCC/Clang)" OFF)
set(TEMPLATE_ALIASING_THRESHOLD_DB "-90" CACHE STRING
    "Aliasing tests fail above this level (non-harmonic energy in dB relative to the fundamental)")
option(TEMPLATE_COPY_PLUGIN_AFTER_BUILD "Install plugins into the user plugin folders after building" OFF)

# =================================================================================================
# Global compiler settings
# =================================================================================================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Static MSVC runtime: plugins must not depend on a VC++ redistributable being installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(TEMPLATE_ENABLE_SANITIZERS)
    if(MSVC)
        message(FATAL_ERROR "TEMPLATE_ENABLE_SANITIZERS is only supported with GCC/Clang")
    endif()
    # Applies to everything below, JUCE included, so instrumented and plain code never mix.
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(Versions)
include(Dependencies)
include(CompilerWarnings)

# =================================================================================================
# Dependencies
# =================================================================================================
template_fetch_git(JUCE "https://github.com/juce-framework/JUCE.git" "${TEMPLATE_JUCE_VERSION}"
    PATCHES "${PROJECT_SOURCE_DIR}/cmake/patches/juce-lv2-optional-ports.patch")

if(TEMPLATE_ENABLE_CLAP)
    template_fetch_git(clap-juce-extensions "https://github.com/free-audio/clap-juce-extensions.git"
                       "${TEMPLATE_CLAP_JUCE_EXTENSIONS_VERSION}")
endif()

if(TEMPLATE_BUILD_TESTS)
    enable_testing()
endif()
include(Testing)
include(AddTemplatePlugin)

# =================================================================================================
# Code
# =================================================================================================
add_subdirectory(shared)
add_subdirectory(plugins)
if(TEMPLATE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
