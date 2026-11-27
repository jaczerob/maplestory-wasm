//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "PanelControls.h"

#include "TextFit.h"
#include "UIStyle.h"

#include "../../Constants.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics.
        constexpr double GAP = 4;
        constexpr double SECTION_INSET = 10;
        constexpr double SELECTED = 2;
        constexpr double CHIP_PADDING = 8;
        constexpr double CHIP_GLYPH = 14;
        constexpr double KEY_MIN = 14;
        constexpr double KEY_PADDING = 3;
        constexpr int16_t KEY_OVERLAP = 3;
        constexpr Color CHIP{0xE1E1E1FFu};
        constexpr Color HEADER_CHIP{0x00000038u};
        constexpr Color KEY_CHIP{0x1B202AE6u};
        constexpr Color BACKDROP_TINT{0xC9D6E4FFu};
        constexpr int BACKDROP_KEY = 0x42444650;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
    }

    SegmentedControl::SegmentedControl(const std::vector<std::string>& texts)
    {
        for (const auto& text : texts)
            labels.emplace_back(Text::A12B, Text::LEFT, Text::WHITE, text);
    }

    void SegmentedControl::set_area(const Rect& value)
    {
        area = value;
    }

    void SegmentedControl::select(size_t index)
    {
        if (index < labels.size()) selection = index;
    }

    Rect SegmentedControl::segment_bounds(size_t index) const
    {
        const auto count = static_cast<int>(labels.size());
        if (index >= labels.size()) return {};
        const auto i = static_cast<int>(index);
        return make_rect(area.l() + area.width() * i / count, area.l() + area.width() * (i + 1) / count,
            area.t(), area.b());
    }

    int SegmentedControl::segment_at(Point<int16_t> pos) const
    {
        for (size_t i = 0; i < labels.size(); ++i)
            if (segment_bounds(i).contains(pos)) return static_cast<int>(i);
        return -1;
    }

    void SegmentedControl::draw() const
    {
        UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, UIStyle::NAV);
        for (size_t i = 0; i < labels.size(); ++i)
        {
            const auto segment = segment_bounds(i);
            if (i == selection) UIStyle::draw_rounded(segment, UIStyle::CARD_RADIUS, UIStyle::ORANGE);
            draw_text_in(labels[i], segment, Text::CENTER, i == selection ? Color(Color::WHITE) : UIStyle::NAV_TEXT);
        }
    }

    Stepper::Stepper()
        : labels{Text(Text::A11B, Text::LEFT, Text::WHITE, "-10"), Text(), Text(),
              Text(Text::A11B, Text::LEFT, Text::WHITE, "+10"), Text(Text::A11B, Text::LEFT, Text::WHITE, "Max")},
          number(Text::A12B, Text::LEFT, Text::WHITE, "0") {}

    void Stepper::set_range(int32_t min, int32_t max)
    {
        minimum = min;
        maximum = std::max(min, max);
        set_value(current);
    }

    void Stepper::set_value(int32_t value)
    {
        current = std::clamp(value, minimum, maximum);
        number.change_text(std::to_string(current));
    }

    void Stepper::press(Control control)
    {
        // Widen before stepping so +10 near INT32_MAX cannot overflow.
        constexpr std::array<int64_t, NUM_CONTROLS> STEPS{-10, -1, 1, 10, 0};
        if (control == MAX) set_value(maximum);
        else if (control < NUM_CONTROLS)
            set_value(static_cast<int32_t>(std::clamp<int64_t>(current + STEPS[control],
                std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max())));
    }

    bool Stepper::press_at(Point<int16_t> pos)
    {
        for (int control = 0; control < NUM_CONTROLS; ++control)
            if (control_bounds(static_cast<Control>(control)).contains(pos))
            {
                press(static_cast<Control>(control));
                return true;
            }
        return false;
    }

    void Stepper::set_area(const Rect& value)
    {
        area = value;
    }

    Rect Stepper::control_bounds(Control control) const
    {
        // Four squares around the value field, then Max at the right.
        const int size = area.height(), gap = px(GAP);
        const int field = area.width() - NUM_CONTROLS * (size + gap);
        if (control >= NUM_CONTROLS || field <= 0) return {};
        const int slot = control < PLUS ? control : control + 1;
        const int left = area.l() + slot * (size + gap) + (control >= PLUS ? field - size : 0);
        return make_rect(left, left + size, area.t(), area.b());
    }

    Rect Stepper::value_bounds() const
    {
        const auto minus = control_bounds(MINUS), plus = control_bounds(PLUS);
        return make_rect(minus.r() + px(GAP), plus.l() - px(GAP), area.t(), area.b());
    }

    void Stepper::draw() const
    {
        for (int control = 0; control < NUM_CONTROLS; ++control)
        {
            const auto box = control_bounds(static_cast<Control>(control));
            UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS, UIStyle::DISABLED);
            if (control == MINUS || control == PLUS)
                UIIcons::draw_glyph(control == MINUS ? UIIcons::Glyph::MINUS : UIIcons::Glyph::PLUS, box);
            else
                draw_text_in(labels[control], box, Text::CENTER);
        }
        const auto field = value_bounds();
        UIStyle::draw_rounded(field, UIStyle::SLOT_RADIUS, UIStyle::CARD);
        draw_text_in(number, field, Text::CENTER, UIStyle::TEXT);
    }

    void draw_section(const Rect& band, const Text& label)
    {
        UIStyle::draw_rounded(band, UIStyle::CARD_RADIUS, UIStyle::SECTION);
        draw_text_in(label, make_rect(band.l() + px(SECTION_INSET), band.r() - px(SECTION_INSET), band.t(), band.b()),
            Text::LEFT, UIStyle::TEXT);
    }

    void draw_backdrop(const Rect& area)
    {
        UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, UIStyle::CARD);
        const int width = area.width(), height = area.height();
        UIStyle::draw_generated(BACKDROP_KEY, area, BACKDROP_TINT, [=]() {
            std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4, 255);
            for (int y = 0; y < height; ++y)
            {
                const auto alpha = static_cast<uint8_t>(std::lround(255 * std::sin(3.14159265 * (y + 0.5) / height)));
                for (int x = 0; x < width; ++x)
                    rgba[(static_cast<size_t>(y) * width + x) * 4 + 3] = alpha;
            }
            return rgba;
        });
    }

    void draw_slot(const Rect& slot, const Texture& icon, const Text& count, bool selected)
    {
        UIStyle::draw_rounded(slot, UIStyle::SLOT_RADIUS, UIStyle::SLOT);
        if (icon.is_valid())
        {
            const auto size = icon.get_dimensions();
            icon.draw(Point<int16_t>(slot.get_horizontal().center(), slot.get_vertical().center()) - size / 2 +
                icon.get_origin());
        }
        const int16_t inset = px(SELECTED);
        if (!count.empty())
            draw_text_in(count, make_rect(slot.l(), slot.r() - inset - 1, slot.b() - px(16), slot.b() - inset),
                Text::RIGHT, Color::WHITE, true);
        if (selected) UIStyle::draw_outline(slot, UIStyle::SLOT_RADIUS, inset, UIStyle::ORANGE);
    }

    void draw_hover(const Rect& slot)
    {
        UIStyle::draw_outline(slot, UIStyle::SLOT_RADIUS, px(SELECTED), UIStyle::STEEL);
    }

    int16_t chip_width(const Text& label, bool glyph)
    {
        return static_cast<int16_t>(label.width() + 2 * px(CHIP_PADDING) + (glyph ? px(CHIP_GLYPH) + px(GAP) : 0));
    }

    void draw_chip(const Rect& chip, const Text& label, std::optional<UIIcons::Glyph> glyph, bool on_header)
    {
        const Color text = on_header ? Color(Color::WHITE) : UIStyle::TEXT;
        UIStyle::draw_rounded(chip, UIStyle::SLOT_RADIUS, on_header ? HEADER_CHIP : CHIP);
        int left = chip.l() + px(CHIP_PADDING);
        if (glyph)
        {
            const int size = px(CHIP_GLYPH), top = chip.get_vertical().center() - size / 2;
            UIIcons::draw_glyph_in(*glyph, make_rect(left, left + size, top, top + size), text);
            left += size + px(GAP);
        }
        draw_text_in(label, make_rect(left, chip.r(), chip.t(), chip.b()), Text::LEFT, text);
    }

    Rect key_chip_bounds(const Rect& cell, const Text& label, bool left)
    {
        // At least 14 CSS px and always tall enough for the label's glyphs; kept on the canvas.
        const auto glyphs = label.metrics();
        const int size = std::max<int>(px(KEY_MIN), glyphs.ascent + glyphs.descent + 2);
        const int width = std::min<int>(std::max(size, label.width() + 2 * px(KEY_PADDING)), cell.width());
        const auto canvas = Constants::screen_ui();
        const int top = std::max<int>(cell.t() - KEY_OVERLAP, canvas.t());
        const int l = left ? std::max<int>(cell.l() - KEY_OVERLAP, canvas.l()) :
            std::min<int>(cell.r() + KEY_OVERLAP, canvas.r()) - width;
        return make_rect(l, l + width, top, top + size);
    }

    void draw_key_chip(const Rect& cell, const Text& label, bool left)
    {
        const auto chip = key_chip_bounds(cell, label, left);
        UIStyle::draw_rounded(chip, UIStyle::KEY_RADIUS, KEY_CHIP);
        draw_text_in(label, chip, Text::CENTER);
    }
}
