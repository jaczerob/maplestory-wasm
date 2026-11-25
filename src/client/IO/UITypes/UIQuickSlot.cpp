#include "UIQuickSlot.h"

#include "../UI.h"
#include "../Components/MapleButton.h"
#include "../HudStyle.h"

#include "../../Constants.h"
#include "../../Graphics/Geometry.h"
#include "../../Graphics/Text.h"
#include "../../Net/Packets/ExtendedQuickslotPackets.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <string>

namespace jrc
{
    namespace
    {
        constexpr int16_t SLOT_X = 64;
        constexpr int16_t SLOT_Y = 113;
        constexpr int16_t SLOT_X_STEP = 35;
        constexpr int16_t SLOT_Y_STEP = 34;
        constexpr int16_t SLOT_WIDTH = 30;
        constexpr int16_t SLOT_HEIGHT = 28;
        constexpr int16_t GRID_TOP = SLOT_Y - 9;
        constexpr int16_t GRID_BOTTOM = SLOT_Y + SLOT_Y_STEP + SLOT_HEIGHT + 10;
        constexpr int16_t GRID_INSERT = SLOT_X + 3 * SLOT_X_STEP;
        constexpr int16_t HEADER_LEFT = 10;
        constexpr int16_t HEADER_RIGHT = 248;
        constexpr int16_t HEADER_TOP = 18;
        constexpr int16_t HEADER_BOTTOM = 98;
        constexpr int16_t BLUE_SAMPLE_X = 30;
        constexpr int16_t BLUE_SAMPLE_Y = 100;
        constexpr int16_t OUTER_CAP_WIDTH = 20;
        constexpr int16_t BLUE_TILE_WIDTH = 4;
        constexpr int16_t OUTER_RAIL_WIDTH = 70;
        constexpr int16_t OUTER_RAIL_HEIGHT = 18;

        uint8_t label_key(uint8_t key)
        {
            switch (key)
            {
            case 85: return 29;
            case 86: return 42;
            case 87: return 56;
            default: return key;
            }
        }

        std::unique_ptr<MapleButton> button_at(nl::node source, Point<int16_t> top_left)
        {
            Texture normal(source["normal"]["0"]);
            return std::make_unique<MapleButton>(source, top_left + normal.get_origin());
        }
    }

    UIQuickSlot::UIQuickSlot(Keyboard& in_keyboard)
        : UIWindow({0, 20}), keyboard(in_keyboard), staged_keys(keyboard.get_quickslots())
    {
        dirty = keyboard.get_quickslots_needs_save();
        for (size_t i = staged_keys.size(); i < Keyboard::DEFAULT_QUICKSLOTS.size(); ++i)
            staged_keys.push_back(Keyboard::DEFAULT_QUICKSLOTS[i]);
        nl::node src = nl::nx::ui["UIWindow.img"]["KeyConfig"];
        nl::node config = src["quickslotConfig"];
        background = Texture(config["backgrnd"]);
        sprites.emplace_back(config["backgrnd"], DrawArgument(background.get_origin()));
        dimension = background.get_dimensions();
        if (hud_style() == HudStyle::MODERN)
            dimension.set_x(static_cast<int16_t>(background.width() + 2 * SLOT_X_STEP));

        nl::node button_src = nl::nx::ui["UIWindow2.img"]["KeyConfig"];
        const int16_t button_shift = hud_style() == HudStyle::MODERN ? SLOT_X_STEP : 0;
        buttons[DEFAULT] = button_at(button_src["BtDefault"], {static_cast<int16_t>(10 + button_shift), 211});
        buttons[OK] = button_at(button_src["BtOK"], {static_cast<int16_t>(156 + button_shift), 211});
        buttons[CANCEL] = button_at(button_src["BtCancel"], {static_cast<int16_t>(206 + button_shift), 211});

        for (int key = 1; key < 256; ++key)
        {
            if (!Keyboard::is_bindable_key(static_cast<uint8_t>(key)))
            {
                continue;
            }

            const std::string name = Keyboard::display_name(static_cast<uint8_t>(key));
            if (!name.empty())
            {
                key_labels.emplace(static_cast<uint8_t>(key), Text(Text::A11M, Text::CENTER, Text::BLACK, name, SLOT_WIDTH));
            }
        }

        if (Constants::touch_first())
            center_on_screen();
        else
            set_default_position({
                static_cast<int16_t>((Constants::viewwidth() - dimension.x()) / 2),
                static_cast<int16_t>((Constants::viewheight() - dimension.y()) / 2)
            });
    }

