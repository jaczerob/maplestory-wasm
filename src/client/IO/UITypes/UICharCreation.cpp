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
#include "UICharCreation.h"
#include "../../Net/TypedLogin.h"

#include "UICharSelect.h"

#include "../UI.h"
#include "../KeyAction.h"
#include "../Components/AreaButton.h"
#include "../Components/PanelShell.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Net/Packets/CharCreationPackets.h"
#include "../../Util/Randomizer.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;
        using Options = CharCreateOptions;

        // Colours from the approved mockup beyond the UIStyle tokens.
        constexpr Color LABEL{0x9FB0C6FFu};
        constexpr Color NOTE{0xFFB08AFFu};
        constexpr Color CAROUSEL{0xFFFFFF12u};
        constexpr Color ARROW{0xFFFFFF1Fu};
        constexpr Color ARROW_HOVER{0xFFFFFF40u};
        constexpr Color SWATCH_EDGE{0xFFFFFF33u};
        constexpr Color TOGGLE_OFF{0x181D25BFu};
        constexpr Color SHADOW{0x00000073u};
        // Swatch fills by skin id and by hair colour id; ids past the tables draw grey.
        constexpr Color SKINS[] = {0xF6DCC4FFu, 0xC9A27CFFu, 0x8A5A33FFu, 0xFBE9D9FFu, 0xB9C7B1FFu, 0xB7CCE6FFu};
        constexpr Color HAIRS[] = {0x2B2E36FFu, 0xE84545FFu, 0xF08A2CFFu, 0xF5C518FFu, 0x36B34AFFu, 0x3C7BE0FFu,
            0x8E5BD0FFu, 0x7A4A2AFFu};
        constexpr Color UNKNOWN{0x8A8F98FFu};

        // The preview stands 1.5 times character select's characters, which stand 1.5 times the town's scale.
        constexpr float PREVIEW_SCALE = 2.25f;
        constexpr uint16_t SWATCH_STRIDE = 32;

        constexpr const char* LABELS[] = {"SKIN", "HAIR", "FACE", "HAIR", "TOP", "BOTTOM", "SHOES", "WEAPON"};

        Rect inset(const Rect& rect, int16_t amount)
        {
            return {static_cast<int16_t>(rect.l() + amount), static_cast<int16_t>(rect.r() - amount),
                static_cast<int16_t>(rect.t() + amount), static_cast<int16_t>(rect.b() - amount)};
        }

        // rect widened by x on both sides and stretched to row's height.
        Rect hit(const Rect& rect, const Rect& row, int16_t x)
        {
            return {static_cast<int16_t>(rect.l() - x), static_cast<int16_t>(rect.r() + x), row.t(), row.b()};
        }

        Color swatch_color(size_t row, int32_t id)
        {
            const auto pick = [id](const auto& table) {
                return id >= 0 && static_cast<size_t>(id) < std::size(table) ? table[id] : UNKNOWN;
            };
            return row == Options::SKIN ? pick(SKINS) : pick(HAIRS);
        }

        std::string name_message(Options::NameError error)
        {
            switch (error)
            {
            case Options::NameError::EMPTY: return "Enter a name.";
            case Options::NameError::SHORT: return "Names need at least 4 characters.";
            case Options::NameError::LONG: return "Names can have at most 12 characters.";
            case Options::NameError::CHARACTERS: return "Use only letters and numbers.";
            case Options::NameError::NONE: break;
            }
            return {};
        }
    }

    UICharcreation::UICharcreation()
        : title(Text::A13B, Text::LEFT, Text::WHITE, "Create Character"),
          heading(Text::A13B, Text::LEFT, Text::WHITE, "Appearance"),
          hint(Text::A12M, Text::LEFT, Text::MUTED, "Enter name"),
          error_label(Text::A11B, Text::LEFT, Text::WHITE)
    {
        for (size_t row = 0; row < CharCreateLayout::ROWS; ++row)
        {
            labels[row] = Text(Text::A11B, Text::LEFT, Text::WHITE, LABELS[row]);
            items[row] = Text(Text::A11B, Text::LEFT, Text::WHITE);
        }

        buttons[BT_CREATE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Create character", PanelButton::PRIMARY);
        buttons[BT_BACK] = std::make_unique<GlyphButton>(UIIcons::Glyph::CHEVRON_LEFT);
        buttons[BT_RANDOM] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Random", PanelButton::TERTIARY);
        buttons[BT_RESET] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Reset", PanelButton::TERTIARY);
        buttons[BT_MALE] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
        buttons[BT_FEMALE] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());

        namechar = {Text::A12M, Text::LEFT, Text::SLATE, {}, Options::MAX_NAME_LENGTH};
        namechar.set_browser_input(Textfield::BrowserInput::Text);
        namechar.set_key_callback(KeyAction::RETURN, [this] { submit(); });
        // Up and Down leave the field for the card rows.
        for (auto key : {KeyAction::UP, KeyAction::DOWN})
            namechar.set_key_callback(key, [this, key] {
                namechar.set_state(Textfield::NORMAL);
                send_key(key, true, false);
            });
        namechar.set_state(Textfield::FOCUSED);

        update_screen(Constants::viewwidth(), Constants::viewheight());
        active = true;
    }

    void UICharcreation::load()
    {
        loaded = true;
#ifdef KITTY_TYPED_GAME
        for (bool female : {false, true})
            if (const auto* offered = game::TypedLogin::get().creation_options(female))
            {
                const auto add = [&](Options::Category category, const int32_t* ids, pb_size_t count) {
                    for (pb_size_t i = 0; i < count; ++i) options.add(female, category, ids[i]);
                };
                add(Options::SKIN, offered->skin_colors, offered->skin_colors_count);
                add(Options::HAIR_COLOR, offered->hair_colors, offered->hair_colors_count);
                add(Options::FACE, offered->face_ids, offered->face_ids_count);
                add(Options::HAIR, offered->hair_ids, offered->hair_ids_count);
                add(Options::TOP, offered->top_item_ids, offered->top_item_ids_count);
                add(Options::BOTTOM, offered->bottom_item_ids, offered->bottom_item_ids_count);
                add(Options::SHOES, offered->shoes_item_ids, offered->shoes_item_ids_count);
                add(Options::WEAPON, offered->weapon_item_ids, offered->weapon_item_ids_count);
            }
        if (!game::TypedLogin::get().creation_options(false)) options.set_female(true);
#else
        nl::node info = nl::nx::etc["MakeCharInfo.img"]["Info"];
        for (bool female : {false, true})
            for (auto list : info[female ? "CharFemale" : "CharMale"])
            {
                const auto category = Options::from_info(std::stoi(list.name()));
                for (auto id : list)
                    options.add(female, category, static_cast<int32_t>(id.get_integer()));
            }
#endif
        refresh_look();
        layout_controls();
    }

    void UICharcreation::update()
    {
        if (!loaded) load();
        UIElement::update();

        town.update();
        newchar.update(Constants::TIMESTEP);
        namechar.update(position);
    }

    void UICharcreation::update_screen(int16_t width, int16_t height)
    {
        position = {};
        dimension = {width, height};
        layout_controls();
    }

    bool UICharcreation::is_in_range(Point<int16_t>) const
    {
        return true;
    }

    void UICharcreation::layout_controls()
    {
        layout = CharCreateLayout::compute(Constants::screen_ui(), Constants::layout_ui(), town.placement().ground);
        const double u = layout.unit;
        const auto U = [u](double units) { return static_cast<int16_t>(std::lround(units * u)); };
        const auto area = [this](uint16_t id, const Rect& rect) {
            auto& button = static_cast<AreaButton&>(*buttons[id]);
            button.set_position(rect.getlt());
            button.set_size({rect.width(), rect.height()});
            button.set_active(!rect.empty());
        };

        static_cast<GlyphButton&>(*buttons[BT_BACK]).place(layout.back, U(14));
        for (auto id : {BT_RANDOM, BT_RESET})
        {
            auto& button = static_cast<PanelButton&>(*buttons[id]);
            button.set_area(id == BT_RANDOM ? layout.random : layout.reset);
            button.set_label_box(static_cast<float>(1.2 * 7.5 * u));
        }
        area(BT_MALE, layout.male);
        area(BT_FEMALE, layout.female);

        // Arrows and swatches of the rows.
        buttons.erase(buttons.lower_bound(BT_ARROW0), buttons.end());
        for (size_t row = 0; row < CharCreateLayout::ROWS; ++row)
        {
            const Rect& bounds = layout.rows[row];
            const auto add = [&](uint16_t id, const Rect& rect) {
                buttons[id] = std::make_unique<AreaButton>(rect.getlt(), Point<int16_t>(rect.width(), rect.height()));
            };
            if (row < CharCreateLayout::SWATCH_ROWS)
            {
                const size_t count = options.options(static_cast<Options::Category>(row)).size();
                for (size_t i = 0; i < count && i < SWATCH_STRIDE; ++i)
                    add(static_cast<uint16_t>(BT_SWATCH0 + row * SWATCH_STRIDE + i), hit(layout.swatch(row, i), bounds, U(2)));
            }
            else
                for (bool next : {false, true})
                    add(static_cast<uint16_t>(BT_ARROW0 + 2 * row + next), hit(layout.arrow(row, next), bounds, U(2)));
        }

        namechar.set_padding(U(7));
        dock();
    }

    void UICharcreation::dock()
    {
        const double u = layout.unit;
        keyboard = Constants::keyboard_open() ? KeyboardBar::compute(Constants::screen_ui(), Constants::usable_ui(), u,
            120, !error.empty()) : KeyboardBar{};
        auto& create = static_cast<PanelButton&>(*buttons[BT_CREATE]);
        create.set_area(keyboard.shown() ? keyboard.button : layout.create);
        create.set_label_box(static_cast<float>((keyboard.shown() ? KeyboardBar::LABEL : 17) * u));
        namechar.set_bounds(keyboard.shown() ? keyboard.field : layout.name);
    }

    void UICharcreation::refresh_look()
    {
        if (!loaded) return;
        newchar.set_body(options.id(Options::SKIN));
        newchar.set_face(options.id(Options::FACE));
        newchar.set_hair(options.id(Options::HAIR) + options.id(Options::HAIR_COLOR));
        for (auto category : {Options::TOP, Options::BOTTOM, Options::SHOES, Options::WEAPON})
        {
            const int32_t id = options.id(category);
            newchar.add_equip(id);
            items[category].change_text(id ? ItemData::get(id).get_name() : std::string());
        }
        items[Options::FACE].change_text(newchar.get_face() ? newchar.get_face()->get_name() : std::string());
        items[Options::HAIR].change_text(newchar.get_hair() ? newchar.get_hair()->get_name() : std::string());
    }

    void UICharcreation::cycle(size_t row, int step)
    {
        if (row >= CharCreateLayout::ROWS) return;
        focus_row = row;
        options.cycle(static_cast<Options::Category>(row), step);
        refresh_look();
    }

    Button::State UICharcreation::button_pressed(uint16_t id)
    {
        if (id >= BT_SWATCH0)
        {
            const size_t row = (id - BT_SWATCH0) / SWATCH_STRIDE, index = (id - BT_SWATCH0) % SWATCH_STRIDE;
            const auto category = static_cast<Options::Category>(row);
            cycle(row, static_cast<int>(index) - static_cast<int>(options.selected(category)));
            return Button::MOUSEOVER;
        }
        if (id >= BT_ARROW0)
        {
            cycle((id - BT_ARROW0) / 2, (id - BT_ARROW0) % 2 ? 1 : -1);
            return Button::MOUSEOVER;
        }

        switch (id)
        {
        case BT_CREATE:
            submit();
            break;
        case BT_BACK:
            go_back();
            break;
        case BT_RANDOM:
            options.randomize([](size_t count) { return Randomizer().next_int<size_t>(count); });
            refresh_look();
            break;
        case BT_RESET:
            options.reset();
            refresh_look();
            break;
        case BT_MALE:
        case BT_FEMALE:
#ifdef KITTY_TYPED_GAME
            if (!game::TypedLogin::get().creation_options(id == BT_FEMALE)) break;
#endif
            options.set_female(id == BT_FEMALE);
            refresh_look();
            layout_controls();
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    UIElement::CursorResult UICharcreation::send_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (Cursor::State state = namechar.send_cursor(cursorpos, clicked))
            return {state, true};
        // Under the keyboard bar the dimmed screen takes no presses.
        if (keyboard.shown() && !keyboard.button.contains(cursorpos))
            return {Cursor::IDLE, true};
        return UIElement::send_cursor(clicked, cursorpos);
    }

    void UICharcreation::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed) return;
        if (escape)
        {
            go_back();
            return;
        }
        switch (keycode)
        {
        case KeyAction::RETURN:
            submit();
            return;
        case KeyAction::UP:
        case KeyAction::DOWN:
            focus_row = keycode == KeyAction::UP ? (focus_row > 0 ? focus_row - 1 : 0) :
                std::min(focus_row + 1, CharCreateLayout::ROWS - 1);
            break;
        case KeyAction::LEFT:
        case KeyAction::RIGHT:
            cycle(focus_row, keycode == KeyAction::LEFT ? -1 : 1);
            break;
        default:
            return;
        }
        keyboard_used = true;
    }

    void UICharcreation::submit()
    {
        if (!pending_name.empty()) return;
        const std::string name = namechar.get_text();
        if (const auto problem = Options::check_name(name); problem != Options::NameError::NONE)
            return show_error(name_message(problem));
        if (auto charselect = UI::get().get_element<UICharSelect>(); charselect && !charselect->has_free_slot())
            return show_error("All character slots are full.");

        show_error({});
        pending_name = name;
        namechar.set_state(Textfield::NORMAL);
        UI::get().disable();
#ifdef KITTY_TYPED_GAME
        game::TypedLogin::get().check_name(name);
#else
        NameCharPacket(name).dispatch();
#endif
    }

    void UICharcreation::send_naming_result(bool used)
    {
        if (pending_name.empty() || creating) return;
        if (used)
        {
            pending_name.clear();
            namechar.set_state(Textfield::FOCUSED);
            return show_error("That name is already taken.");
        }

        creating = true;
        UI::get().disable();
#ifdef KITTY_TYPED_GAME
        game::TypedLogin::get().create_character({pending_name.data(), 1, options.is_female(), options.id(Options::SKIN),
            options.id(Options::FACE), options.id(Options::HAIR), options.id(Options::HAIR_COLOR), options.id(Options::TOP),
            options.id(Options::BOTTOM), options.id(Options::SHOES), options.id(Options::WEAPON)});
#else
        CreateCharPacket(pending_name, 1, options.id(Options::FACE), options.id(Options::HAIR),
            static_cast<uint8_t>(options.id(Options::HAIR_COLOR)), static_cast<uint8_t>(options.id(Options::SKIN)),
            options.id(Options::TOP), options.id(Options::BOTTOM), options.id(Options::SHOES),
            options.id(Options::WEAPON), options.is_female()).dispatch();
#endif
    }

    bool UICharcreation::creation_refused()
    {
        if (!creating) return false;
        creating = false;
        pending_name.clear();
        show_error("The server could not create this character.");
        return true;
    }

    void UICharcreation::go_back()
    {
        active = false;
        namechar.set_state(Textfield::DISABLED);
        if (auto charselect = UI::get().get_element<UICharSelect>())
            charselect->makeactive();
    }

    void UICharcreation::show_error(const std::string& text)
    {
        error = text;
        error_label.change_text(text);
        dock();
    }

    void UICharcreation::draw(float alpha) const
    {
        town.draw(alpha);
        draw_preview(alpha);

        const double u = layout.unit;
        const auto box = [u](double size) { return static_cast<float>(1.2 * size * u); };
        const int16_t shadow = static_cast<int16_t>(std::max(1.0, u));
        const Rect& t = layout.title;
        TypeRole::draw_box(title, {t.l(), t.r(), static_cast<int16_t>(t.t() + shadow), static_cast<int16_t>(t.b() + shadow)},
            box(13), Text::LEFT, UIStyle::SHADOW);
        TypeRole::draw_box(title, t, box(13), Text::LEFT);

        draw_card();
        // Create joins the keyboard bar, over the dimmed screen.
        for (const auto& [id, button] : buttons)
            if (!keyboard.shown() || id != BT_CREATE) button->draw(position);
        if (!keyboard.shown()) return;
        keyboard.draw(Constants::screen_ui(), u, namechar, hint, error_label);
        buttons.at(BT_CREATE)->draw(position);
    }

    void UICharcreation::draw_preview(float alpha) const
    {
        const double u = layout.unit;
        const auto U = [u](double units) { return static_cast<int16_t>(std::lround(units * u)); };
        const auto box = [u](double size) { return static_cast<float>(1.2 * size * u); };

        UIStyle::draw_shadow(layout.shadow, SHADOW);
        set_draw_transform({PREVIEW_SCALE * town.placement().transform.scale, static_cast<float>(layout.preview_x),
            static_cast<float>(layout.ground)});
        newchar.draw(DrawArgument(), alpha);
        set_draw_transform();

        for (bool female : {false, true})
        {
            const Rect& toggle = female ? layout.female : layout.male;
            const bool chosen = options.is_female() == female;
            const auto state = buttons.at(female ? BT_FEMALE : BT_MALE)->get_state();
            Color fill = chosen ? UIStyle::STEEL : TOGGLE_OFF;
            if (!chosen && state == Button::MOUSEOVER) fill = UIStyle::shade(UIStyle::SLATE, -0.2f);
            if (chosen)
            {
                UIStyle::draw_rounded(toggle, U(6), UIStyle::STEEL_EDGE);
                UIStyle::draw_rounded({toggle.l(), toggle.r(), toggle.t(), static_cast<int16_t>(toggle.b() - U(2))},
                    U(6), fill);
            }
            else
                UIStyle::draw_rounded(toggle, U(6), fill);
            UIIcons::draw_glyph_in(female ? UIIcons::Glyph::FEMALE : UIIcons::Glyph::MALE,
                UIIcons::centered_square(toggle, U(12)), Color::WHITE);
        }

        const Rect& field = layout.name;
        UIStyle::draw_rounded(field, U(5), UIStyle::CARD);
        if (namechar.get_state() == Textfield::FOCUSED)
            UIStyle::draw_outline(field, U(5), std::max<int16_t>(1, U(1)), UIStyle::STEEL);
        else if (namechar.empty())
            draw_text_in(hint, {static_cast<int16_t>(field.l() + U(7)), field.r(), field.t(), field.b()}, Text::LEFT);
        // A field docked in the keyboard bar also draws here, so the dimmed screen keeps its text.
        namechar.draw(position + field.getlt() - namechar.get_bounds().getlt());

        if (error.empty()) return;
        // The error on a dark pill under the field, as wide as its text.
        const float scale = error_label.metrics().ascent + error_label.metrics().descent > 0 ?
            box(8) / (error_label.metrics().ascent + error_label.metrics().descent) : 1.0f;
        const int16_t width = static_cast<int16_t>(std::min<double>(layout.error.width(),
            error_label.width() * scale + 12 * u));
        const int16_t left = static_cast<int16_t>(layout.preview_x - width / 2);
        const Rect pill(left, static_cast<int16_t>(left + width), layout.error.t(), layout.error.b());
        UIStyle::draw_rounded(pill, U(4), UIStyle::HUD_STRONG);
        TypeRole::draw_box(error_label, inset(pill, U(1)), box(8), Text::CENTER, NOTE);
    }

    void UICharcreation::draw_card() const
    {
        const double u = layout.unit;
        const auto U = [u](double units) { return static_cast<int16_t>(std::lround(units * u)); };
        const auto box = [u](double size) { return static_cast<float>(1.2 * size * u); };
        UIStyle::draw_rounded(layout.card, U(9), UIStyle::HUD_STRONG);
        TypeRole::draw_box(heading, layout.heading, box(11), Text::LEFT);
        if (!loaded) return;

        for (size_t row = 0; row < CharCreateLayout::ROWS; ++row)
        {
            const Rect& bounds = layout.rows[row];
            const bool focused = keyboard_used && row == focus_row;
            if (row < CharCreateLayout::SWATCH_ROWS)
            {
                TypeRole::draw_box(labels[row], {bounds.l(), static_cast<int16_t>(bounds.l() + U(36)), bounds.t(),
                    bounds.b()}, box(7), Text::LEFT, LABEL);
                const auto category = static_cast<Options::Category>(row);
                const auto& ids = options.options(category);
                for (size_t i = 0; i < ids.size() && i < SWATCH_STRIDE; ++i)
                {
                    const Rect swatch = layout.swatch(row, i);
                    const int16_t edge = std::max<int16_t>(1, static_cast<int16_t>(std::lround(1.4 * u)));
                    if (i == options.selected(category))
                    {
                        UIStyle::draw_circle(inset(swatch, static_cast<int16_t>(-std::max<int16_t>(1, U(1.2)))),
                            UIStyle::STEEL);
                        UIStyle::draw_circle(swatch, Color::WHITE);
                    }
                    else
                        UIStyle::draw_circle(swatch, SWATCH_EDGE);
                    UIStyle::draw_circle(inset(swatch, edge), swatch_color(row, ids[i]));
                }
                if (focused)
                    UIStyle::draw_outline(inset(bounds, static_cast<int16_t>(-U(1))), U(4), std::max<int16_t>(1, U(1)),
                        UIStyle::STEEL);
                continue;
            }

            UIStyle::draw_rounded(bounds, U(4), CAROUSEL);
            if (focused)
                UIStyle::draw_outline(bounds, U(4), std::max<int16_t>(1, U(1)), UIStyle::STEEL);
            TypeRole::draw_box(labels[row], {static_cast<int16_t>(bounds.l() + U(5)),
                static_cast<int16_t>(bounds.l() + U(41)), bounds.t(), bounds.b()}, box(7), Text::LEFT, LABEL);
            TypeRole::draw_box(items[row], layout.item(row), box(8), Text::LEFT);
            for (bool next : {false, true})
            {
                const Rect arrow = layout.arrow(row, next);
                const auto found = buttons.find(static_cast<uint16_t>(BT_ARROW0 + 2 * row + next));
                const bool hovered = found != buttons.end() && found->second->get_state() == Button::MOUSEOVER;
                UIStyle::draw_rounded(arrow, U(3), hovered ? ARROW_HOVER : ARROW);
                UIIcons::draw_glyph_in(next ? UIIcons::Glyph::CHEVRON_RIGHT : UIIcons::Glyph::CHEVRON_LEFT,
                    UIIcons::centered_square(arrow, U(9)), Color::WHITE);
            }
        }
    }
}
