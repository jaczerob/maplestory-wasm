#pragma once

#include <algorithm>
#include <utility>

namespace jrc
{
    namespace TextDensity
    {
        constexpr float RASTER_SCALE = 4.0f;

        inline std::pair<float, float> clipped_uv(float glyph_top, float glyph_bottom,
            float clip_top, float clip_bottom)
        {
            return {
                std::max(glyph_top, clip_top) * RASTER_SCALE,
                std::min(glyph_bottom, clip_bottom) * RASTER_SCALE
            };
        }
    }
}
