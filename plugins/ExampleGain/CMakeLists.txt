add_template_plugin(ExampleGain
    PRODUCT_NAME "Example Gain"
    VERSION      0.1.0
    PLUGIN_CODE  Exgn
    TYPE         effect
    # Bus layout (mono/stereo main + optional sidechain): see
    # createBusesProperties() and isBusesLayoutSupported() in source/PluginProcessor.cpp
    SOURCES
        source/PluginProcessor.cpp
        source/PluginProcessor.h
        source/DelayLine.h)

if(TEMPLATE_BUILD_TESTS)
    template_add_plugin_tests(ExampleGain SOURCES tests/ExampleGainTests.cpp)
endif()
