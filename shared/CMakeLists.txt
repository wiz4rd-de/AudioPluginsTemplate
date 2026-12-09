# Small header-only helper library used by the plugins (no framework).
#
# Header-only on purpose: every consumer already compiles JUCE with its own plugin-specific
# configuration, so a separately compiled library would need a second, matching JUCE build.
add_library(template_shared INTERFACE)
add_library(template::shared ALIAS template_shared)
target_include_directories(template_shared INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(template_shared INTERFACE cxx_std_20)
