#include <doctest/doctest.h>

#include "client/IO/InputQueue.h"

#include <string>
#include <stdexcept>
#include <vector>

using jrc::InputQueue;

TEST_CASE("Queued browser input dispatches in order only when drained")
{
    InputQueue input;
    std::vector<std::string> dispatched;

    input.push([&] { dispatched.push_back("key down"); });
    input.push([&] { dispatched.push_back("key up"); });
    input.push([&] { dispatched.push_back("cursor"); });

    CHECK(dispatched.empty());
    input.drain();
    CHECK((dispatched == std::vector<std::string>{"key down", "key up", "cursor"}));

    input.drain();
    CHECK(dispatched.size() == 3);
}

TEST_CASE("Interrupted input dispatch does not replay the consumed event")
{
    InputQueue input;
    std::vector<int> dispatched;
    input.push([&] {
        dispatched.push_back(1);
        throw std::runtime_error("interrupted");
    });
    input.push([&] { dispatched.push_back(2); });

    CHECK_THROWS_AS(input.drain(), std::runtime_error);
    CHECK((dispatched == std::vector<int>{1}));
    input.drain();
    CHECK((dispatched == std::vector<int>{1, 2}));
}

TEST_CASE("Input queued during dispatch follows already queued events")
{
    InputQueue input;
    std::vector<int> dispatched;

    input.push([&] {
        dispatched.push_back(1);
        input.push([&] { dispatched.push_back(3); });
    });
    input.push([&] { dispatched.push_back(2); });

    input.drain();
    CHECK((dispatched == std::vector<int>{1, 2, 3}));
    input.drain();
    CHECK(dispatched.size() == 3);
}