    void UIQuickSlot::draw(float) const
    {
        if (hud_style() == HudStyle::MODERN)
        {
            draw_modern_background();
            draw_buttons(1.0f);
        }
        else
        {
            UIElement::draw(1.0f);
        }
        const int columns = hud_style() == HudStyle::MODERN ? 6 : 4;
        for (size_t slot = 0; slot < visible_slot_count(); ++slot)
        {
            Point<int16_t> slot_position = position + Point<int16_t>(
                SLOT_X + static_cast<int16_t>(slot % columns) * SLOT_X_STEP,
                SLOT_Y + static_cast<int16_t>(slot / columns) * SLOT_Y_STEP
            );

            if (static_cast<int>(slot) == selected_slot)
            {
                ColorBox(SLOT_WIDTH, SLOT_HEIGHT, Geometry::BLACK, 0.25f).draw(slot_position);
            }

            if (auto label = key_labels.find(staged_keys[slot]); label != key_labels.end())
            {
                label->second.draw(slot_position + Point<int16_t>(SLOT_WIDTH / 2,
                    (SLOT_HEIGHT - label->second.height()) / 2));
            }
        }
    }

    void UIQuickSlot::draw_modern_background() const
    {
        const int16_t width = background.width();
        const int16_t height = background.height();
        const int16_t extension = static_cast<int16_t>(dimension.x() - width);
        const int16_t outer_split = static_cast<int16_t>(width - OUTER_CAP_WIDTH);
        const Point<int16_t> texture_origin = background.get_origin();

        const auto draw_region_at = [&](Rectangle<int16_t> source, int16_t x, int16_t y,
            int16_t target_width, int16_t target_height)
        {
            const Point<int16_t> target = position + Point<int16_t>(x, y);
            background.draw_region(DrawArgument(target + texture_origin - source.getlt(),
                Point<int16_t>(target_width, target_height)), source);
        };

        const auto draw_outer_band = [&](int16_t top, int16_t bottom, Rectangle<int16_t> extension_source)
        {
            draw_region_at({0, outer_split, top, bottom}, 0, top, outer_split,
                static_cast<int16_t>(bottom - top));
            draw_region_at(extension_source, outer_split, top, extension, static_cast<int16_t>(bottom - top));
            draw_region_at({outer_split, width, top, bottom}, static_cast<int16_t>(outer_split + extension),
                top, static_cast<int16_t>(width - outer_split), static_cast<int16_t>(bottom - top));
        };

        draw_outer_band(0, GRID_TOP, {BLUE_SAMPLE_X, BLUE_SAMPLE_X + BLUE_TILE_WIDTH,
            BLUE_SAMPLE_Y, BLUE_SAMPLE_Y + BLUE_TILE_WIDTH});
        draw_outer_band(GRID_BOTTOM, height, {BLUE_SAMPLE_X, BLUE_SAMPLE_X + BLUE_TILE_WIDTH,
            GRID_BOTTOM, height});
        draw_region_at({80, static_cast<int16_t>(80 + OUTER_RAIL_WIDTH), 0, OUTER_RAIL_HEIGHT},
            outer_split, 0, OUTER_RAIL_WIDTH, OUTER_RAIL_HEIGHT);
        draw_region_at({80, static_cast<int16_t>(80 + OUTER_RAIL_WIDTH),
            static_cast<int16_t>(height - OUTER_RAIL_HEIGHT), height}, outer_split,
            static_cast<int16_t>(height - OUTER_RAIL_HEIGHT), OUTER_RAIL_WIDTH, OUTER_RAIL_HEIGHT);

        draw_region_at({BLUE_SAMPLE_X, static_cast<int16_t>(BLUE_SAMPLE_X + BLUE_TILE_WIDTH),
            BLUE_SAMPLE_Y, static_cast<int16_t>(BLUE_SAMPLE_Y + BLUE_TILE_WIDTH)},
            HEADER_LEFT, HEADER_TOP, static_cast<int16_t>(dimension.x() - 2 * HEADER_LEFT),
            static_cast<int16_t>(HEADER_BOTTOM - HEADER_TOP));
        draw_region_at({HEADER_LEFT, HEADER_RIGHT, HEADER_TOP, HEADER_BOTTOM},
            static_cast<int16_t>(HEADER_LEFT + SLOT_X_STEP), HEADER_TOP,
            static_cast<int16_t>(HEADER_RIGHT - HEADER_LEFT),
            static_cast<int16_t>(HEADER_BOTTOM - HEADER_TOP));

        draw_region_at({0, GRID_INSERT, GRID_TOP, GRID_BOTTOM}, 0, GRID_TOP, GRID_INSERT,
            static_cast<int16_t>(GRID_BOTTOM - GRID_TOP));
        for (int column = 0; column < 2; ++column)
            draw_region_at({SLOT_X + SLOT_X_STEP, SLOT_X + 2 * SLOT_X_STEP, GRID_TOP, GRID_BOTTOM},
                static_cast<int16_t>(GRID_INSERT + column * SLOT_X_STEP), GRID_TOP,
                SLOT_X_STEP, static_cast<int16_t>(GRID_BOTTOM - GRID_TOP));
        draw_region_at({GRID_INSERT, width, GRID_TOP, GRID_BOTTOM},
            static_cast<int16_t>(GRID_INSERT + 2 * SLOT_X_STEP), GRID_TOP,
            static_cast<int16_t>(width - GRID_INSERT), static_cast<int16_t>(GRID_BOTTOM - GRID_TOP));
    }

