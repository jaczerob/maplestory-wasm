#include <doctest/doctest.h>

#include "client/Constants.h"
#include "client/Gameplay/Camera.h"

using namespace jrc;

TEST_CASE("Camera clamps large maps at both edges")
{
    Constants::set_viewport_metrics(800, 600, 1);
    Camera camera;
    camera.set_view({0, 1000}, {0, 800});
    camera.set_position({500, 400});

    camera.set_position({0, 400});
    CHECK(camera.position().x() == 0);
    camera.set_position({1000, 400});
    CHECK(camera.position().x() == -200);

    camera.set_position({1000, 0});
    CHECK(camera.position().y() == 0);
    camera.set_position({1000, 800});
    CHECK(camera.position().y() == -200);
}

TEST_CASE("Camera centers bounds shorter than the view, including zero bounds")
{
    Constants::set_viewport_metrics(800, 600, 1);
    Camera camera;
    camera.set_position({0, 0});
    camera.set_view({100, 200}, {50, 150});
    CHECK(camera.position() == Point<int16_t>(250, 200));

    camera.set_view({0, 0}, {0, 0});
    CHECK(camera.position() == Point<int16_t>(400, 300));
}

TEST_CASE("Camera resize clamps both axes without interpolating the old position")
{
    Constants::set_viewport_metrics(800, 600, 1);
    Camera camera;
    camera.set_view({0, 1000}, {0, 1200});
    camera.set_position({1000, 1200});

    Constants::set_viewport_metrics(900, 1200, 1);
    camera.update({1000, 1200});
    CHECK(camera.position() == Point<int16_t>(-200, -133));
    CHECK(camera.position(0.0f) == camera.position());

    Constants::set_viewport_metrics(1920, 1080, 1);
    camera.update({1000, 1200});
    CHECK(camera.position().x() == 34);
    CHECK(camera.position().y() == -148);
    CHECK(camera.position(0.0f) == camera.position());
}

TEST_CASE("Camera edge clamp preserves ordinary follow interpolation")
{
    Constants::set_viewport_metrics(800, 600, 1);
    Camera camera;
    camera.set_view({0, 1000}, {0, 800});
    camera.set_position({402, 300});
    CHECK(camera.position().x() == -2);

    camera.update({0, 300});
    CHECK(camera.position(0.0f).x() == -2);
    CHECK(camera.position(1.0f).x() == 0);
}

TEST_CASE("Camera follow response uses the original 800 by 600 reference")
{
    Camera small_view;
    Camera large_view;
    Constants::set_viewport_metrics(800, 600, 1);
    small_view.set_view({-30000, 30000}, {-30000, 30000});
    small_view.set_position({400, 300});
    small_view.update({500, 300});

    Constants::set_viewport_metrics(1920, 1080, 1);
    large_view.set_view({-30000, 30000}, {-30000, 30000});
    large_view.set_position({533, 300});
    large_view.update({633, 300});

    CHECK(small_view.position().x() == -2);
    CHECK(large_view.position().x() == -2);
}
