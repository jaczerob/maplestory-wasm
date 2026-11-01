#pragma once

#include <deque>
#include <functional>
#include <utility>

namespace jrc
{
    class InputQueue
    {
    public:
        void push(std::function<void()> input)
        {
            inputs.push_back(std::move(input));
        }

        void drain()
        {
            while (!inputs.empty())
            {
                auto input = std::move(inputs.front());
                // Asset loading can suspend dispatch; consume the event before it starts.
                inputs.pop_front();
                input();
            }
        }

    private:
        std::deque<std::function<void()>> inputs;
    };
}
