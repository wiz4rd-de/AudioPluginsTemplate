#include <catch2/catch_session.hpp>
#include <juce_events/juce_events.h>

int main(int argc, char* argv[])
{
    // Timers, async updates and parameter listeners need a MessageManager, as inside a host.
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    return Catch::Session().run(argc, argv);
}
