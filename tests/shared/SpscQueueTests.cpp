#include <catch2/catch_test_macros.hpp>
#include <tmpl/Realtime.h>

#include <thread>

TEST_CASE("SpscQueue: FIFO order and fixed capacity", "[shared][realtime]")
{
    tmpl::SpscQueue<int, 4> queue;
    int value = 0;

    CHECK_FALSE(queue.pop(value));

    for (int i = 0; i < 4; ++i)
        CHECK(queue.push(i));
    CHECK_FALSE(queue.push(99)); // full: push fails instead of allocating
    CHECK(queue.getNumReady() == 4);

    for (int i = 0; i < 4; ++i)
    {
        REQUIRE(queue.pop(value));
        CHECK(value == i);
    }
    CHECK_FALSE(queue.pop(value));
}

TEST_CASE("SpscQueue: one producer and one consumer thread", "[shared][realtime]")
{
    constexpr int count = 200000;
    tmpl::SpscQueue<int, 64> queue;

    std::thread producer(
        [&queue]
        {
            for (int i = 0; i < count;)
                if (queue.push(i))
                    ++i;
                else
                    std::this_thread::yield();
        });

    int expected = 0;
    bool inOrder = true;
    while (expected < count)
    {
        int value = -1;
        if (queue.pop(value))
        {
            inOrder = inOrder && value == expected;
            ++expected;
        }
        else
        {
            std::this_thread::yield();
        }
    }
    producer.join();

    CHECK(inOrder);
    CHECK(queue.getNumReady() == 0);
}
