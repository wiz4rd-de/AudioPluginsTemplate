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
# AudioPluginsCore: options, compiler settings, JUCE + test dependencies, add_template_plugin(),
# the test harness and the shared helpers. Pinned in cmake/Versions.cmake.
# =================================================================================================
include(cmake/Versions.cmake)
include(cmake/FetchCore.cmake)
include("${TEMPLATE_CORE_DIR}/cmake/TemplateCore.cmake")

# =================================================================================================
# Code
# =================================================================================================
add_subdirectory(plugins)
