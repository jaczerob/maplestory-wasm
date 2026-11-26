#include "support/hud_doubles.h"

#include "client/Graphics/RgbaTexture.h"

namespace jrc
{
    // Records UIStyle shapes for asset tests that do not link GraphicsGL's RGBA path.
    void draw_rgba(size_t id, int16_t width, int16_t height, const uint8_t*,
        const Rectangle<int16_t>& rect, const Color& color)
    {
        test_support::rgba_draws.push_back({id, width, height, rect, color});
    }
}
