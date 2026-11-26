//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
//////////////////////////////////////////////////////////////////////////////
#include "UIKeyConfig.h"

#include "UINotice.h"
#include "UIQuickSlot.h"

#include "../UI.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Data/SkillData.h"
#include "../../Net/Packets/PlayerPackets.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>

namespace jrc
{
    namespace
    {
        constexpr int32_t FIRST_MENU_ACTION = 0;
        constexpr int32_t LAST_MENU_ACTION = 41;
        constexpr int32_t FIRST_ACTION_ACTION = 50;
        constexpr int32_t LAST_ACTION_ACTION = 54;
        constexpr int32_t FIRST_FACE_ACTION = 100;
        constexpr int32_t LAST_FACE_ACTION = 106;

        std::map<int32_t, Keyboard::Mapping> default_basic_mappings()
        {
            return {
                { KeyConfig::ESCAPE, { KeyType::MENU, KeyAction::MAINMENU } },
                { KeyConfig::F1, { KeyType::FACE, KeyAction::FACE1 } },
                { KeyConfig::F2, { KeyType::FACE, KeyAction::actionbyid(static_cast<int32_t>(KeyAction::FACE1) + 1) } },
                { KeyConfig::F3, { KeyType::FACE, KeyAction::actionbyid(static_cast<int32_t>(KeyAction::FACE1) + 2) } },
                { KeyConfig::F5, { KeyType::FACE, KeyAction::actionbyid(static_cast<int32_t>(KeyAction::FACE1) + 3) } },
                { KeyConfig::F6, { KeyType::FACE, KeyAction::actionbyid(static_cast<int32_t>(KeyAction::FACE1) + 4) } },
                { KeyConfig::F7, { KeyType::FACE, KeyAction::actionbyid(static_cast<int32_t>(KeyAction::FACE1) + 5) } },
                { KeyConfig::F8, { KeyType::FACE, KeyAction::FACE7 } },
                { KeyConfig::GRAVE_ACCENT, { KeyType::MENU, KeyAction::CASHSHOP } },
                { KeyConfig::NUM1, { KeyType::MENU, KeyAction::CHATALL } },
                { KeyConfig::NUM2, { KeyType::MENU, KeyAction::CHATPT } },
                { KeyConfig::NUM3, { KeyType::MENU, KeyAction::CHATBUDDY } },
                { KeyConfig::NUM4, { KeyType::MENU, KeyAction::CHATGUILD } },
                { KeyConfig::NUM5, { KeyType::MENU, KeyAction::CHATALLIANCE } },
                { KeyConfig::Q, { KeyType::MENU, KeyAction::QUESTLOG } },
                { KeyConfig::W, { KeyType::MENU, KeyAction::WORLDMAP } },
                { KeyConfig::E, { KeyType::MENU, KeyAction::EQUIPS } },
                { KeyConfig::R, { KeyType::MENU, KeyAction::BUDDYLIST } },
                { KeyConfig::T, { KeyType::MENU, KeyAction::BOSS } },
                { KeyConfig::Y, { KeyType::MENU, KeyAction::ITEMPOT } },
                { KeyConfig::I, { KeyType::MENU, KeyAction::INVENTORY } },
                { KeyConfig::P, { KeyType::MENU, KeyAction::PARTY } },
                { KeyConfig::LEFT_BRACKET, { KeyType::MENU, KeyAction::MAINMENU } },
                { KeyConfig::RIGHT_BRACKET, { KeyType::MENU, KeyAction::TOGGLEQS } },
                { KeyConfig::BACKSLASH, { KeyType::MENU, KeyAction::KEYCONFIG } },
                { KeyConfig::G, { KeyType::MENU, KeyAction::GUILD } },
                { KeyConfig::H, { KeyType::MENU, KeyAction::WHISPER } },
                { KeyConfig::K, { KeyType::MENU, KeyAction::SKILLBOOK } },
                { KeyConfig::L, { KeyType::MENU, KeyAction::HELPER } },
                { KeyConfig::SEMICOLON, { KeyType::MENU, KeyAction::GMSMEDALS } },
                { KeyConfig::APOSTROPHE, { KeyType::MENU, KeyAction::CHATWINDOW } },
                { KeyConfig::Z, { KeyType::ACTION, KeyAction::PICKUP } },
                { KeyConfig::X, { KeyType::ACTION, KeyAction::SIT } },
                { KeyConfig::C, { KeyType::MENU, KeyAction::CHARSTATS } },
                { KeyConfig::V, { KeyType::MENU, KeyAction::EVENT } },
                { KeyConfig::B, { KeyType::MENU, KeyAction::PROFESSION } },
                { KeyConfig::M, { KeyType::MENU, KeyAction::MINIMAP } },
                { KeyConfig::LEFT_CONTROL, { KeyType::ACTION, KeyAction::ATTACK } },
                { KeyConfig::RIGHT_CONTROL, { KeyType::ACTION, KeyAction::ATTACK } },
                { KeyConfig::LEFT_ALT, { KeyType::ACTION, KeyAction::JUMP } },
                { KeyConfig::RIGHT_ALT, { KeyType::ACTION, KeyAction::JUMP } },
                { KeyConfig::SPACE, { KeyType::ACTION, KeyAction::NPCCHAT } }
            };
        }

