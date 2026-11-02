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
#include "UIStatusBar.h"
#include "UIHudMenus.h"
#include "UIKeyConfig.h"

#include "../UI.h"
#include "../HudStyle.h"
#include "../Components/MapleButton.h"

#include "../../Character/ExpTable.h"
#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Data/SkillData.h"
#include "../../Graphics/Geometry.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <limits>

namespace jrc
{
    constexpr Point<int16_t> UIStatusbar::DIMENSION;

    namespace
    {
        std::string fit_label(const std::string& value, Text::Font font, int16_t max_width)
        {
            Text measured(font, Text::LEFT, Text::WHITE, value);
            if (measured.width() <= max_width) return value;
            std::string result = value;
            while (!result.empty())
            {
                size_t cut = result.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(result[cut]) & 0xC0) == 0x80)
                    --cut;
                result.erase(cut);
                measured.change_text(result + "...");
                if (measured.width() <= max_width) return measured.get_text();
            }
            return "";
        }
    }

    UIStatusbar::UIStatusbar(const CharStats& st, const CharLook* character_look)
        : UIElement({}, DIMENSION), stats(st), look(character_look), keyboard(&UI::get().get_keyboard()), chatbar({})
    {
        nl::node mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
        nl::node frame_source = nl::nx::ui["UIToolTip.img"]["Item"]["Frame2"];
        player_frame = MapleFrame(frame_source);
        player_background = nl::nx::ui["UIWindow2.img"]["MiniMap"]["MaxMap"]["n"];
        for (int i = 0; i < 3; ++i)
        {
            const auto bounds = player_frame.bounds({}, player_frame_size.x(), player_frame_size.y());
            if (bounds.width() <= 0 || bounds.height() <= 0) break;
            player_frame_size += Point<int16_t>{
                static_cast<int16_t>(UIHudLayout::PLAYER_WIDTH - bounds.width()),
                static_cast<int16_t>(UIHudLayout::PLAYER_HEIGHT - bounds.height())};
        }

        gaugebackground = Texture(mainbar["gaugeBackgrd"]);
        level_background = Texture(mainbar["lvBacktrnd"]);
        level_cover = Texture(mainbar["lvCover"]);

        expbar = {
            mainbar.resolve("gauge/exp/0"),
            mainbar.resolve("gauge/exp/1"),
            mainbar.resolve("gauge/exp/2"),
            308, 0.0f
        };
        hpbar = {
            mainbar.resolve("gauge/hp/0"),
            mainbar.resolve("gauge/hp/1"),
            mainbar.resolve("gauge/hp/2"),
            137, 0.0f
        };
        mpbar = {
            mainbar.resolve("gauge/mp/0"),
            mainbar.resolve("gauge/mp/1"),
            mainbar.resolve("gauge/mp/2"),
            137, 0.0f
        };

        exptext   = { Text::A11M, Text::RIGHT, Text::WHITE };
        hptext    = { Text::A11M, Text::RIGHT, Text::WHITE };
        mptext    = { Text::A11M, Text::RIGHT, Text::WHITE };
        leveltext = { Text::A11M, Text::LEFT, Text::WHITE };

        joblabel  = { Text::A11M, Text::LEFT, Text::YELLOW };
        namelabel = { Text::A13M, Text::LEFT, Text::WHITE  };

        const auto icon_size = Texture(mainbar["BtStat"]["normal"]["0"]).get_dimensions();
        for (const auto& [id, asset] : ICON_BUTTONS)
            buttons[id] = std::make_unique<MapleButton>(mainbar[asset], Point<int16_t>{}, icon_size);
        const auto character_slot = buttons.at(BT_CHARACTER)->bounds({});
        const auto notice_origin = Texture(mainbar["notice"]).get_origin();
        notice = Sprite(mainbar["notice"], {
            Point<int16_t>(static_cast<int16_t>(character_slot.l() - icon_size.x()), character_slot.t()) + notice_origin,
            icon_size});

        buttons[BT_CASHSHOP]  = std::make_unique<MapleButton>(mainbar["BtCashShop"]);
        buttons[BT_TRADE]     = std::make_unique<MapleButton>(mainbar["BtMTS"]);
        buttons[BT_MENU]      = std::make_unique<MapleButton>(mainbar["BtMenu"]);
        buttons[BT_OPTIONS]   = std::make_unique<MapleButton>(mainbar["BtSystem"]);

        nl::node quickslot_src = mainbar["quickSlot"];
        quickslot = Texture(quickslot_src["quickSlot"]);
        buttons[BT_QSOPEN] = std::make_unique<MapleButton>(quickslot_src["BtOpen"]);
        buttons[BT_QSCLOSE] = std::make_unique<MapleButton>(quickslot_src["BtClose"]);
        buttons[BT_QSCLOSE]->set_active(false);

        for (int key = 1; key < 256; ++key)
        {
            if (!Keyboard::is_bindable_key(static_cast<uint8_t>(key)))
            {
                continue;
            }

            const std::string name = Keyboard::display_name(static_cast<uint8_t>(key));
            if (!name.empty())
            {
                quickslot_key_labels.emplace(static_cast<uint8_t>(key), Text(Text::A11M, Text::CENTER, Text::WHITE, name, 30));
            }
        }

        update_stat_labels();
        update_layout_position();
        update_quickslot_icons();
    }

    void UIStatusbar::draw(float alpha) const
    {
        if (is_modern())
        {
            draw_modern(alpha);
            return;
        }
        if (quickslot_open)
        {
            quickslot.draw(DrawArgument(position + Point<int16_t>(right_offset, 0)));
            draw_quickslot_icons();
        }

        const auto gauge_origin = gaugebackground.get_origin();
        auto draw_gauge_region = [&](int16_t source_left, int16_t source_right,
            int16_t destination_left, int16_t destination_width)
        {
            gaugebackground.draw_region({
                {static_cast<int16_t>(destination_left + gauge_origin.x() - source_left), position.y()},
                {destination_width, 0}},
                {source_left, source_right, 0, gaugebackground.height()});
        };
        const int16_t mp_track_left = static_cast<int16_t>(gauge_left + 28 + hp_track_width + 31);
        draw_gauge_region(0, 28, gauge_left, 28);
        draw_gauge_region(28, 168, static_cast<int16_t>(gauge_left + 28), hp_track_width);
        draw_gauge_region(168, 199, static_cast<int16_t>(gauge_left + 28 + hp_track_width), 31);
        draw_gauge_region(199, 339, mp_track_left, mp_track_width);
        notice.draw(position + Point<int16_t>(right_offset, 0), alpha);
        auto draw_identity_texture = [&](const Texture& texture, int16_t width, int16_t fixed_left, int16_t cap)
        {
            const auto origin = texture.get_origin();
            const int16_t inset = level_background.get_origin().x() - origin.x();
            auto region = [&](int16_t source_left, int16_t source_right, int16_t target_left, int16_t target_width)
            {
                texture.draw_region({
                    {static_cast<int16_t>(identity_left + inset + target_left + origin.x() - source_left), position.y()},
                    {target_width, 0}},
                    {source_left, source_right, 0, texture.height()});
            };
            const int16_t left_width = std::min<int16_t>(fixed_left, std::max<int16_t>(0, width - cap));
            if (left_width > 0) region(0, left_width, 0, left_width);
            if (width > left_width + cap)
                region(fixed_left, static_cast<int16_t>(texture.width() - cap), fixed_left,
                    static_cast<int16_t>(width - left_width - cap));
            if (cap > 0 && width >= cap)
                region(static_cast<int16_t>(texture.width() - cap), texture.width(),
                    static_cast<int16_t>(width - cap), cap);
        };
        draw_identity_texture(level_background, identity_width, 76, 2);
        draw_identity_texture(level_cover, std::max<int16_t>(0, identity_width - 4), 76, 0);
        draw_buttons(alpha);

        expbar.draw({static_cast<int16_t>(gauge_left + 28), static_cast<int16_t>(position.y() - 15)});
        hpbar.draw({static_cast<int16_t>(gauge_left + 28), static_cast<int16_t>(position.y() - 31)});
        mpbar.draw({mp_track_left, static_cast<int16_t>(position.y() - 31)});

        // Text positions include a line box; keep each baseline inside its gauge.
        exptext.draw({static_cast<int16_t>(gauge_left + gauge_width - 3),
            static_cast<int16_t>(position.y() - 4 - exptext.height())});
        hptext.draw({static_cast<int16_t>(gauge_left + 28 + hp_track_width - 3),
            static_cast<int16_t>(position.y() - 20 - hptext.height())});
        mptext.draw({static_cast<int16_t>(mp_track_left + mp_track_width - 3),
            static_cast<int16_t>(position.y() - 20 - mptext.height())});
        leveltext.draw({static_cast<int16_t>(identity_left + 31),
            static_cast<int16_t>(position.y() - 13 - leveltext.height())});

        const int16_t name_left = static_cast<int16_t>(31 + leveltext.width() + 12);
        joblabel.draw({static_cast<int16_t>(identity_left + name_left), static_cast<int16_t>(position.y() - 21)});
        namelabel.draw({static_cast<int16_t>(identity_left + name_left), static_cast<int16_t>(position.y() - 36)});

        chatbar.draw(alpha);
    }

    void UIStatusbar::update()
    {
        UIElement::update();
        notice.update();
        update_stat_labels();
        update_layout_position();

        chatbar.update();

        expbar.update(getexppercent());
        hpbar.update(gethppercent());
        mpbar.update(getmppercent());

        for (auto iter : message_cooldowns)
        {
            iter.second -= Constants::TIMESTEP;
        }

        update_quickslot_icons();
    }

    void UIStatusbar::update_layout_position()
    {
        if (is_modern())
        {
            layout_modern();
            return;
        }
        for (auto& [id, button] : buttons)
            if (id != BT_QSOPEN && id != BT_QSCLOSE) button->set_active(true);
        buttons.at(BT_QSOPEN)->set_active(!quickslot_open);
        buttons.at(BT_QSCLOSE)->set_active(quickslot_open);
        position = {512,
            static_cast<int16_t>(Constants::viewheight() - Constants::VIEWYOFFSET)};
        dimension = {Constants::viewwidth(), DIMENSION.y()};
        int16_t dock_right = std::numeric_limits<int16_t>::min();
        for (const auto& button : buttons)
            dock_right = std::max(dock_right, button.second->bounds(position).r());
        right_offset = static_cast<int16_t>(right_offset + Constants::viewwidth() - dock_right);
        for (auto& button : buttons)
            button.second->set_position({right_offset, 0});
        const auto icon_anchor = buttons.at(ICON_BUTTONS.back().first)->bounds(position);
        int16_t icon_left = static_cast<int16_t>(icon_anchor.r() -
            static_cast<int16_t>(ICON_BUTTONS.size() + 1) * icon_anchor.width());
        for (const auto& icon : ICON_BUTTONS)
        {
            if (icon.first == BT_CHARACTER) icon_left = static_cast<int16_t>(icon_left + icon_anchor.width());
            auto& button = buttons.at(icon.first);
            const auto bounds = button->bounds(position);
            button->set_position({static_cast<int16_t>(right_offset + icon_left - bounds.l()),
                static_cast<int16_t>(icon_anchor.t() - bounds.t())});
            icon_left = static_cast<int16_t>(icon_left + icon_anchor.width());
        }
        const int16_t shop_left = buttons.at(BT_CASHSHOP)->bounds(position).l();
        const int16_t available = std::max<int16_t>(0, shop_left);
        const int16_t hp_track_min = std::max<int16_t>(137, static_cast<int16_t>(hptext.width() + 6));
        const int16_t mp_track_min = std::max<int16_t>(137, static_cast<int16_t>(mptext.width() + 6));
        const int16_t exp_track_min = static_cast<int16_t>(exptext.width() + 6);
        const int16_t gauge_min = std::max<int16_t>(
            static_cast<int16_t>(59 + hp_track_min + mp_track_min),
            static_cast<int16_t>(28 + exp_track_min));
        const int16_t name_left = static_cast<int16_t>(31 + leveltext.width() + 12);
        const int16_t label_width = static_cast<int16_t>(std::max(namelabel.width(), joblabel.width()));
        const int16_t identity_min = static_cast<int16_t>(name_left + label_width + 8);
        const int16_t min_chat = std::min<int16_t>(200, std::max<int16_t>(140,
            static_cast<int16_t>(available - gauge_min - identity_min)));
        const int16_t label_space = std::max<int16_t>(0,
            static_cast<int16_t>(available - min_chat - gauge_min - name_left - 8));
        if (label_width > label_space)
        {
            namelabel.change_text(fit_label(stats.get_name(), Text::A13M, label_space));
            joblabel.change_text(fit_label(stats.get_jobname(), Text::A11M, label_space));
        }
        identity_width = static_cast<int16_t>(name_left + std::max(namelabel.width(), joblabel.width()) + 8);
        const int16_t max_chat = std::max<int16_t>(140,
            static_cast<int16_t>(available - identity_width - gauge_min));
        chat_width = std::min<int16_t>(502, max_chat);
        identity_left = chat_width;
        gauge_left = static_cast<int16_t>(identity_left + identity_width);
        gauge_width = std::max<int16_t>(0, static_cast<int16_t>(shop_left - gauge_left));
        const int16_t available_tracks = std::max<int16_t>(0, static_cast<int16_t>(gauge_width - 59));
        hp_track_width = std::clamp<int16_t>(available_tracks / 2, hp_track_min,
            std::max<int16_t>(hp_track_min, static_cast<int16_t>(available_tracks - mp_track_min)));
        mp_track_width = std::max<int16_t>(0, static_cast<int16_t>(available_tracks - hp_track_width));
        expbar.set_width(std::max<int16_t>(1, static_cast<int16_t>(gauge_width - 28)));
        hpbar.set_width(hp_track_width);
        mpbar.set_width(mp_track_width);
        chatbar.set_width(chat_width);
        chatbar.set_position({static_cast<int16_t>(chat_width + 10), static_cast<int16_t>(position.y() + 35)});
    }

    bool UIStatusbar::is_modern() const
    {
        return hud_style() == HudStyle::MODERN;
    }

    void UIStatusbar::layout_modern()
    {
        const int16_t width = Constants::viewwidth();
        const int16_t height = Constants::viewheight();
        position = {static_cast<int16_t>(width / 2), static_cast<int16_t>(height - 80)};
        dimension = {width, DIMENSION.y()};

        for (auto& [id, button] : buttons)
            button->set_active(id == BT_CASHSHOP || id == BT_TRADE || id == BT_MENU || id == BT_OPTIONS);
        const std::array<uint16_t, 4> ids{BT_CASHSHOP, BT_TRADE, BT_MENU, BT_OPTIONS};
        int16_t action_width = 12;
        for (uint16_t id : ids) action_width = static_cast<int16_t>(action_width + buttons.at(id)->width());
        modern_layout.update(width, height, action_width);
        const auto relative_frame = player_frame.bounds({}, player_frame_size.x(), player_frame_size.y());
        player_frame_anchor = {
            static_cast<int16_t>(modern_layout.left - relative_frame.l()),
            static_cast<int16_t>(8 - relative_frame.t())};
        const auto frame_bounds = player_frame.bounds(player_frame_anchor,
            player_frame_size.x(), player_frame_size.y());
        if (frame_bounds.width() > 0 && frame_bounds.height() > 0)
            modern_layout.player_panel = frame_bounds;
        const auto panel = modern_layout.player_panel;
        const int16_t gauge_center = static_cast<int16_t>(panel.l() + 67 + 203 / 2);
        const int16_t level_left = static_cast<int16_t>(panel.r() - 10 - leveltext.width());
        const int16_t name_width = std::max<int16_t>(0,
            static_cast<int16_t>(2 * (level_left - 8 - gauge_center)));
        if (namelabel.width() > name_width)
            namelabel.change_text(fit_label(stats.get_name(), Text::A13M, name_width));
        if (exptext.width() > modern_layout.exp_width - 8)
            exptext.change_text(fit_label(exptext.get_text(), Text::A11M, modern_layout.exp_width - 8));
        int16_t button_x = modern_layout.action_left;
        const int16_t dock_bottom = static_cast<int16_t>(modern_layout.exp_top - 4);
        for (uint16_t id : ids)
        {
            auto& button = buttons.at(id);
            button->set_position({});
            const auto current_bounds = button->bounds(position);
            const int16_t target_x = button_x;
            const int16_t target_y = static_cast<int16_t>(dock_bottom - button->height());
            button->set_position({static_cast<int16_t>(target_x - current_bounds.l()),
                static_cast<int16_t>(target_y - current_bounds.t())});
            button_x = static_cast<int16_t>(button_x + button->width() + 4);
        }
        chatbar.set_width(modern_layout.chat_width);
        chatbar.set_position(modern_layout.chat_position);
        expbar.set_width(modern_layout.exp_width);
        hpbar.set_width(203);
        mpbar.set_width(203);
    }

    void UIStatusbar::draw_modern(float alpha) const
    {
        const auto panel = player_panel_bounds();
        // Use the minimap header's translucent interior without its top and bottom rails.
        player_background.draw_region({{static_cast<int16_t>(panel.l() + 6),
            static_cast<int16_t>(panel.t() + 6 - 14)},
            {static_cast<int16_t>(panel.width() - 12), static_cast<int16_t>(panel.height() - 12)}},
            {0, 1, 14, 15});
        player_frame.draw_border(player_frame_anchor, player_frame_size.x(), player_frame_size.y());
        const Rectangle<int16_t> portrait_box{static_cast<int16_t>(panel.l() + 10),
            static_cast<int16_t>(panel.l() + 58), static_cast<int16_t>(panel.t() + 8),
            static_cast<int16_t>(panel.t() + 56)};
        if (look)
        {
            DrawArgument portrait({static_cast<int16_t>(panel.l() + 31),
                static_cast<int16_t>(portrait_box.b() + 22)}, true);
            portrait = portrait.with_clip(portrait_box);
            look->draw_head(portrait, alpha);
        }

        constexpr int16_t gauge_x_offset = 67;
        constexpr int16_t gauge_width = 203;
        const int16_t gauge_x = static_cast<int16_t>(panel.l() + gauge_x_offset);
        const int16_t gauge_center = static_cast<int16_t>(gauge_x + gauge_width / 2);
        namelabel.draw({static_cast<int16_t>(gauge_center - namelabel.width() / 2),
            static_cast<int16_t>(panel.t() + 3)});
        leveltext.draw({static_cast<int16_t>(panel.r() - 10 - leveltext.width()), static_cast<int16_t>(panel.t() + 3)});

        constexpr int16_t track_height = 16;
        const int16_t mp_top = static_cast<int16_t>(panel.b() - 23);
        const int16_t hp_top = static_cast<int16_t>(mp_top - 19);
        const auto gauge_origin = gaugebackground.get_origin();
        auto draw_gauge_track = [&](int16_t y)
        {
            gaugebackground.draw_region({
                {static_cast<int16_t>(gauge_x + gauge_origin.x() - 199),
                    static_cast<int16_t>(y + gauge_origin.y())},
                {gauge_width, 0}},
                {199, 339, 0, track_height});
        };
        draw_gauge_track(hp_top);
        draw_gauge_track(mp_top);
        hpbar.draw({gauge_x, static_cast<int16_t>(hp_top + 3)});
        mpbar.draw({gauge_x, static_cast<int16_t>(mp_top + 3)});
        hptext.draw({static_cast<int16_t>(gauge_x + gauge_width / 2 + hptext.width() / 2),
            static_cast<int16_t>(hp_top + (track_height - hptext.height()) / 2 - 2)});
        mptext.draw({static_cast<int16_t>(gauge_x + gauge_width / 2 + mptext.width() / 2),
            static_cast<int16_t>(mp_top + (track_height - mptext.height()) / 2 - 2)});

        gaugebackground.draw_region({
            {static_cast<int16_t>(modern_layout.left + gauge_origin.x() - 199),
                static_cast<int16_t>(modern_layout.exp_top + gauge_origin.y() - 16)},
            {modern_layout.exp_width, 0}},
            {199, 339, 16, 31});
        expbar.draw({static_cast<int16_t>(modern_layout.left + 1), static_cast<int16_t>(modern_layout.exp_top + 3)});
        exptext.draw({static_cast<int16_t>(modern_layout.left + modern_layout.exp_width / 2 + exptext.width() / 2),
            static_cast<int16_t>(modern_layout.exp_top + (UIHudLayout::EXP_HEIGHT - exptext.height()) / 2)});
        draw_quickslot_icons();
        draw_buttons(alpha);
        chatbar.draw(alpha);
    }

    void UIStatusbar::update_stat_labels()
    {
        namelabel.change_text(stats.get_name());
        joblabel.change_text(stats.get_jobname());
        std::string expstring = std::to_string(100 * getexppercent());
        exptext.change_text(std::to_string(stats.get_exp()) + "[" +
            expstring.substr(0, expstring.find('.') + 3) + "%]");
        hptext.change_text("[" + std::to_string(stats.get_stat(Maplestat::HP)) + "/" +
            std::to_string(stats.get_total(Equipstat::HP)) + "]");
        mptext.change_text("[" + std::to_string(stats.get_stat(Maplestat::MP)) + "/" +
            std::to_string(stats.get_total(Equipstat::MP)) + "]");
        leveltext.change_text((is_modern() ? "Lv. " : "") +
            std::to_string(stats.get_stat(Maplestat::LEVEL)));
    }

    Button::State UIStatusbar::button_pressed(uint16_t id)
    {
        switch (id)
        {
        case BT_TRADE:
            UI::get().send_menu(KeyAction::MTS);
            return Button::NORMAL;
        case BT_MENU:
            UI::get().send_menu(KeyAction::MAINMENU);
            return Button::NORMAL;
        case BT_OPTIONS:
            UI::get().emplace<UISystemMenu>(system_menu_anchor());
            return Button::NORMAL;
        case BT_QSOPEN:
            toggle_quickslot();
            return Button::NORMAL;
        case BT_QSCLOSE:
            toggle_quickslot();
            return Button::NORMAL;
        case BT_CASHSHOP:
            UI::get().send_menu(KeyAction::CASHSHOP);
            return Button::NORMAL;
        case BT_CHARACTER:
        case BT_STATS:
            UI::get().send_menu(KeyAction::CHARSTATS);
            return Button::NORMAL;
        case BT_QUEST:
            UI::get().send_menu(KeyAction::QUESTLOG);
            return Button::NORMAL;
        case BT_INVENTORY:
            UI::get().send_menu(KeyAction::INVENTORY);
            return Button::NORMAL;
        case BT_EQUIPS:
            UI::get().send_menu(KeyAction::EQUIPS);
            return Button::NORMAL;
        case BT_SKILL:
            UI::get().send_menu(KeyAction::SKILLBOOK);
            return Button::NORMAL;
        default:
            return Button::PRESSED;
        }
    }

    void UIStatusbar::toggle_quickslot()
    {
        if (is_modern()) return;
        quickslot_open = !quickslot_open;
        buttons[BT_QSOPEN]->set_active(!quickslot_open);
        buttons[BT_QSCLOSE]->set_active(quickslot_open);
        buttons[BT_QSOPEN]->set_state(Button::NORMAL);
        buttons[BT_QSCLOSE]->set_state(Button::NORMAL);
    }

    Point<int16_t> UIStatusbar::menu_anchor() const
    {
        const Rectangle<int16_t> bounds = buttons.at(BT_MENU)->bounds(position);
        return { static_cast<int16_t>((bounds.l() + bounds.r()) / 2),
                 static_cast<int16_t>((bounds.t() + bounds.b()) / 2) };
    }

    Point<int16_t> UIStatusbar::system_menu_anchor() const
    {
        const Rectangle<int16_t> bounds = buttons.at(BT_OPTIONS)->bounds(position);
        return { static_cast<int16_t>((bounds.l() + bounds.r()) / 2),
                 static_cast<int16_t>((bounds.t() + bounds.b()) / 2) };
    }

    Rectangle<int16_t> UIStatusbar::player_panel_bounds() const
    {
        return modern_layout.player_panel;
    }

    bool UIStatusbar::is_in_range(Point<int16_t> cursorpos) const
    {
        if (chatbar.is_in_range(cursorpos))
            return true;

        if (is_modern())
        {
            if (quickslot_by_position(cursorpos) >= 0)
                return true;
            for (uint16_t id : {BT_CASHSHOP, BT_TRADE, BT_MENU, BT_OPTIONS})
                if (buttons.at(id)->is_active() && buttons.at(id)->bounds(position).contains(cursorpos)) return true;
            return false;
        }

        if (Rectangle<int16_t>({identity_left, static_cast<int16_t>(position.y() - 33)},
            {static_cast<int16_t>(identity_left + identity_width), static_cast<int16_t>(position.y() - 1)})
            .contains(cursorpos))
            return true;
        if (Rectangle<int16_t>({gauge_left, static_cast<int16_t>(position.y() - 33)},
            {static_cast<int16_t>(gauge_left + gauge_width), static_cast<int16_t>(position.y() - 1)})
            .contains(cursorpos))
            return true;

        if (quickslot_open && quickslot_bounds().contains(cursorpos))
            return true;

        for (const auto& button : buttons)
            if (button.second->is_active() && button.second->bounds(position).contains(cursorpos))
                return true;

        return false;
    }

    bool UIStatusbar::remove_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (chatbar.remove_cursor(clicked, cursorpos))
        {
            return true;
        }

        return UIElement::remove_cursor(clicked, cursorpos);
    }

    UIElement::CursorResult UIStatusbar::send_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        if (chatbar.is_in_range(cursorpos))
        {
            if (CursorResult child_result = chatbar.send_cursor(pressed, cursorpos))
            {
                return child_result;
            }

            return UIElement::send_cursor(pressed, cursorpos);
        }

        chatbar.send_cursor(pressed, cursorpos);
        if (CursorResult result = UIElement::send_cursor(pressed, cursorpos))
        {
            return result;
        }

        if ((is_modern() && quickslot_by_position(cursorpos) >= 0) ||
            (!is_modern() && quickslot_open && quickslot_bounds().contains(cursorpos)))
        {
            return {Cursor::IDLE, true};
        }
        return {};
    }

    void UIStatusbar::send_icon(const Icon& dropped, Point<int16_t> cursorpos)
    {
        if (!is_modern() && !quickslot_open)
        {
            return;
        }

        int slot = quickslot_by_position(cursorpos);
        Keyboard::Mapping mapping = dropped.get_key_mapping();
        if (slot < 0 || static_cast<size_t>(slot) >= keyboard->get_quickslots().size() ||
            (mapping.type != KeyType::SKILL && mapping.type != KeyType::ITEM))
        {
            return;
        }

        UIKeyConfig::assign_quickslot_mapping(keyboard->get_quickslots()[slot], mapping);
    }

    void UIStatusbar::update_quickslot_icons()
    {
        const Keyboard::Quickslots& keys = keyboard->get_quickslots();
        nl::node action_icons = nl::nx::ui["UIWindow.img"]["KeyConfig"]["icon"];

        for (size_t slot = keys.size(); slot < quickslot_icons.size(); ++slot)
        {
            quickslot_icons[slot].reset();
            displayed_quickslots[slot] = 0;
        }

        for (size_t slot = 0; slot < std::min(keys.size(), quickslot_icons.size()); ++slot)
        {
            Keyboard::Mapping mapping = keyboard->get_maple_mapping(keys[slot]);
            if (quickslot_icons_loaded && displayed_quickslots[slot] == keys[slot] &&
                quickslot_mappings[slot] == mapping)
            {
                continue;
            }

            displayed_quickslots[slot] = keys[slot];
            quickslot_mappings[slot] = mapping;
            quickslot_icons[slot].reset();

            Texture texture;
            if (mapping.type == KeyType::SKILL && mapping.action > 0)
            {
                texture = SkillData::get(mapping.action).get_icon(SkillData::NORMAL);
            }
            else if (mapping.type == KeyType::ITEM && mapping.action > 0)
            {
                const ItemData& item = ItemData::get(mapping.action);
                if (item)
                {
                    texture = item.get_icon(false);
                }
            }
            else if ((mapping.type == KeyType::MENU || mapping.type == KeyType::ACTION || mapping.type == KeyType::FACE) &&
                     mapping.action >= 0 && mapping.action <= 106)
            {
                nl::node icon = action_icons[std::to_string(mapping.action)];
                if (icon)
                {
                    texture = Texture(icon);
                }
            }

            if (texture.is_valid())
            {
                quickslot_icons[slot] = std::make_unique<Icon>(
                    std::make_unique<Icon::NullType>(), texture, -1
                );
            }
        }

        quickslot_icons_loaded = true;
    }

    void UIStatusbar::draw_quickslot_icons() const
    {
        if (is_modern())
        {
            for (size_t slot = 0; slot < 12; ++slot)
            {
                const auto cell = modern_layout.quickslot_cells[slot];
                const int16_t x = cell.l();
                const int16_t y = cell.t();
                const int16_t source_x = static_cast<int16_t>(7 + slot % 4 * 33);
                const int16_t source_y = static_cast<int16_t>(16 + slot / 6 * 33);
                const auto origin = quickslot.get_origin();
                quickslot.draw_region({{static_cast<int16_t>(x + origin.x() - source_x),
                    static_cast<int16_t>(y + origin.y() - source_y)}}, {source_x,
                    static_cast<int16_t>(source_x + 30), source_y, static_cast<int16_t>(source_y + 30)});
                if (quickslot_icons[slot]) quickslot_icons[slot]->draw({x, y});
                if (auto label = quickslot_key_labels.find(displayed_quickslots[slot]); label != quickslot_key_labels.end())
                {
                    ColorBox(30, 16, Geometry::BLACK, 0.6f).draw({x, y});
                    label->second.draw({static_cast<int16_t>(x + 15), static_cast<int16_t>(y + 12 - label->second.height())});
                }
            }
            return;
        }
        const Point<int16_t> origin = position + Point<int16_t>(right_offset, 0) - quickslot.get_origin();
        for (size_t slot = 0; slot < 8; ++slot)
        {
            Point<int16_t> slot_position = origin + Point<int16_t>(
                7 + static_cast<int16_t>(slot % 4) * 33,
                16 + static_cast<int16_t>(slot / 4) * 33
            );

            if (quickslot_icons[slot])
            {
                quickslot_icons[slot]->draw(slot_position);
            }

            if (auto label = quickslot_key_labels.find(displayed_quickslots[slot]);
                label != quickslot_key_labels.end())
            {
                ColorBox(30, 16, Geometry::BLACK, 0.6f).draw(slot_position);
                label->second.draw(slot_position + Point<int16_t>(15, 12 - label->second.height()));
            }
        }
    }

    int UIStatusbar::quickslot_by_position(Point<int16_t> cursorpos) const
    {
        if (is_modern())
        {
            for (int slot = 0; slot < 12; ++slot)
            {
                if (modern_layout.quickslot_cells[slot].contains(cursorpos)) return slot;
            }
            return -1;
        }
        const Point<int16_t> origin = position + Point<int16_t>(right_offset, 0) - quickslot.get_origin();
        for (int slot = 0; slot < 8; ++slot)
        {
            Point<int16_t> slot_position = origin + Point<int16_t>(
                7 + static_cast<int16_t>(slot % 4) * 33,
                16 + static_cast<int16_t>(slot / 4) * 33
            );
            if (Rectangle<int16_t>(slot_position, slot_position + Point<int16_t>(30, 30)).contains(cursorpos))
            {
                return slot;
            }
        }
        return -1;
    }

    Rectangle<int16_t> UIStatusbar::quickslot_bounds() const
    {
        if (is_modern())
            return modern_layout.quickslots;
        const Point<int16_t> top_left = position + Point<int16_t>(right_offset, 0) - quickslot.get_origin();
        return {top_left, top_left + quickslot.get_dimensions()};
    }

    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType type)
    {
        chatbar.send_line(line, type);
    }

    void UIStatusbar::focus_chatfield()
    {
        chatbar.focus_chatfield();
    }

    void UIStatusbar::set_chat_target(UIChatbar::ChatTarget target)
    {
        chatbar.set_chat_target(target);
    }

    void UIStatusbar::cycle_chat_target()
    {
        chatbar.cycle_chat_target();
    }

    void UIStatusbar::set_pending_party_invite(int32_t party_id, const std::string& inviter)
    {
        chatbar.set_pending_party_invite(party_id, inviter);
    }

    void UIStatusbar::clear_pending_party_invite()
    {
        chatbar.clear_pending_party_invite();
    }

    void UIStatusbar::set_party_state(int32_t party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members)
    {
        chatbar.set_party_state(party_id, leader_id, members);
    }

    void UIStatusbar::clear_party_state()
    {
        chatbar.clear_party_state();
    }

    void UIStatusbar::set_party_leader(int32_t leader_id)
    {
        chatbar.set_party_leader(leader_id);
    }

    void UIStatusbar::update_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp)
    {
        chatbar.update_party_member_hp(cid, hp, max_hp);
    }

    int32_t UIStatusbar::get_party_id() const
    {
        return chatbar.get_party_id();
    }

    int32_t UIStatusbar::get_party_leader_id() const
    {
        return chatbar.get_party_leader_id();
    }

    int32_t UIStatusbar::get_pending_party_invite_id() const
    {
        return chatbar.get_pending_party_invite_id();
    }

    const std::string& UIStatusbar::get_pending_party_inviter() const
    {
        return chatbar.get_pending_party_inviter();
    }

    const std::vector<UIChatbar::PartyMember>& UIStatusbar::get_party_members() const
    {
        return chatbar.get_party_members();
    }

    void UIStatusbar::display_message(Messages::Type line, UIChatbar::LineType type)
    {
        if (message_cooldowns[line] > 0)
        {
            return;
        }

        std::string message{ Messages::messages[line] };
        chatbar.send_line(message, type);

        message_cooldowns[line] = MESSAGE_COOLDOWN;
    }

    float UIStatusbar::getexppercent() const
    {
        int16_t level = stats.get_stat(Maplestat::LEVEL);
        if (level >= ExpTable::LEVELCAP)
        {
            return 0.0f;
        }

        int64_t exp = stats.get_exp();
        return std::clamp(static_cast<float>(
            static_cast<double>(exp) / ExpTable::values[level]
        ), 0.0f, 1.0f);
    }

    float UIStatusbar::gethppercent() const
    {
        int16_t hp = stats.get_stat(Maplestat::HP);
        int32_t maxhp = stats.get_total(Equipstat::HP);

        return maxhp > 0 ? std::clamp(static_cast<float>(hp) / maxhp, 0.0f, 1.0f) : 0.0f;
    }

    float UIStatusbar::getmppercent() const
    {
        int16_t mp = stats.get_stat(Maplestat::MP);
        int32_t maxmp = stats.get_total(Equipstat::MP);

        return maxmp > 0 ? std::clamp(static_cast<float>(mp) / maxmp, 0.0f, 1.0f) : 0.0f;
    }
}
