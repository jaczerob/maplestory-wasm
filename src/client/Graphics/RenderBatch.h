#pragma once

#include <algorithm>
#include <cstddef>

namespace jrc::RenderBatch
{
    constexpr size_t MAX_QUADS = 16384;

    enum class Space { WORLD, UI, FADE };

    struct Batch
    {
        size_t first;
        size_t count;
        Space space;
    };

    template <typename Submit>
    void each(size_t world_end, size_t total, bool fade, Submit submit)
    {
        size_t content_end = total - (fade && total ? 1 : 0);
        size_t boundary = std::min(world_end, content_end);
        auto span = [&](size_t first, size_t end, Space space) {
            while (first < end)
            {
                size_t count = std::min(MAX_QUADS, end - first);
                submit(Batch{first, count, space});
                first += count;
            }
        };

        span(0, boundary, Space::WORLD);
        span(boundary, content_end, Space::UI);
        if (fade && total)
            submit(Batch{content_end, 1, Space::FADE});
    }
}
