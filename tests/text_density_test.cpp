#include "client/Graphics/TextDensity.h"

#include <doctest/doctest.h>

TEST_CASE("logical glyph clipping maps to raster atlas pixels")
{
    auto uv = jrc::TextDensity::clipped_uv(0.0f, 10.0f, 2.25f, 8.0f);
    CHECK(uv.first == doctest::Approx(9.0f));
    CHECK(uv.second == doctest::Approx(32.0f));

    auto unclipped = jrc::TextDensity::clipped_uv(0.0f, 10.0f, -3.0f, 15.0f);
    CHECK(unclipped.first == doctest::Approx(0.0f));
    CHECK(unclipped.second == doctest::Approx(40.0f));
}
