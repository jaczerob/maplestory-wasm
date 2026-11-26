#pragma once

#include "client/Graphics/Color.h"
#include "client/IO/Keyboard.h"
#include "client/Template/Rectangle.h"

#include <cstdint>
#include <set>
#include <string>
#include <tuple>
#include <vector>

// Doubles for HUD unit tests: graphics, NX data, and the UI singleton boundary.
namespace test_support
{
    struct RgbaDraw
    {
        size_t id;
        int16_t width;
        int16_t height;
        jrc::Rectangle<int16_t> bounds;
        jrc::Color color;
    };
    using SentAction = std::tuple<jrc::KeyType::Id, int32_t, bool>;

    inline std::vector<RgbaDraw> rgba_draws;
    inline std::vector<SentAction> sent_actions;
    inline std::vector<std::string> drawn_text;
    // Tooltip requests as "skill:<id>:<level>", "item:<id>", or "clear".
    inline std::vector<std::string> tooltips;
    inline std::vector<std::pair<uint8_t, jrc::Keyboard::Mapping>> bound_quickslots;
    inline std::set<int32_t> hp_potions;
    inline std::set<int32_t> mp_potions;
    inline uint64_t cursor_press_id = 1;

    // Clears every recorder and data table; tests construct one per case.
    struct HudFixture
    {
        HudFixture() { reset(); }
        ~HudFixture() { reset(); }
        HudFixture(const HudFixture&) = delete;
        HudFixture& operator=(const HudFixture&) = delete;

        static void reset()
        {
            rgba_draws.clear();
            sent_actions.clear();
            drawn_text.clear();
            tooltips.clear();
            bound_quickslots.clear();
            hp_potions.clear();
            mp_potions.clear();
            cursor_press_id = 1;
        }
    };
}
