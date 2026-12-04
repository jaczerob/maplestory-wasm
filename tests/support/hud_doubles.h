#pragma once

#include "client/Graphics/Color.h"
#include "client/IO/Keyboard.h"
#include "client/IO/Components/UIIcons.h"
#include "client/Template/Rectangle.h"

#include <algorithm>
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
    // Draw positions matching drawn_text, recorded by the hud_doubles Text.
    inline std::vector<jrc::Point<int16_t>> text_positions;
    // Draw scales matching drawn_text.
    inline std::vector<float> text_scales;
    // Text::Alignment of each drawn_text entry.
    inline std::vector<int> text_alignments;
    // Tooltip requests as "skill:<id>:<level>", "item:<id>", "text:<text>", or "clear".
    inline std::vector<std::string> tooltips;
    inline std::vector<std::pair<uint8_t, jrc::Keyboard::Mapping>> bound_quickslots;
    inline std::set<int32_t> hp_potions;
    inline std::set<int32_t> mp_potions;
    inline uint64_t cursor_press_id = 1;
    // Sound::Name of every played sound.
    inline std::vector<size_t> played_sounds;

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
            text_positions.clear();
            text_scales.clear();
            text_alignments.clear();
            tooltips.clear();
            bound_quickslots.clear();
            hp_potions.clear();
            mp_potions.clear();
            cursor_press_id = 1;
            played_sounds.clear();
        }
    };

    // True when rgba_draws holds glyph as UIIcons::draw_glyph(glyph, bounds) draws it. Links UIIcons.cpp.
    inline bool drew_glyph(jrc::UIIcons::Glyph glyph, const jrc::Rectangle<int16_t>& bounds)
    {
        const auto before = rgba_draws;
        jrc::UIIcons::draw_glyph(glyph, bounds);
        if (rgba_draws.size() == before.size()) return false;
        const auto expected = rgba_draws.back();
        rgba_draws = before;
        return std::any_of(before.begin(), before.end(), [&](const RgbaDraw& draw) {
            return draw.id == expected.id && draw.bounds == expected.bounds;
        });
    }
}
