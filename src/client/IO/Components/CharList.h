#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace jrc
{
    // How a character list received again (after a channel switch) maps onto the one on screen, by character id.
    namespace CharList
    {
        // Leading characters that kept their place, and so their built looks.
        inline size_t kept(const std::vector<int32_t>& before, const std::vector<int32_t>& after)
        {
            return static_cast<size_t>(std::mismatch(before.begin(), before.end(), after.begin(), after.end()).first -
                before.begin());
        }

        // The selected character where it now stands, else the same index while in range, else the first.
        inline size_t reselect(const std::vector<int32_t>& before, size_t selected, const std::vector<int32_t>& after)
        {
            if (selected < before.size())
            {
                const auto found = std::find(after.begin(), after.end(), before[selected]);
                if (found != after.end()) return static_cast<size_t>(found - after.begin());
            }
            return selected < after.size() ? selected : 0;
        }
    }
}