        void erase_mapping_value(std::map<int32_t, Keyboard::Mapping>& mappings, const Keyboard::Mapping& mapping)
        {
            std::vector<int32_t> to_remove;
            for (const auto& kv : mappings)
            {
                if (kv.second == mapping)
                {
                    to_remove.push_back(kv.first);
                }
            }

            for (int32_t key : to_remove)
            {
                mappings.erase(key);
            }
        }
    }

    UIKeyConfig::UIKeyConfig(const Inventory& in_inventory, const Skillbook& in_skillbook)
        : UIPanel("Options", options_sections(), NAVIGATION),
          inventory(in_inventory),
          skillbook(in_skillbook),
          keyboard(&UI::get().get_keyboard()),
          dirty(false)
    {
        buttons[CANCEL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Cancel", PanelButton::SECONDARY);
        buttons[DEFAULT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Default", PanelButton::SECONDARY);
        buttons[DELETE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Clear", PanelButton::SECONDARY);
        buttons[KEYSETTING] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Quick Slot", PanelButton::SECONDARY);
        buttons[OK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "OK");

        load_key_bounds();
        staged_mappings = keyboard->get_maplekeys();
        select_tab(static_cast<size_t>(OptionsSection::KEYS));
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIKeyConfig::tab_changed(size_t tab)
    {
        const auto keys = static_cast<size_t>(OptionsSection::KEYS);
        if (tab == keys) return;
        leave_to = static_cast<OptionsSection>(tab);
        select_tab(keys);
        close();
    }

    void UIKeyConfig::leave()
    {
        UIPanel::close();
        if (!leave_to) return;
        const auto section = *leave_to;
        leave_to.reset();
        UI::get().emplace<UIGameOptions>(section);
    }

    void UIKeyConfig::load_art()
    {
        nl::node src = nl::nx::ui["UIWindow.img"]["KeyConfig"];
        icon = src["icon"];

        keyboard_art = {Texture(src["backgrnd"]), Texture(src["backgrnd2"]), Texture(src["backgrnd3"])};
        for (auto& layer : keyboard_art) layer.shift(layer.get_origin());
        native_size = keyboard_art[0].get_dimensions();

        load_action_icons();
        load_unbound_action_positions();
        reset_from_keyboard();
        layout_content();
    }

    void UIKeyConfig::layout_content()
    {
        const auto area = content();
        const int16_t gap = Constants::ui_pixels(8);
        const int16_t target = Constants::ui_pixels(44);
        const int16_t width = std::min<int16_t>(Constants::ui_pixels(96), (area.width() - 4 * gap) / 5);
        const auto left = static_cast<int16_t>(area.l() - position.x());
        const auto right = static_cast<int16_t>(area.r() - position.x());
        const auto bottom = static_cast<int16_t>(area.b() - position.y());
        const auto top = static_cast<int16_t>(bottom - target);
        const auto place = [&](uint16_t id, int16_t x) {
            static_cast<PanelButton&>(*buttons.at(id)).set_area({x, static_cast<int16_t>(x + width), top, bottom});
        };
        // Default, Clear, and Quick Slot on the left; Cancel and OK on the right.
        place(DEFAULT, left);
        place(DELETE, static_cast<int16_t>(left + width + gap));
        place(KEYSETTING, static_cast<int16_t>(left + 2 * (width + gap)));
        place(CANCEL, static_cast<int16_t>(right - 2 * width - gap));
        place(OK, static_cast<int16_t>(right - width));

        // The keyboard art scales down to fit above the buttons and never up.
        const int16_t view_width = area.width();
        const int16_t view_height = std::max<int16_t>(1, area.height() - target - gap);
        scale = native_size.x() > 0 && native_size.y() > 0 ?
            std::min({1.0f, view_width / static_cast<float>(native_size.x()), view_height / static_cast<float>(native_size.y())}) :
            1.0f;
        scale = std::max(scale, 0.01f);
        origin = {static_cast<int16_t>(area.l() + (view_width - scaled(native_size).x()) / 2), area.t()};
    }

    void UIKeyConfig::draw_content(float) const
    {
        for (const auto& layer : keyboard_art) layer.draw({origin, scale, scale});

        for (const auto& kv : staged_mappings)
        {
            KeyConfig::Key key_slot = KeyConfig::actionbyid(kv.first);
            if (key_bounds.count(key_slot) == 0)
            {
                continue;
            }

            Icon* mapped = icon_for_mapping(kv.second);
            if (mapped)
            {
                mapped->draw_scaled(origin + scaled(key_icon_position(key_slot)), scale);
            }
        }

        for (const auto& kv : action_icons)
        {
            if (bound_actions.count(kv.first) > 0)
            {
                continue;
            }

            auto pit = unbound_action_pos.find(kv.first);
            if (pit != unbound_action_pos.end())
            {
                kv.second->draw_scaled(origin + scaled(pit->second), scale);
            }
        }
    }

    UIElement::CursorResult UIKeyConfig::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        int32_t unbound_action = unbound_action_by_position(cursorpos);
        if (unbound_action >= 0)
        {
            auto it = action_icons.find(unbound_action);
            auto pit = unbound_action_pos.find(unbound_action);
            if (it != action_icons.end() && pit != unbound_action_pos.end())
            {
                if (clicked)
                {
                    it->second->start_drag(cursorpos - origin - scaled(pit->second));
                    UI::get().drag_icon(it->second.get());
                    return { Cursor::GRABBING, true };
                }

                return { Cursor::CANGRAB, true };
            }
        }

        KeyConfig::Key key_slot = key_by_position(cursorpos);
        if (key_slot != KeyConfig::LENGTH)
        {
            Keyboard::Mapping mapping = staged_mapping(key_slot);
            Icon* mapped = icon_for_mapping(mapping);
            if (mapped)
            {
                if (clicked)
                {
                    mapped->start_drag(cursorpos - origin - scaled(key_icon_position(key_slot)));
                    UI::get().drag_icon(mapped);
                    return { Cursor::GRABBING, true };
                }

                return { Cursor::CANGRAB, true };
            }
        }

        return UIPanel::send_window_cursor(clicked, cursorpos);
    }

    void UIKeyConfig::send_icon(const Icon& dropped, Point<int16_t> cursorpos)
    {
        int32_t unbound_action = unbound_action_by_position(cursorpos);
        if (unbound_action >= 0)
        {
            dropped.drop_on_bindings(cursorpos, true);
            return;
        }

        if (key_by_position(cursorpos) != KeyConfig::LENGTH)
        {
            dropped.drop_on_bindings(cursorpos, false);
        }
    }

    Button::State UIKeyConfig::button_pressed(uint16_t buttonid)
    {
        switch (buttonid)
        {
        case CANCEL:
            close();
            break;
        case DEFAULT:
            UI::get().emplace<UIYesNo>("Revert to default key bindings?", [this](bool yes)
            {
                if (yes)
                {
                    reset_to_defaults();
                }
            });
            break;
        case DELETE:
            UI::get().emplace<UIYesNo>("Clear all key bindings?", [this](bool yes)
            {
                if (yes)
                {
                    clear_bindings();
                }
            });
            break;
        case OK:
            apply_staged_mappings();
            deactivate();
            break;
        case KEYSETTING:
            UI::get().emplace<UIQuickSlot>(*keyboard);
            break;
        default:
            break;
        }

        return Button::NORMAL;
    }

    void UIKeyConfig::stage_mapping(Point<int16_t> cursorposition, Keyboard::Mapping mapping)
    {
        KeyConfig::Key key_slot = key_by_position(cursorposition);
        if (key_slot == KeyConfig::LENGTH)
        {
            return;
        }

        Keyboard::Mapping previous = staged_mapping(key_slot);
        if (previous == mapping)
        {
            return;
        }

        if (previous.type != KeyType::NONE)
        {
            unstage_mapping(previous);
        }

        erase_mapping_value(staged_mappings, mapping);

        if (key_slot == KeyConfig::LEFT_CONTROL || key_slot == KeyConfig::RIGHT_CONTROL)
        {
            staged_mappings[KeyConfig::LEFT_CONTROL] = mapping;
            staged_mappings[KeyConfig::RIGHT_CONTROL] = mapping;
        }
        else if (key_slot == KeyConfig::LEFT_ALT || key_slot == KeyConfig::RIGHT_ALT)
        {
            staged_mappings[KeyConfig::LEFT_ALT] = mapping;
            staged_mappings[KeyConfig::RIGHT_ALT] = mapping;
        }
        else if (key_slot == KeyConfig::LEFT_SHIFT || key_slot == KeyConfig::RIGHT_SHIFT)
        {
            staged_mappings[KeyConfig::LEFT_SHIFT] = mapping;
            staged_mappings[KeyConfig::RIGHT_SHIFT] = mapping;
        }
        else
        {
            staged_mappings[key_slot] = mapping;
        }

        dirty = true;
        rebuild_dynamic_icons();
        rebuild_bound_actions();
    }

    void UIKeyConfig::unstage_mapping(Keyboard::Mapping mapping)
    {
        if (mapping.type == KeyType::NONE)
        {
            return;
        }

        erase_mapping_value(staged_mappings, mapping);

        dirty = true;
        rebuild_dynamic_icons();
        rebuild_bound_actions();
    }

    void UIKeyConfig::assign_quickslot_mapping(uint8_t key, Keyboard::Mapping mapping)
    {
        if (!Keyboard::is_bindable_key(key) ||
            (mapping.type != KeyType::SKILL && mapping.type != KeyType::ITEM && mapping.type != KeyType::NONE))
        {
            return;
        }

        std::set<uint8_t> targets{key};
        if (key == KeyConfig::LEFT_CONTROL || key == KeyConfig::RIGHT_CONTROL)
        {
            targets.insert(KeyConfig::LEFT_CONTROL);
            targets.insert(KeyConfig::RIGHT_CONTROL);
        }
        else if (key == KeyConfig::LEFT_ALT || key == KeyConfig::RIGHT_ALT)
        {
            targets.insert(KeyConfig::LEFT_ALT);
            targets.insert(KeyConfig::RIGHT_ALT);
        }
        else if (key == KeyConfig::LEFT_SHIFT || key == KeyConfig::RIGHT_SHIFT)
        {
            targets.insert(KeyConfig::LEFT_SHIFT);
            targets.insert(KeyConfig::RIGHT_SHIFT);
        }

        Keyboard& keyboard = UI::get().get_keyboard();
        std::vector<std::tuple<int32_t, uint8_t, int32_t>> updates;
        const std::map<int32_t, Keyboard::Mapping> current = keyboard.get_maplekeys();
        for (const auto& entry : current)
        {
            uint8_t key_id = static_cast<uint8_t>(entry.first);
            if (mapping.type != KeyType::NONE && entry.second == mapping && targets.count(key_id) == 0)
            {
                updates.emplace_back(key_id, KeyType::NONE, 0);
            }
        }

        for (uint8_t target : targets)
        {
            if (keyboard.get_maple_mapping(target) != mapping)
            {
                updates.emplace_back(target, static_cast<uint8_t>(mapping.type), mapping.action);
            }
        }

        if (!updates.empty())
        {
            ChangeKeyMapPacket(updates).dispatch();
            for (const auto& update : updates)
            {
                uint8_t key_id = static_cast<uint8_t>(std::get<0>(update));
                uint8_t type = std::get<1>(update);
                if (type == KeyType::NONE)
                {
                    keyboard.remove(key_id);
                }
                else
                {
                    keyboard.assign(key_id, type, std::get<2>(update));
                }
            }
        }

        if (auto config = UI::get().get_element<UIKeyConfig>())
        {
            config->sync_quickslot_mapping(targets, mapping);
        }
    }

    void UIKeyConfig::sync_quickslot_mapping(const std::set<uint8_t>& keys, Keyboard::Mapping mapping)
    {
        erase_mapping_value(staged_mappings, mapping);
        for (uint8_t key : keys)
        {
            staged_mappings[key] = mapping;
        }

        rebuild_dynamic_icons();
        rebuild_bound_actions();
        dirty = false;
        for (int32_t key = 1; key < KeyConfig::LENGTH; ++key)
        {
            if (staged_mapping(key) != keyboard->get_maple_mapping(key))
            {
                dirty = true;
                break;
            }
        }
    }

    void UIKeyConfig::load_key_bounds()
    {
        key_bounds.clear();

        auto add_key = [&](KeyConfig::Key key, int16_t x, int16_t y, int16_t width = 32, int16_t height = 32)
        {
            key_bounds[key] = Rectangle<int16_t>(
                Point<int16_t>(x, y),
                Point<int16_t>(x + width, y + height)
            );
        };

        auto add_row = [&](std::initializer_list<KeyConfig::Key> keys, int16_t start_x, int16_t y, int16_t step = 34)
        {
            int16_t x = start_x;
            for (KeyConfig::Key key : keys)
            {
                add_key(key, x, y);
                x += step;
            }
        };

        // The background already paints the keyboard legends. These bounds
        // follow the visible key caps so dragging and dropping lines up with
        // the artwork in the current UI.nx set.
        add_key(KeyConfig::ESCAPE, 12, 26);
        add_row(
            {
                KeyConfig::F1, KeyConfig::F2, KeyConfig::F3, KeyConfig::F4,
                KeyConfig::F5, KeyConfig::F6, KeyConfig::F7, KeyConfig::F8,
                KeyConfig::F9, KeyConfig::F10, KeyConfig::F11, KeyConfig::F12
            },
            80,
            26
        );
        add_key(KeyConfig::SCROLL_LOCK, 546, 26);

        add_key(KeyConfig::GRAVE_ACCENT, 12, 66);
        add_row(
            {
                KeyConfig::NUM1, KeyConfig::NUM2, KeyConfig::NUM3, KeyConfig::NUM4,
                KeyConfig::NUM5, KeyConfig::NUM6, KeyConfig::NUM7, KeyConfig::NUM8,
                KeyConfig::NUM9, KeyConfig::NUM0, KeyConfig::MINUS, KeyConfig::EQUAL
            },
            46,
            66
        );
        add_row({ KeyConfig::INSERT, KeyConfig::HOME, KeyConfig::PAGE_UP }, 512, 66);

        add_row(
            {
                KeyConfig::Q, KeyConfig::W, KeyConfig::E, KeyConfig::R,
                KeyConfig::T, KeyConfig::Y, KeyConfig::U, KeyConfig::I,
                KeyConfig::O, KeyConfig::P, KeyConfig::LEFT_BRACKET,
                KeyConfig::RIGHT_BRACKET, KeyConfig::BACKSLASH
            },
            62,
            99
        );
        add_row({ KeyConfig::DELETE, KeyConfig::END, KeyConfig::PAGE_DOWN }, 512, 99);

        add_row(
            {
                KeyConfig::A, KeyConfig::S, KeyConfig::D, KeyConfig::F,
                KeyConfig::G, KeyConfig::H, KeyConfig::J, KeyConfig::K,
                KeyConfig::L, KeyConfig::SEMICOLON, KeyConfig::APOSTROPHE
            },
            79,
            132
        );

        add_key(KeyConfig::LEFT_SHIFT, 12, 165, 84, 32);
        add_row(
            {
                KeyConfig::Z, KeyConfig::X, KeyConfig::C, KeyConfig::V,
                KeyConfig::B, KeyConfig::N, KeyConfig::M, KeyConfig::COMMA,
                KeyConfig::PERIOD
            },
            96,
            165
        );
        add_key(KeyConfig::RIGHT_SHIFT, 436, 165, 68, 32);

        add_key(KeyConfig::LEFT_CONTROL, 12, 198, 50, 32);
        add_key(KeyConfig::LEFT_ALT, 112, 198, 54, 32);
        add_key(KeyConfig::SPACE, 166, 198, 168, 32);
        add_key(KeyConfig::RIGHT_ALT, 334, 198, 56, 32);
        add_key(KeyConfig::RIGHT_CONTROL, 446, 198, 58, 32);
    }

    void UIKeyConfig::load_action_icons()
    {
        action_icons.clear();

        for (int32_t action = FIRST_MENU_ACTION; action <= LAST_MENU_ACTION; ++action)
        {
            if (icon[action])
            {
                action_icons[action] = std::make_unique<Icon>(std::make_unique<KeyIcon>(Keyboard::Mapping(action_type(action), action)), icon[action], -1);
            }
        }

        for (int32_t action = FIRST_ACTION_ACTION; action <= LAST_ACTION_ACTION; ++action)
        {
            if (icon[action])
            {
                action_icons[action] = std::make_unique<Icon>(std::make_unique<KeyIcon>(Keyboard::Mapping(action_type(action), action)), icon[action], -1);
            }
        }

        for (int32_t action = FIRST_FACE_ACTION; action <= LAST_FACE_ACTION; ++action)
        {
            if (icon[action])
            {
                action_icons[action] = std::make_unique<Icon>(std::make_unique<KeyIcon>(Keyboard::Mapping(action_type(action), action)), icon[action], -1);
            }
        }
    }

    void UIKeyConfig::load_unbound_action_positions()
    {
        unbound_action_pos.clear();

        int16_t row_x = 8;
        int16_t row_y = 267;
        int16_t slot_width = 34;
        int16_t slot_height = 34;

        std::vector<int32_t> actions;
        for (const auto& kv : action_icons)
        {
            actions.push_back(kv.first);
        }

        std::sort(actions.begin(), actions.end());

        constexpr int32_t cols = 18;
        for (size_t i = 0; i < actions.size(); ++i)
        {
            int32_t col = static_cast<int32_t>(i % cols);
            int32_t row = static_cast<int32_t>(i / cols);
            if (row > 2)
            {
                break;
            }

            unbound_action_pos[actions[i]] = {
                static_cast<int16_t>(row_x + slot_width * col),
                static_cast<int16_t>(row_y + slot_height * row)
            };
        }
    }

    void UIKeyConfig::rebuild_dynamic_icons()
    {
        // A drop can change bindings while the dispatcher still owns the dragged icon.
        for (const auto& kv : staged_mappings)
        {
            const Keyboard::Mapping& mapping = kv.second;
            if (mapping.type == KeyType::SKILL)
            {
                int32_t skill_id = mapping.action;
                if (skill_icons.count(skill_id) == 0)
                {
                    Texture tx = SkillData::get(skill_id).get_icon(SkillData::NORMAL);
                    skill_icons[skill_id] = std::make_unique<Icon>(std::make_unique<KeyIcon>(mapping), tx, -1);
                }
            }
            else if (mapping.type == KeyType::ITEM)
            {
                int32_t item_id = mapping.action;
                if (item_icons.count(item_id) == 0)
                {
                    Texture tx = ItemData::get(item_id).get_icon(false);
                    item_icons[item_id] = std::make_unique<Icon>(std::make_unique<KeyIcon>(mapping), tx, -1);
                }
            }
        }
    }

    void UIKeyConfig::rebuild_bound_actions()
    {
        bound_actions.clear();

        for (const auto& kv : staged_mappings)
        {
            if (is_action_mapping(kv.second))
            {
                bound_actions.insert(kv.second.action);
            }
        }
    }

    void UIKeyConfig::apply_staged_mappings()
    {
        std::vector<std::tuple<int32_t, uint8_t, int32_t>> updates;

        for (int32_t keycode = 1; keycode < KeyConfig::LENGTH; ++keycode)
        {
            Keyboard::Mapping staged = staged_mapping(keycode);
            Keyboard::Mapping current = keyboard->get_maple_mapping(keycode);
            if (staged != current)
            {
                updates.emplace_back(keycode, static_cast<uint8_t>(staged.type), staged.action);
            }
        }

        if (!updates.empty())
        {
            ChangeKeyMapPacket(updates).dispatch();
        }

        for (const auto& update : updates)
        {
            int32_t keycode = std::get<0>(update);
            uint8_t type = std::get<1>(update);
            int32_t action = std::get<2>(update);
            if (type == KeyType::NONE)
            {
                keyboard->remove(static_cast<uint8_t>(keycode));
            }
            else
            {
                keyboard->assign(static_cast<uint8_t>(keycode), type, action);
            }
        }

        dirty = false;
    }

    void UIKeyConfig::reset_from_keyboard()
    {
        staged_mappings = keyboard->get_maplekeys();
        dirty = false;
        rebuild_dynamic_icons();
        rebuild_bound_actions();
    }

    void UIKeyConfig::reset_to_defaults()
    {
        staged_mappings = default_basic_mappings();
        dirty = true;
        rebuild_dynamic_icons();
        rebuild_bound_actions();
    }

    void UIKeyConfig::close()
    {
        if (!dirty)
        {
            leave();
            return;
        }

        UI::get().emplace<UIYesNo>("Save key binding changes?", [this](bool yes) { finish_close(yes); });
    }

    void UIKeyConfig::finish_close(bool save)
    {
        if (save)
        {
            apply_staged_mappings();
        }
        else
        {
            reset_from_keyboard();
        }

        leave();
    }

    void UIKeyConfig::clear_bindings()
    {
        staged_mappings.clear();
        dirty = true;
        rebuild_dynamic_icons();
        rebuild_bound_actions();
    }

    Icon* UIKeyConfig::icon_for_mapping(const Keyboard::Mapping& mapping) const
    {
        if (mapping.type == KeyType::NONE)
        {
            return nullptr;
        }

        if (mapping.type == KeyType::SKILL)
        {
            auto it = skill_icons.find(mapping.action);
            return it != skill_icons.end() ? it->second.get() : nullptr;
        }

        if (mapping.type == KeyType::ITEM)
        {
            auto it = item_icons.find(mapping.action);
            return it != item_icons.end() ? it->second.get() : nullptr;
        }

        if (is_action_mapping(mapping))
        {
            auto it = action_icons.find(mapping.action);
            return it != action_icons.end() ? it->second.get() : nullptr;
        }

        return nullptr;
    }

    Point<int16_t> UIKeyConfig::key_icon_position(KeyConfig::Key key) const
    {
        auto it = key_bounds.find(key);
        if (it == key_bounds.end())
        {
            return {};
        }

        const Rectangle<int16_t>& bounds = it->second;
        const int16_t icon_width = 32;
        const int16_t icon_height = 32;
        return {
            static_cast<int16_t>(bounds.l() + std::max<int16_t>(0, (bounds.width() - icon_width) / 2)),
            static_cast<int16_t>(bounds.t() + std::max<int16_t>(0, (bounds.height() - icon_height) / 2))
        };
    }

    Point<int16_t> UIKeyConfig::scaled(Point<int16_t> point) const
    {
        return Point<int16_t>(std::lround(point.x() * scale), std::lround(point.y() * scale));
    }

    Rectangle<int16_t> UIKeyConfig::art_rect() const
    {
        return {origin, origin + scaled(native_size)};
    }

    Rectangle<int16_t> UIKeyConfig::key_rect(KeyConfig::Key key) const
    {
        const auto found = key_bounds.find(key);
        if (found == key_bounds.end())
        {
            return {};
        }

        return {origin + scaled(found->second.getlt()), origin + scaled(found->second.getrb())};
    }

    Rectangle<int16_t> UIKeyConfig::palette_rect(int32_t action) const
    {
        const auto found = unbound_action_pos.find(action);
        if (found == unbound_action_pos.end() || bound_actions.count(action) > 0)
        {
            return {};
        }

        return {origin + scaled(found->second), origin + scaled(found->second + Point<int16_t>(32, 32))};
    }

    Point<int16_t> UIKeyConfig::authored_position(Point<int16_t> cursorpos) const
    {
        const auto local = cursorpos - origin;
        const auto restore = [this](int16_t coordinate) {
            return static_cast<int16_t>(std::clamp(std::lround(coordinate / scale), -32768l, 32767l));
        };
        return {restore(local.x()), restore(local.y())};
    }

    Keyboard::Mapping UIKeyConfig::staged_mapping(int32_t keycode) const
    {
        auto it = staged_mappings.find(keycode);
        if (it == staged_mappings.end())
        {
            return {};
        }

        return it->second;
    }

    KeyConfig::Key UIKeyConfig::key_by_position(Point<int16_t> cursorpos) const
    {
        const auto point = authored_position(cursorpos);
        for (const auto& kv : key_bounds)
        {
            if (kv.second.contains(point))
            {
                return kv.first;
            }
        }

        return KeyConfig::LENGTH;
    }

    int32_t UIKeyConfig::unbound_action_by_position(Point<int16_t> cursorpos) const
    {
        const auto point = authored_position(cursorpos);
        for (const auto& kv : unbound_action_pos)
        {
            if (bound_actions.count(kv.first) > 0)
            {
                continue;
            }

            Rectangle<int16_t> rect(kv.second, kv.second + Point<int16_t>(32, 32));
            if (rect.contains(point))
            {
                return kv.first;
            }
        }

        return -1;
    }

    bool UIKeyConfig::is_action_mapping(const Keyboard::Mapping& mapping) const
    {
        if (mapping.type != KeyType::MENU && mapping.type != KeyType::ACTION && mapping.type != KeyType::FACE)
        {
            return false;
        }

        return action_icons.count(mapping.action) > 0;
    }

    KeyType::Id UIKeyConfig::action_type(int32_t action)
    {
        if (action >= FIRST_FACE_ACTION && action <= LAST_FACE_ACTION)
        {
            return KeyType::FACE;
        }

        if (action >= FIRST_ACTION_ACTION && action <= LAST_ACTION_ACTION)
        {
            return KeyType::ACTION;
        }

        if (action >= FIRST_MENU_ACTION && action <= LAST_MENU_ACTION)
        {
            return KeyType::MENU;
        }

        return KeyType::NONE;
    }

    void UIKeyConfig::KeyIcon::drop_on_stage() const
    {
        if (auto keyconfig = UI::get().get_element<UIKeyConfig>())
        {
            keyconfig->unstage_mapping(mapping);
        }
    }

    void UIKeyConfig::KeyIcon::drop_on_bindings(Point<int16_t> cursorposition, bool remove) const
    {
        if (auto keyconfig = UI::get().get_element<UIKeyConfig>())
        {
            if (remove)
            {
                keyconfig->unstage_mapping(mapping);
            }
            else
            {
                keyconfig->stage_mapping(cursorposition, mapping);
            }
        }
    }
}
