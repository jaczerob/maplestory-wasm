#pragma once

#include "client/Graphics/ScreenTransform.h"
#include "client/Template/Rectangle.h"
#include "nlnx/bitmap.hpp"
#include <cmath>
#include <string>
#include <vector>

namespace test_support
{
    struct Draw
    {
        nl::bitmap bitmap;
        jrc::Rectangle<int16_t> bounds;
        float opacity = 1.0f;
        int source_top = 0;
        int source_bottom = 0;
        int source_left = 0;
        int source_right = 0;
    };
    inline std::vector<Draw> draws;
    // The draw transform set through jrc::set_draw_transform (test_rgba_stub); captured bounds apply it.
    inline jrc::ScreenTransform transform;

    inline jrc::Rectangle<int16_t> transformed(const jrc::Rectangle<int16_t>& rect)
    {
        const auto round = [](float value) { return static_cast<int16_t>(std::lround(value)); };
        return {round(transform.apply_x(rect.l())), round(transform.apply_x(rect.r())),
            round(transform.apply_y(rect.t())), round(transform.apply_y(rect.b()))};
    }

    void snapshot(const std::string& path, int width, int height, uint8_t background = 235);
}