    void UIQuickSlot::send_key(int32_t, bool pressed, bool escape)
    {
        if (pressed && escape)
        {
            reset();
            active = false;
        }
    }

    bool UIQuickSlot::assign_key(int32_t glfw_key)
    {
        if (selected_slot < 0)
        {
            return false;
        }

        std::optional<uint8_t> key = keyboard.get_maple_key(glfw_key);
        if (!key)
        {
            return false;
        }

        *key = label_key(*key);

        const uint8_t previous = staged_keys[selected_slot];
        for (size_t slot = 0; slot < visible_slot_count(); ++slot)
        {
            if (slot != static_cast<size_t>(selected_slot) && staged_keys[slot] == *key)
            {
                staged_keys[slot] = previous;
            }
        }

        staged_keys[selected_slot] = *key;
        selected_slot = -1;
        dirty = keyboard.get_quickslots_needs_save() || staged_keys != keyboard.get_quickslots();
        return true;
    }

    bool UIQuickSlot::is_capturing() const
    {
        return selected_slot >= 0;
    }

    Button::State UIQuickSlot::button_pressed(uint16_t buttonid)
    {
        switch (buttonid)
        {
        case DEFAULT:
            for (size_t slot = 0; slot < visible_slot_count(); ++slot)
                staged_keys[slot] = Keyboard::DEFAULT_QUICKSLOTS[slot];
            selected_slot = -1;
            dirty = keyboard.get_quickslots_needs_save() || staged_keys != keyboard.get_quickslots();
            break;
        case CANCEL:
            reset();
            active = false;
            break;
        case OK:
            apply();
            active = false;
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    UIElement::CursorResult UIQuickSlot::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (CursorResult result = UIElement::send_cursor(clicked, cursorpos))
        {
            return result;
        }

        int slot = slot_by_position(cursorpos);
        if (slot >= 0)
        {
            if (clicked)
            {
                selected_slot = slot;
                return {Cursor::CLICKING, true};
            }
            return {Cursor::CANCLICK, true};
        }

        return {};
    }

    int UIQuickSlot::slot_by_position(Point<int16_t> cursorpos) const
    {
        Point<int16_t> relative = cursorpos - position;
        const int columns = hud_style() == HudStyle::MODERN ? 6 : 4;
        for (int slot = 0; slot < static_cast<int>(visible_slot_count()); ++slot)
        {
            Point<int16_t> top_left(
                SLOT_X + static_cast<int16_t>(slot % columns) * SLOT_X_STEP,
                SLOT_Y + static_cast<int16_t>(slot / columns) * SLOT_Y_STEP
            );
            if (Rectangle<int16_t>(top_left, top_left + Point<int16_t>(SLOT_WIDTH, SLOT_HEIGHT)).contains(relative))
            {
                return slot;
            }
        }
        return -1;
    }

    size_t UIQuickSlot::visible_slot_count() const
    {
        return hud_style() == HudStyle::MODERN ? 12 : 8;
    }

    void UIQuickSlot::reset()
    {
        staged_keys = keyboard.get_quickslots();
        for (size_t i = staged_keys.size(); i < Keyboard::DEFAULT_QUICKSLOTS.size(); ++i)
            staged_keys.push_back(Keyboard::DEFAULT_QUICKSLOTS[i]);
        selected_slot = -1;
        dirty = false;
    }

    void UIQuickSlot::apply()
    {
        if (dirty)
        {
            SaveExtendedQuickslotsPacket(staged_keys).dispatch();
            keyboard.set_quickslots(staged_keys);
        }
        reset();
    }

}
