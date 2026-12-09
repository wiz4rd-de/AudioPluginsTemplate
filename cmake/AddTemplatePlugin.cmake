# add_template_plugin(<Name>
#     PRODUCT_NAME  "<name shown in hosts>"
#     VERSION       <major.minor.patch>              (default: PROJECT_VERSION)
#     PLUGIN_CODE   <4 chars, exactly one upper case> e.g. Exsy
#     TYPE          instrument | effect | midi_effect
#     SOURCES       <files...>)
#
# One call configures a plugin completely. Vendor data (company, manufacturer code, bundle ID and
# LV2 URI prefix) comes from the top-level CMakeLists.txt and is the same for every plugin.
#
# The bus layout is NOT configured here: it lives in the processor
# (BusesProperties in the constructor + isBusesLayoutSupported()). The TYPE only decides what the
# host is told about MIDI and the plugin category.
#
# <Name> is the CMake target, the C++-friendly identifier and the file name of the binaries.
# Targets created: <Name> (shared code), <Name>_VST3, <Name>_Standalone, <Name>_AU (macOS),
# <Name>_LV2 (Linux), <Name>_CLAP (with TEMPLATE_ENABLE_CLAP).

function(add_template_plugin target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "PRODUCT_NAME;VERSION;PLUGIN_CODE;TYPE" "SOURCES")

    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "add_template_plugin(${target}): unknown arguments: ${ARG_UNPARSED_ARGUMENTS}")
    endif()
    foreach(required PRODUCT_NAME PLUGIN_CODE TYPE SOURCES)
        if(NOT ARG_${required})
            message(FATAL_ERROR "add_template_plugin(${target}): ${required} is required")
        endif()
    endforeach()
    if(NOT ARG_VERSION)
        set(ARG_VERSION "${PROJECT_VERSION}")
    endif()

    # ---- Plugin code: 4 characters, exactly one upper-case letter (AU requirement), unique ------
    string(LENGTH "${ARG_PLUGIN_CODE}" code_length)
    string(REGEX MATCHALL "[A-Z]" upper_chars "${ARG_PLUGIN_CODE}")
    list(LENGTH upper_chars upper_count)
    if(NOT code_length EQUAL 4 OR NOT ARG_PLUGIN_CODE MATCHES "^[A-Za-z0-9]+$" OR NOT upper_count EQUAL 1)
        message(FATAL_ERROR "add_template_plugin(${target}): PLUGIN_CODE '${ARG_PLUGIN_CODE}' must be "
                            "4 letters/digits with exactly one upper-case letter (e.g. 'Mfx1').")
    endif()
    get_property(used_codes GLOBAL PROPERTY TEMPLATE_PLUGIN_CODES)
    if(ARG_PLUGIN_CODE IN_LIST used_codes)
        message(FATAL_ERROR "add_template_plugin(${target}): PLUGIN_CODE '${ARG_PLUGIN_CODE}' is already used")
    endif()
    set_property(GLOBAL APPEND PROPERTY TEMPLATE_PLUGIN_CODES "${ARG_PLUGIN_CODE}")

    # ---- Flags derived from the plugin type ------------------------------------------------------
    if(ARG_TYPE STREQUAL "instrument")
        set(is_synth TRUE)
        set(midi_in TRUE)
        set(midi_out FALSE)
        set(is_midi_effect FALSE)
        set(au_type kAudioUnitType_MusicDevice)  # 'aumu'
        set(vst3_categories Instrument Synth)
        set(clap_features instrument synthesizer stereo)
    elseif(ARG_TYPE STREQUAL "effect")
        set(is_synth FALSE)
        set(midi_in FALSE)
        set(midi_out FALSE)
        set(is_midi_effect FALSE)
        set(au_type kAudioUnitType_Effect)       # 'aufx'
        set(vst3_categories Fx)
        set(clap_features audio-effect stereo mono)
    elseif(ARG_TYPE STREQUAL "midi_effect")
        set(is_synth FALSE)
        set(midi_in TRUE)
        set(midi_out TRUE)
        set(is_midi_effect TRUE)
        set(au_type kAudioUnitType_MIDIProcessor) # 'aumi'
        set(vst3_categories Fx Tools)
        set(clap_features note-effect)
    else()
        message(FATAL_ERROR "add_template_plugin(${target}): TYPE must be instrument, effect or midi_effect")
    endif()

    # ---- Formats ---------------------------------------------------------------------------------
    set(formats VST3 Standalone)
    if(APPLE)
        list(APPEND formats AU)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        list(APPEND formats LV2)
    endif()

    juce_add_plugin(${target}
        PRODUCT_NAME                "${target}"            # file name of the binaries
        PLUGIN_NAME                 "${ARG_PRODUCT_NAME}"  # name shown in hosts
        DESCRIPTION                 "${ARG_PRODUCT_NAME}"
        VERSION                     "${ARG_VERSION}"
        COMPANY_NAME                "${TEMPLATE_COMPANY_NAME}"
        COMPANY_WEBSITE             "${TEMPLATE_COMPANY_WEBSITE}"
        BUNDLE_ID                   "${TEMPLATE_BUNDLE_ID_PREFIX}.${target}"
        PLUGIN_MANUFACTURER_CODE    "${TEMPLATE_MANUFACTURER_CODE}"
        PLUGIN_CODE                 "${ARG_PLUGIN_CODE}"
        FORMATS                     ${formats}
        IS_SYNTH                    ${is_synth}
        NEEDS_MIDI_INPUT            ${midi_in}
        NEEDS_MIDI_OUTPUT           ${midi_out}
        IS_MIDI_EFFECT              ${is_midi_effect}
        AU_MAIN_TYPE                ${au_type}
        VST3_CATEGORIES             ${vst3_categories}
        LV2URI                      "${TEMPLATE_LV2_URI_PREFIX}/${target}"
        LV2_SHARED_LIBRARY_NAME     "${target}"
        MICROPHONE_PERMISSION_ENABLED TRUE   # standalone effects need audio input on macOS
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     ${TEMPLATE_COPY_PLUGIN_AFTER_BUILD})

    target_sources(${target} PRIVATE ${ARG_SOURCES})

    # PUBLIC: format wrappers and test executables must see the same JUCE configuration.
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0)

    target_link_libraries(${target}
        PRIVATE
            template::shared
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags)

    template_enable_warnings(${target})

    if(TEMPLATE_ENABLE_CLAP)
        clap_juce_extensions_plugin(TARGET ${target}
            CLAP_ID "${TEMPLATE_BUNDLE_ID_PREFIX}.${target}"
            CLAP_FEATURES ${clap_features})
    endif()

    set_property(GLOBAL APPEND PROPERTY TEMPLATE_PLUGIN_TARGETS ${target})
    template_add_pluginval_tests(${target})
endfunction()

# template_add_plugin_tests(<Name> SOURCES <files...>)
#
# Creates the Catch2 executable <Name>Tests. It links the plugin's shared-code target, exactly like
# JUCE's own format wrappers do, so tests run the same compiled processor code as the plugins.
function(template_add_plugin_tests plugin)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "SOURCES")
    set(test_target ${plugin}Tests)

    add_executable(${test_target} ${ARG_SOURCES} "${TEMPLATE_TEST_MAIN}")
    target_include_directories(${test_target} SYSTEM PRIVATE
        $<TARGET_PROPERTY:${plugin},INCLUDE_DIRECTORIES>)
    target_link_libraries(${test_target} PRIVATE
        ${plugin}
        template::shared
        template::test_harness
        Catch2::Catch2)
    template_enable_warnings(${test_target})
    template_register_tests(${test_target})
endfunction()
