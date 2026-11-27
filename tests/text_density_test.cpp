#include "client/Graphics/TextDensity.h"

#include <doctest/doctest.h>

TEST_CASE("logical glyph clipping maps to raster atlas pixels")
{
    // The raster covers the 3x in-game zoom gain at the 2x density cap.
    static_assert(jrc::TextDensity::RASTER_SCALE == 6.0f);
    auto uv = jrc::TextDensity::clipped_uv(0.0f, 10.0f, 2.25f, 8.0f);
    CHECK(uv.first == doctest::Approx(13.5f));
    CHECK(uv.second == doctest::Approx(48.0f));

    auto unclipped = jrc::TextDensity::clipped_uv(0.0f, 10.0f, -3.0f, 15.0f);
    CHECK(unclipped.first == doctest::Approx(0.0f));
    CHECK(unclipped.second == doctest::Approx(60.0f));
}
