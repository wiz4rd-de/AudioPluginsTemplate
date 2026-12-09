add_template_plugin(ExampleSynth
    PRODUCT_NAME "Example Synth"
    VERSION      0.1.0
    PLUGIN_CODE  Exsy
    TYPE         instrument
    # Bus layout (stereo main + 2 optional stereo aux outputs): see
    # createBusesProperties() and isBusesLayoutSupported() in source/PluginProcessor.cpp
    SOURCES
        source/PluginProcessor.cpp
        source/PluginProcessor.h
        source/Voice.h)

if(TEMPLATE_BUILD_TESTS)
    template_add_plugin_tests(ExampleSynth SOURCES tests/ExampleSynthTests.cpp)
endif()
