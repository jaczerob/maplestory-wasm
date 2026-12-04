//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
//////////////////////////////////////////////////////////////////////////////
#include "UIKeyConfig.h"

#include "UINotice.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Net/AccountSettings.h"
#include "../../Net/KeyBindings.h"
#include "../../Net/PetRules.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS metrics: 45 px rows and 28 px key buttons at the 450-tall UI; rows and footer buttons grow to the
        // 44 CSS px touch target.
        constexpr double ROW = 36;
        constexpr double TARGET = 44;
        constexpr double FOOTER = 26;
        constexpr double KEY = 22;
        constexpr double GAP = 6;
        constexpr double INSET = 10;
        constexpr double BAR = 8;
        // Share of a row's width its key button takes.
        constexpr int KEY_PERCENT = 26;
        // SLATE moved 55 % toward white: fixed keys look disabled.
        constexpr Color FIXED_KEY{0xB8C3CFFFu};

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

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

        // A key with its left or right twin: Ctrl, Alt, and Shift bind as pairs.
        std::set<uint8_t> with_twin(uint8_t key)
        {
            static constexpr std::array<std::pair<uint8_t, uint8_t>, 3> twins{{{KeyConfig::LEFT_CONTROL,
                KeyConfig::RIGHT_CONTROL}, {KeyConfig::LEFT_ALT, KeyConfig::RIGHT_ALT},
                {KeyConfig::LEFT_SHIFT, KeyConfig::RIGHT_SHIFT}}};
            for (const auto& [left, right] : twins)
                if (key == left || key == right)
                    return {left, right};
            return {key};
        }

        void erase_mapping_value(std::map<int32_t, Keyboard::Mapping>& mappings, const Keyboard::Mapping& mapping)
        {
            for (auto it = mappings.begin(); it != mappings.end();)
                it = it->second == mapping ? mappings.erase(it) : std::next(it);
        }
    }

    UIKeyConfig::UIKeyConfig(const Inventory&, const Skillbook&)
        : UIPanel("Options", options_sections(), NAVIGATION), keyboard(&UI::get().get_keyboard()),
          hint(Text::A12M, Text::LEFT, Text::WHITE)
    {
        buttons[RESET] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Reset", PanelButton::TERTIARY);
        buttons[DELETE_ALL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Delete All", PanelButton::SECONDARY);
        buttons[SAVE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Save");

        reset_from_keyboard();
        select_tab(static_cast<size_t>(OptionsSection::KEYS));
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    const std::vector<UIKeyConfig::Control>& UIKeyConfig::controls(OptionsSection section)
    {
        using Glyph = UIIcons::Glyph;
        static const std::vector<Control> basic{{"Move Up", {}, "", Glyph::CHEVRON_UP},
            {"Move Down", {}, "", Glyph::CHEVRON_DOWN}, {"Move Left", {}, "", Glyph::CHEVRON_LEFT},
            {"Move Right", {}, "", Glyph::CHEVRON_RIGHT}, {"Attack", {KeyType::ACTION, KeyAction::ATTACK}},
            {"Jump", {KeyType::ACTION, KeyAction::JUMP}}, {"Sit", {KeyType::ACTION, KeyAction::SIT}},
            {"NPC Chat", {KeyType::ACTION, KeyAction::NPCCHAT}}, {"Back", {}, "Esc"}};
        static const std::vector<Control> hotkeys{{"Menu", {KeyType::MENU, KeyAction::MAINMENU}},
            {"Character", {KeyType::MENU, KeyAction::CHARSTATS}}, {"Bag", {KeyType::MENU, KeyAction::INVENTORY}},
            {"Equipment", {KeyType::MENU, KeyAction::EQUIPS}}, {"Skills", {KeyType::MENU, KeyAction::SKILLBOOK}},
            {"Quests", {KeyType::MENU, KeyAction::QUESTLOG}}, {"World Map", {KeyType::MENU, KeyAction::WORLDMAP}},
            {"Minimap", {KeyType::MENU, KeyAction::MINIMAP}}, {"Party", {KeyType::MENU, KeyAction::PARTY}},
            {"Key Settings", {KeyType::MENU, KeyAction::KEYCONFIG}},
            {"Cash Shop", {KeyType::MENU, KeyAction::CASHSHOP}}, {"Trade Market", {KeyType::MENU, KeyAction::MTS}}};
        static const std::vector<Control> chat = [] {
            std::vector<Control> rows{{"All Chat", {KeyType::MENU, KeyAction::CHATALL}},
                {"Party Chat", {KeyType::MENU, KeyAction::CHATPT}}, {"Buddy Chat", {KeyType::MENU, KeyAction::CHATBUDDY}},
                {"Guild Chat", {KeyType::MENU, KeyAction::CHATGUILD}},
                {"Alliance Chat", {KeyType::MENU, KeyAction::CHATALLIANCE}}};
            for (int32_t face = KeyAction::FACE1; face <= KeyAction::FACE7; ++face)
                rows.push_back({"Emote " + std::to_string(face - KeyAction::FACE1 + 1), {KeyType::FACE, face}});
            return rows;
        }();
        static const std::vector<Control> none;
        switch (section)
        {
        case OptionsSection::KEYS: return basic;
        case OptionsSection::HOTKEYS: return hotkeys;
        case OptionsSection::CHAT: return chat;
        default: return none;
        }
    }

    bool UIKeyConfig::quickslot_rows() const
    {
        return selected_tab() == static_cast<size_t>(OptionsSection::QUICK_SLOTS);
    }

    int UIKeyConfig::pet_row(size_t row) const
    {
        return quickslot_rows() && row >= staged_slots.size() && row < rows.size() ?
            static_cast<int>(row - staged_slots.size()) : -1;
    }

    void UIKeyConfig::build_rows()
    {
        rows = controls(static_cast<OptionsSection>(selected_tab()));
        if (quickslot_rows())
            for (size_t slot = 0; slot < staged_slots.size(); ++slot)
                rows.push_back({"Quick Slot " + std::to_string(slot + 1)});
        if (quickslot_rows())
            rows.insert(rows.end(), {{"Pet HP Potion"}, {"Pet MP Potion"}});
        keys.assign(rows.size(), Text(Text::A12B, Text::LEFT, Text::WHITE));
        select(-1);
        scroll.reset();
        layout_content();
        update_keys();
    }

    void UIKeyConfig::tab_changed(size_t tab)
    {
        if (is_key_section(tab))
        {
            shown = tab;
            build_rows();
            return;
        }
        leave_to = static_cast<OptionsSection>(tab);
        select_tab(shown);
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

    void UIKeyConfig::layout_content()
    {
        const auto area = content();
        const bool touch = Constants::touch_first();
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        gap = px(GAP);
        row_height = px(touch ? TARGET : ROW);
        const int footer = px(touch ? TARGET : FOOTER);

        // Footer: Reset on the left; Delete All and Save on the right.
        auto& reset = static_cast<PanelButton&>(*buttons.at(RESET));
        const int reset_right = area.l() + reset.natural_width();
        reset.set_area(rel(make_rect(area.l(), reset_right, area.b() - footer, area.b())));
        PanelButton::place_row({static_cast<PanelButton*>(buttons.at(SAVE).get()),
            static_cast<PanelButton*>(buttons.at(DELETE_ALL).get())},
            rel(make_rect(reset_right + gap, area.r(), area.b() - footer, area.b())));

        // Two columns of rows above the footer, with a scroll bar when they overflow.
        const auto list = make_rect(area.l(), area.r(), area.t(), area.b() - footer - 2 * gap);
        const size_t lines = (rows.size() + 1) / 2;
        visible_lines = static_cast<size_t>(std::max(1, (list.height() + gap) / (row_height + gap)));
        const int bar = lines > visible_lines ? px(BAR) : 0;
        grid = make_rect(list.l(), list.r() - (bar > 0 ? bar + gap : 0), list.t(), list.b());
        scroll.set_area(make_rect(list.r() - bar, list.r(), list.t(),
            list.t() + static_cast<int>(visible_lines) * (row_height + gap) - gap));
        scroll.set_extent(lines, visible_lines);

        const int column = (grid.width() - gap) / 2;
        labels.clear();
        for (const auto& row : rows)
        {
            labels.emplace_back(Text::A13M, Text::LEFT, Text::WHITE, row.label);
            fit_text(labels.back(), static_cast<int16_t>(column * (100 - KEY_PERCENT) / 100 - 3 * px(INSET)));
        }
    }

    void UIKeyConfig::update()
    {
        UIPanel::update();
        update_keys();
    }

    void UIKeyConfig::update_keys()
    {
        for (size_t row = 0; row < rows.size(); ++row)
            if (const auto name = key_label(row); keys[row].get_text() != name)
                keys[row].change_text(name);
    }

    size_t UIKeyConfig::row_count() const
    {
        return rows.size();
    }

    const std::string& UIKeyConfig::row_label(size_t row) const
    {
        return rows.at(row).label;
    }

    bool UIKeyConfig::fixed(size_t row) const
    {
        return row < rows.size() && !quickslot_rows() && rows[row].mapping.type == KeyType::NONE;
    }

    std::string UIKeyConfig::key_label(size_t row) const
    {
        if (row >= rows.size()) return {};
        if (const int pet = pet_row(row); pet >= 0)
            return staged_potions[pet] ? ItemData::get(staged_potions[pet]).get_name() : "";
        if (quickslot_rows()) return Keyboard::display_name(staged_slots[row]);
        if (fixed(row)) return rows[row].fixed_key;
        const auto bound = std::find_if(staged_mappings.begin(), staged_mappings.end(),
            [&](const auto& entry) { return entry.second == rows[row].mapping; });
        return bound == staged_mappings.end() ? "" : Keyboard::display_name(static_cast<uint8_t>(bound->first));
    }

    Rectangle<int16_t> UIKeyConfig::row_bounds(size_t row) const
    {
        const size_t line = row / 2;
        if (row >= rows.size() || line < scroll.first() || line >= scroll.first() + visible_lines) return {};
        const int column = (grid.width() - gap) / 2;
        const int left = grid.l() + static_cast<int>(row % 2) * (column + gap);
        const int top = grid.t() + static_cast<int>(line - scroll.first()) * (row_height + gap);
        return make_rect(left, left + column, top, top + row_height);
    }

    Rectangle<int16_t> UIKeyConfig::key_bounds(size_t row) const
    {
        const auto box = row_bounds(row);
        if (box.empty()) return {};
        const int inset = px(INSET), width = box.width() * KEY_PERCENT / 100;
        const int height = std::min<int>(px(KEY), box.height() - inset);
        const int top = box.get_vertical().center() - height / 2;
        return make_rect(box.r() - inset - width, box.r() - inset, top, top + height);
    }

    int UIKeyConfig::row_at(Point<int16_t> cursorpos) const
    {
        for (size_t row = 0; row < rows.size(); ++row)
            if (row_bounds(row).contains(cursorpos))
                return static_cast<int>(row);
        return -1;
    }

    void UIKeyConfig::draw_content(float) const
    {
        draw_text_in(hint, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);
        for (size_t row = 0; row < rows.size(); ++row)
        {
            const auto box = row_bounds(row);
            if (box.empty()) continue;
            UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS, UIStyle::CARD);
            draw_text_in(labels[row], make_rect(box.l() + px(INSET), box.r(), box.t(), box.b()), Text::LEFT,
                UIStyle::TEXT);

            const auto key = key_bounds(row);
            const bool chosen = static_cast<int>(row) == selected;
            UIStyle::draw_rounded(key, UIStyle::SLOT_RADIUS, chosen ? UIStyle::ORANGE : fixed(row) ? FIXED_KEY :
                static_cast<int>(row) == hovered ? UIStyle::shade(UIStyle::SLATE, 0.06f) : UIStyle::SLATE);
            if (rows[row].glyph)
                UIIcons::draw_glyph(*rows[row].glyph, key);
            else
                draw_text_in(keys[row], key, Text::CENTER);
        }
        scroll.draw();
        // The footer's divider.
        const auto area = content();
        const int line = area.b() - px(Constants::touch_first() ? TARGET : FOOTER) - gap;
        UIStyle::draw_rounded(make_rect(body().l(), body().r(), line, line + 1), 0, UIStyle::DIVIDER);
    }

    void UIKeyConfig::select(int row)
    {
        selected = row >= 0 && static_cast<size_t>(row) < rows.size() && !fixed(static_cast<size_t>(row)) &&
            pet_row(static_cast<size_t>(row)) < 0 ? row : -1;
        hint.change_text(selected >= 0 ? "Press a key for " + rows[selected].label + " (Esc cancels)" : "");
    }

    UIElement::CursorResult UIKeyConfig::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, clicked))
            return {clicked ? Cursor::CLICKING : Cursor::CANCLICK, true};

        const int row = row_at(cursorpos);
        hovered = row;
        if (row < 0)
            return UIPanel::send_window_cursor(clicked, cursorpos);
        if (fixed(static_cast<size_t>(row)))
            return {Cursor::IDLE, true};

        // A held press toggles once.
        const uint64_t press = UI::get().get_cursor_press_id();
        if (clicked && press != row_press)
        {
            row_press = press;
            // A pet potion row takes a dropped item; clicking clears it.
            if (const int pet = pet_row(static_cast<size_t>(row)); pet >= 0)
            {
                dirty = dirty || staged_potions[pet] != 0;
                staged_potions[pet] = 0;
                update_keys();
            }
            else
                select(row == selected ? -1 : row);
        }
        return {clicked ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    bool UIKeyConfig::remove_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        hovered = -1;
        if (scroll.cursor(cursorpos, clicked))
            return clicked;
        return UIPanel::remove_window_cursor(clicked, cursorpos);
    }

    void UIKeyConfig::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
    }

    void UIKeyConfig::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && escape && is_capturing())
            select(-1);
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    bool UIKeyConfig::assign_key(int32_t glfw_key)
    {
        if (!is_capturing())
            return false;

        // Escape and keys outside the maple keymap (arrows, Enter) belong to the game.
        const auto key = keyboard->get_maple_key(glfw_key);
        if (!key || *key == KeyConfig::ESCAPE || !Keyboard::is_bindable_key(*key))
        {
            hint.change_text("That key cannot be changed");
            return false;
        }

        if (quickslot_rows())
            Keyboard::place_quickslot_key(staged_slots, static_cast<size_t>(selected), *key);
        else
            stage_key(*key, rows[selected].mapping);
        select(-1);
        update_keys();
        return true;
    }

    void UIKeyConfig::send_icon(const Icon& dropped, Point<int16_t> cursorpos)
    {
        if (quickslot_rows() && row_at(cursorpos) >= 0)
            dropped.drop_on_bindings(cursorpos, false);
    }

    Button::State UIKeyConfig::button_pressed(uint16_t buttonid)
    {
        select(-1);
        switch (buttonid)
        {
        case RESET:
            UI::get().emplace<UIYesNo>("Reset all keys to their defaults?", [this](bool yes)
            {
                if (yes) reset_to_defaults();
            });
            break;
        case DELETE_ALL:
            UI::get().emplace<UIYesNo>("Delete all key bindings?", [this](bool yes)
            {
                if (yes) clear_bindings();
            });
            break;
        case SAVE:
            apply_staged_mappings();
            UIPanel::close();
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIKeyConfig::stage_key(uint8_t key, Keyboard::Mapping mapping)
    {
        erase_mapping_value(staged_mappings, mapping);
        for (uint8_t target : with_twin(key))
            staged_mappings[target] = mapping;
        dirty = true;
    }

    void UIKeyConfig::stage_mapping(Point<int16_t> cursorposition, Keyboard::Mapping mapping)
    {
        const int row = row_at(cursorposition);
        if (const int pet = row >= 0 ? pet_row(static_cast<size_t>(row)) : -1; pet >= 0)
        {
            const auto& item = ItemData::get(mapping.action);
            if (mapping.type == KeyType::ITEM && pets::potion_slot_item(mapping.action) &&
                (pet == 0 ? item.restores_hp() : item.restores_mp()))
            {
                staged_potions[pet] = mapping.action;
                dirty = true;
                update_keys();
            }
            return;
        }
        if (!quickslot_rows() || row < 0 || mapping.type == KeyType::NONE ||
            staged_mapping(staged_slots[row]) == mapping)
            return;
        stage_key(staged_slots[row], mapping);
        update_keys();
    }

    void UIKeyConfig::unstage_mapping(Keyboard::Mapping mapping)
    {
        if (mapping.type == KeyType::NONE)
            return;
        erase_mapping_value(staged_mappings, mapping);
        dirty = true;
        update_keys();
    }

    void UIKeyConfig::assign_quickslot_mapping(uint8_t key, Keyboard::Mapping mapping)
    {
        if (!Keyboard::is_bindable_key(key) ||
            (mapping.type != KeyType::SKILL && mapping.type != KeyType::ITEM && mapping.type != KeyType::NONE))
        {
            return;
        }

        const std::set<uint8_t> targets = with_twin(key);
        Keyboard& keyboard = UI::get().get_keyboard();
        Updates updates;
        for (const auto& [key_id, current] : keyboard.get_maplekeys())
            if (mapping.type != KeyType::NONE && current == mapping && targets.count(static_cast<uint8_t>(key_id)) == 0)
                updates.emplace_back(key_id, KeyType::NONE, 0);
        for (uint8_t target : targets)
            if (keyboard.get_maple_mapping(target) != mapping)
                updates.emplace_back(target, static_cast<uint8_t>(mapping.type), mapping.action);

        if (!updates.empty())
        {
            key_bindings::change(updates);
            for (const auto& [key_id, type, action] : updates)
            {
                if (type == KeyType::NONE)
                    keyboard.remove(static_cast<uint8_t>(key_id));
                else
                    keyboard.assign(static_cast<uint8_t>(key_id), type, action);
            }
        }

        if (auto config = UI::get().get_element<UIKeyConfig>())
            config->sync_quickslot_mapping(targets, mapping);
    }

    void UIKeyConfig::sync_quickslot_mapping(const std::set<uint8_t>& keys, Keyboard::Mapping mapping)
    {
        erase_mapping_value(staged_mappings, mapping);
        for (uint8_t key : keys)
            staged_mappings[key] = mapping;
        dirty = !pending_updates().empty();
    }

    UIKeyConfig::Updates UIKeyConfig::pending_updates() const
    {
        Updates updates;
        for (int32_t keycode = 1; keycode < KeyConfig::LENGTH; ++keycode)
        {
            const Keyboard::Mapping staged = staged_mapping(keycode);
            if (staged != keyboard->get_maple_mapping(keycode))
                updates.emplace_back(keycode, static_cast<uint8_t>(staged.type), staged.action);
        }
        for (size_t pet = 0; pet < staged_potions.size(); ++pet)
            if (const int32_t id = staged_potions[pet]; id != pets::potions()[pet])
                updates.emplace_back(pets::HP_POTION_KEY + static_cast<int32_t>(pet), id ? pets::POTION_TYPE : 0, id);
        return updates;
    }

    void UIKeyConfig::apply_staged_mappings()
    {
        const Updates updates = pending_updates();
        if (!updates.empty())
            key_bindings::change(updates);
        for (const auto& [keycode, type, action] : updates)
        {
            if (pets::bind_potion(keycode, type, action))
                continue;
            if (type == KeyType::NONE)
                keyboard->remove(static_cast<uint8_t>(keycode));
            else
                keyboard->assign(static_cast<uint8_t>(keycode), type, action);
        }

        if (staged_slots != keyboard->get_quickslots())
        {
            account_settings::save_quickslots(staged_slots);
            keyboard->set_quickslots(staged_slots);
        }
        dirty = false;
    }

    void UIKeyConfig::reset_from_keyboard()
    {
        staged_mappings = keyboard->get_maplekeys();
        staged_slots = keyboard->get_quickslots();
        staged_potions = pets::potions();
        dirty = false;
        select(-1);
    }

    void UIKeyConfig::reset_to_defaults()
    {
        staged_mappings = default_basic_mappings();
        staged_slots = Keyboard::DEFAULT_QUICKSLOTS;
        staged_potions = {};
        dirty = true;
        update_keys();
    }

    void UIKeyConfig::clear_bindings()
    {
        staged_mappings.clear();
        staged_potions = {};
        dirty = true;
        update_keys();
    }

    bool UIKeyConfig::has_unsaved_changes() const
    {
        return dirty || staged_slots != keyboard->get_quickslots();
    }

    void UIKeyConfig::close()
    {
        select(-1);
        if (!has_unsaved_changes())
        {
            leave();
            return;
        }

        UI::get().emplace<UIYesNo>("Save key binding changes?", [this](bool yes) { finish_close(yes); });
    }

    void UIKeyConfig::finish_close(bool save)
    {
        if (save)
            apply_staged_mappings();
        else
            reset_from_keyboard();
        update_keys();
        leave();
    }

    Keyboard::Mapping UIKeyConfig::staged_mapping(int32_t keycode) const
    {
        const auto it = staged_mappings.find(keycode);
        return it == staged_mappings.end() ? Keyboard::Mapping{} : it->second;
    }
}
