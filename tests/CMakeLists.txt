# Offline-render harness (header-only, used by every <Plugin>Tests executable)
add_library(template_test_harness INTERFACE)
add_library(template::test_harness ALIAS template_test_harness)
target_include_directories(template_test_harness INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/harness/include")
# Default limit for the aliasing tests (tmpl_test::aliasingThresholdDb, see harness/.../Aliasing.h).
target_compile_definitions(template_test_harness INTERFACE
    TMPL_ALIASING_THRESHOLD_DB=${TEMPLATE_ALIASING_THRESHOLD_DB})

# Tests for shared/. They need a JUCE build of their own (console app, no plugin wrapper).
juce_add_console_app(TemplateSharedTests PRODUCT_NAME "TemplateSharedTests")
target_sources(TemplateSharedTests PRIVATE
    shared/StateVersioningTests.cpp
    shared/SpscQueueTests.cpp
    shared/AliasingAnalysisTests.cpp
    "${TEMPLATE_TEST_MAIN}")
target_compile_definitions(TemplateSharedTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(TemplateSharedTests PRIVATE
    template::shared
    template::test_harness
    juce::juce_audio_processors
    juce::juce_recommended_config_flags
    Catch2::Catch2)
template_enable_warnings(TemplateSharedTests)
template_register_tests(TemplateSharedTests)
