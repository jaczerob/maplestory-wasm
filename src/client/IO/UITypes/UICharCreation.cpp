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

#include "../Components/MapleButton.h"
#include "../UI.h"
#include "../UITypes/UILoginNotice.h"
#include "../UITypes/UICharSelect.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Net/Packets/CharCreationPackets.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr int16_t APPEARANCE_WIDTH = 434;
        constexpr int16_t APPEARANCE_HEADER = 57;
        constexpr int16_t APPEARANCE_FOOTER = 62;
    }

    UICharcreation::UICharcreation()
    {
        nl::node src = nl::nx::ui["Login.img"];
        nl::node bgsrc = nl::nx::map["Back"]["login.img"]["back"];
        nl::node crsrc = src["NewChar"];

        sky = bgsrc["2"];
        cloud = bgsrc["27"];

        sprites.emplace_back(bgsrc["15"], Point<int16_t>(153, 685));
        sprites.emplace_back(bgsrc["16"], Point<int16_t>(200, 400));
        sprites.emplace_back(bgsrc["17"], Point<int16_t>(160, 263));
        sprites.emplace_back(bgsrc["18"], Point<int16_t>(349, 1220));
        sprites.emplace_back(src["Common"]["frame"], Point<int16_t>(400, 290));

        nameboard = crsrc["charName"];

        appearance_board = crsrc["charSet"];
        for (size_t row = 0; row < appearance_rows.size(); ++row)
            appearance_rows[row] = crsrc["avatarSel"][row]["normal"];

        buttons[BT_CHARC_OK] = std::make_unique<MapleButton>(crsrc["BtYes"]);
        buttons[BT_CHARC_CANCEL] = std::make_unique<MapleButton>(crsrc["BtNo"]);
        for (uint16_t id = BT_CHARC_FACEL; id <= BT_CHARC_GEMDERR; ++id)
            buttons[id] = std::make_unique<MapleButton>(crsrc[(id - BT_CHARC_FACEL) % 2 ? "BtRight" : "BtLeft"]);

        namechar = { Text::A13M, Text::LEFT, Text::WHITE, { { 490, 219 }, { 630, 243 } }, 12 };
        namechar.set_browser_input(Textfield::BrowserInput::Text);
        namechar.set_key_callback(KeyAction::RETURN, [this] { button_pressed(BT_CHARC_OK); });
        namechar.set_state(Textfield::FOCUSED);

        facename = { Text::A11M, Text::CENTER, Text::BLACK };
        hairname = { Text::A11M, Text::CENTER, Text::BLACK };
        haircname = { Text::A11M, Text::CENTER, Text::BLACK };
        bodyname = { Text::A11M, Text::CENTER, Text::BLACK };
        topname = { Text::A11M, Text::CENTER, Text::BLACK };
        botname = { Text::A11M, Text::CENTER, Text::BLACK };
        shoename = { Text::A11M, Text::CENTER, Text::BLACK };
        wepname = { Text::A11M, Text::CENTER, Text::BLACK };
        gendername = { Text::A11M, Text::CENTER, Text::BLACK };

#ifdef KITTY_TYPED_GAME
        for (bool f : {false, true})
        {
            auto options = game::TypedLogin::get().creation_options(f);
            if (!options) continue;
            faces[f].assign(options->face_ids, options->face_ids + options->face_ids_count);
            hairs[f].assign(options->hair_ids, options->hair_ids + options->hair_ids_count);
            haircolors[f].assign(options->hair_colors, options->hair_colors + options->hair_colors_count);
            skins[f].assign(options->skin_colors, options->skin_colors + options->skin_colors_count);
            tops[f].assign(options->top_item_ids, options->top_item_ids + options->top_item_ids_count);
            bots[f].assign(options->bottom_item_ids, options->bottom_item_ids + options->bottom_item_ids_count);
            shoes[f].assign(options->shoes_item_ids, options->shoes_item_ids + options->shoes_item_ids_count);
            weapons[f].assign(options->weapon_item_ids, options->weapon_item_ids + options->weapon_item_ids_count);
        }
        female = faces[false].empty();
#else
        nl::node mkinfo = nl::nx::etc["MakeCharInfo.img"]["Info"];
        for (int32_t i = 0; i < 2; i++)
        {
            bool f;
            nl::node mk_n;
            if (i == 0)
            {
                f = true;
                mk_n = mkinfo["CharFemale"];
            }
            else
            {
                f = false;
                mk_n = mkinfo["CharMale"];
            }

            for (auto subnode : mk_n)
            {
                int num = stoi(subnode.name());
                for (auto idnode : subnode)
                {
                    int value = idnode;
                    switch (num)
                    {
                    case 0:
                        faces[f].push_back(value);
                        break;
                    case 1:
                        hairs[f].push_back(value);
                        break;
                    case 2:
                        haircolors[f].push_back(static_cast<uint8_t>(value));
                        break;
                    case 3:
                        skins[f].push_back(static_cast<uint8_t>(value));
                        break;
                    case 4:
                        tops[f].push_back(value);
                        break;
                    case 5:
                        bots[f].push_back(value);
                        break;
                    case 6:
                        shoes[f].push_back(value);
                        break;
                    case 7:
                        weapons[f].push_back(value);
                        break;
                    }
                }
            }
        }

        female = false;
#endif
        randomize_look();

        newchar.set_direction(true);

        update_screen(Constants::viewwidth(), Constants::viewheight());
        active = true;
        cloudfx = 200.0f;
    }

    void UICharcreation::randomize_look()
    {
        hair = randomizer.next_int(hairs[female].size());
        face = randomizer.next_int(faces[female].size());
        skin = randomizer.next_int(skins[female].size());
        haircolor = randomizer.next_int(haircolors[female].size());
        top = randomizer.next_int(tops[female].size());
        bot = randomizer.next_int(bots[female].size());
        shoe = randomizer.next_int(shoes[female].size());
        weapon = randomizer.next_int(weapons[female].size());

        newchar.set_body(skins[female][skin]);
        newchar.set_face(faces[female][face]);
        newchar.set_hair(hairs[female][hair] + haircolors[female][haircolor]);
        newchar.add_equip(tops[female][top]);
        newchar.add_equip(bots[female][bot]);
        newchar.add_equip(shoes[female][shoe]);
        newchar.add_equip(weapons[female][weapon]);

        bodyname.change_text(newchar.get_body()->get_name());
        facename.change_text(newchar.get_face()->get_name());
        hairname.change_text(newchar.get_hair()->get_name());
        haircname.change_text(newchar.get_hair()->getcolor());

        topname.change_text(get_equipname(Equipslot::TOP));
        botname.change_text(get_equipname(Equipslot::PANTS));
        shoename.change_text(get_equipname(Equipslot::SHOES));
        wepname.change_text(get_equipname(Equipslot::WEAPON));
        gendername.change_text(female ? "Female" : "Male");
    }

    Button::State UICharcreation::button_pressed(uint16_t id)
    {
        switch (id)
        {
        case BT_CHARC_OK:
            if (named)
            {
                std::string cname = namechar.get_text();
                uint16_t cjob = 1;
                int32_t cface = faces[female][face];
                int32_t chair = hairs[female][hair];
                uint8_t chairc = haircolors[female][haircolor];
                uint8_t cskin = skins[female][skin];
                int32_t ctop = tops[female][top];
                int32_t cbot = bots[female][bot];
                int32_t cshoe = shoes[female][shoe];
                int32_t cwep = weapons[female][weapon];
#ifdef KITTY_TYPED_GAME
                game::TypedLogin::get().create_character({cname.data(), cjob, female, cskin,
                    cface, chair, chairc, ctop, cbot, cshoe, cwep});
#else
                CreateCharPacket(cname, cjob, cface, chair, chairc, cskin, ctop, cbot, cshoe, cwep, female).dispatch();
#endif
                return Button::PRESSED;
            }
            else
            {
                std::string name = namechar.get_text();
                if (name.size() >= 4)
                {
                    namechar.set_state(Textfield::NORMAL);

                    UI::get().disable();
                    UI::get().focus_textfield(nullptr);
#ifdef KITTY_TYPED_GAME
                    game::TypedLogin::get().check_name(name);
#else
                    NameCharPacket(name).dispatch();
#endif
                    return Button::PRESSED;
                }
                else
                {
                    UI::get().emplace<UILoginNotice>(UILoginNotice::ILLEGAL_NAME);
                    return Button::NORMAL;
                }
            }
        case BT_CHARC_CANCEL:
            if (named)
            {
                buttons[BT_CHARC_CANCEL]->set_state(Button::NORMAL);
                namechar.set_state(Textfield::NORMAL);
                named = false;
                update_screen(Constants::viewwidth(), Constants::viewheight());
                return Button::NORMAL;
            }
            else
            {
                active = false;
                namechar.set_state(Textfield::DISABLED);
                if (auto charselect = UI::get().get_element<UICharSelect>())
                    charselect->makeactive();
                return Button::PRESSED;
            }
        }

        if (id >= BT_CHARC_FACEL && id <= BT_CHARC_GEMDERR)
        {
            switch (id)
            {
            case BT_CHARC_FACEL:
                face = (face > 0) ? face - 1 : faces[female].size() - 1;
                newchar.set_face(faces[female][face]);
                facename.change_text(newchar.get_face()->get_name());
                break;
            case BT_CHARC_FACER:
                face = (face < faces[female].size() - 1) ? face + 1 : 0;
                newchar.set_face(faces[female][face]);
                facename.change_text(newchar.get_face()->get_name());
                break;
            case BT_CHARC_HAIRL:
                hair = (hair > 0) ? hair - 1 : hairs[female].size() - 1;
                newchar.set_hair(hairs[female][hair] + haircolors[female][haircolor]);
                hairname.change_text(newchar.get_hair()->get_name());
                break;
            case BT_CHARC_HAIRR:
                hair = (hair < hairs[female].size() - 1) ? hair + 1 : 0;
                newchar.set_hair(hairs[female][hair] + haircolors[female][haircolor]);
                hairname.change_text(newchar.get_hair()->get_name());
                break;
            case BT_CHARC_HAIRCL:
                haircolor = (haircolor > 0) ? haircolor - 1 : haircolors[female].size() - 1;
                newchar.set_hair(hairs[female][hair] + haircolors[female][haircolor]);
                haircname.change_text(newchar.get_hair()->getcolor());
                break;
            case BT_CHARC_HAIRCR:
                haircolor = (haircolor < haircolors[female].size() - 1) ? haircolor + 1 : 0;
                newchar.set_hair(hairs[female][hair] + haircolors[female][haircolor]);
                haircname.change_text(newchar.get_hair()->getcolor());
                break;
            case BT_CHARC_SKINL:
                skin = (skin > 0) ? skin - 1 : skins[female].size() - 1;
                newchar.set_body(skins[female][skin]);
                bodyname.change_text(newchar.get_body()->get_name());
                break;
            case BT_CHARC_SKINR:
                skin = (skin < skins[female].size() - 1) ? skin + 1 : 0;
                newchar.set_body(skins[female][skin]);
                bodyname.change_text(newchar.get_body()->get_name());
                break;
            case BT_CHARC_TOPL:
                top = (top > 0) ? top - 1 : tops[female].size() - 1;
                newchar.add_equip(tops[female][top]);
                topname.change_text(get_equipname(Equipslot::TOP));
                break;
            case BT_CHARC_TOPR:
                top = (top < tops[female].size() - 1) ? top + 1 : 0;
                newchar.add_equip(tops[female][top]);
                topname.change_text(get_equipname(Equipslot::TOP));
                break;
            case BT_CHARC_BOTL:
                bot = (bot > 0) ? bot - 1 : bots[female].size() - 1;
                newchar.add_equip(bots[female][bot]);
                botname.change_text(get_equipname(Equipslot::PANTS));
                break;
            case BT_CHARC_BOTR:
                bot = (bot < bots[female].size() - 1) ? bot + 1 : 0;
                newchar.add_equip(bots[female][bot]);
                botname.change_text(get_equipname(Equipslot::PANTS));
                break;
            case BT_CHARC_SHOESL:
                shoe = (shoe > 0) ? shoe - 1 : shoes[female].size() - 1;
                newchar.add_equip(shoes[female][shoe]);
                shoename.change_text(get_equipname(Equipslot::SHOES));
                break;
            case BT_CHARC_SHOESR:
                shoe = (shoe < shoes[female].size() - 1) ? shoe + 1 : 0;
                newchar.add_equip(shoes[female][shoe]);
                shoename.change_text(get_equipname(Equipslot::SHOES));
                break;
            case BT_CHARC_WEPL:
                weapon = (weapon > 0) ? weapon - 1 : weapons[female].size() - 1;
                newchar.add_equip(weapons[female][weapon]);
                wepname.change_text(get_equipname(Equipslot::WEAPON));
                break;
            case BT_CHARC_WEPR:
                weapon = (weapon < weapons[female].size() - 1) ? weapon + 1 : 0;
                newchar.add_equip(weapons[female][weapon]);
                wepname.change_text(get_equipname(Equipslot::WEAPON));
                break;
            case BT_CHARC_GENDERL:
            case BT_CHARC_GEMDERR:
                if (faces[!female].empty()) break;
                female = !female;
                randomize_look();
                break;
            }
            return Button::MOUSEOVER;
        }
        return Button::PRESSED;
    }

    UIElement::CursorResult UICharcreation::send_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (Cursor::State new_state = namechar.send_cursor(cursorpos, clicked))
            return { new_state, true };

        if (named && compact && Constants::touch_first())
        {
            const int16_t target_height = std::min(appearance_row_height, Constants::ui_pixels(44));
            const int16_t target_width = Constants::ui_pixels(44);
            for (uint16_t id = BT_CHARC_FACEL; id <= BT_CHARC_GEMDERR; ++id)
            {
                const auto hit = buttons[id]->bounds(position);
                const Point<int16_t> center((hit.l() + hit.r()) / 2, (hit.t() + hit.b()) / 2);
                const Point<int16_t> padding(target_width / 2, target_height / 2);
                if (Rectangle<int16_t>(center - padding, center + padding).contains(cursorpos))
                    return UIElement::send_cursor(clicked, center);
            }
        }
        return UIElement::send_cursor(clicked, cursorpos);
    }

    void UICharcreation::send_naming_result(bool nameused)
    {
        if (named) return;
        buttons[BT_CHARC_OK]->set_state(Button::NORMAL);
        if (nameused) return;
        named = true;
        namechar.set_state(Textfield::DISABLED);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UICharcreation::draw(float alpha) const
    {
        if (sky.width() > 0 && sky.height() > 0)
        {
            for (int32_t y = -100; y < Constants::viewheight(); y += sky.height())
            {
                for (int32_t x = 0; x < Constants::viewwidth(); x += sky.width())
                    sky.draw(Point<int16_t>(static_cast<int16_t>(x), static_cast<int16_t>(y)));
            }
        }

        if (cloud.width() > 0)
        {
            int32_t cloudx = static_cast<int16_t>(cloudfx) % cloud.width();
            for (int32_t x = cloudx - cloud.width(); x < Constants::viewwidth(); x += cloud.width())
                cloud.draw(Point<int16_t>(static_cast<int16_t>(x), 300));
        }

        if (!named)
        {
            nameboard.draw(position + board_position);
            namechar.draw(position);
        }
        else
        {
            draw_appearance_board();
            for (size_t row = 0; row < appearance_rows.size(); ++row)
                appearance_rows[row].draw(position + appearance_row_position(row));
        }

        for (const auto& sprite : sprites) sprite.draw(background_position, alpha);
        draw_buttons(alpha);

        if (named || !compact || dimension.y() >= nameboard.height())
            newchar.draw(DrawArgument(position + preview_position), alpha);

        if (named)
        {
            const std::array<const Text*, APPEARANCE_ROWS> labels = {
                &facename, &hairname, &haircname, &bodyname, &topname, &botname, &shoename, &wepname, &gendername};
            for (size_t row = 0; row < labels.size(); ++row)
                labels[row]->draw(position + appearance_row_position(row) + Point<int16_t>(130, -3));
        }
    }

    void UICharcreation::draw_appearance_board() const
    {
        const auto anchor = position + board_position;
        if (!compact)
        {
            appearance_board.draw(anchor);
            return;
        }

        // Widen the quiet strip between the original title and the corner ornaments.
        const auto strip = [&](int16_t top, int16_t bottom, int16_t y, int16_t height)
        {
            const auto draw_part = [&](int16_t left, int16_t right, int16_t x, int16_t width)
            {
                const Rectangle<int16_t> source(left, right, top, bottom);
                const auto target = anchor + Point<int16_t>(x, y) + appearance_board.get_origin() - source.getlt();
                appearance_board.draw_region({target, Point<int16_t>(width, height)}, source);
            };
            const int16_t end = appearance_board.width();
            const int16_t middle_width = APPEARANCE_WIDTH - end + 1;
            draw_part(0, 146, 0, 146);
            draw_part(146, 147, 146, middle_width);
            draw_part(147, end, 146 + middle_width, end - 147);
        };
        const int16_t rows_height = appearance_row_height * 5;
        strip(42, 99, 0, APPEARANCE_HEADER);
        strip(99, 275, APPEARANCE_HEADER, rows_height);
        strip(275, appearance_board.height(), APPEARANCE_HEADER + rows_height, APPEARANCE_FOOTER);
    }

    Point<int16_t> UICharcreation::appearance_row_position(size_t row) const
    {
        if (!compact) return board_position + Point<int16_t>(11, 102 + row * 19);
        return board_position + Point<int16_t>(12 + (row / 5) * 212,
            APPEARANCE_HEADER + (row % 5) * appearance_row_height + (appearance_row_height - 17) / 2);
    }

    void UICharcreation::update_screen(int16_t width, int16_t height)
    {
        const auto& usable = Constants::usable_ui();
        background_position = Point<int16_t>((width - 800) / 2, (height - 600) / 2);
        compact = width < 800 || height < 600 ||
            (Constants::touch_first() && (usable.width() < 800 || usable.height() < 580));

        if (!compact)
        {
            position = background_position;
            dimension = {800, 600};
            board_position = named ? Point<int16_t>(450, 115) : Point<int16_t>(455, 115);
            preview_position = {360, 348};
            buttons[BT_CHARC_OK]->set_position(named ? Point<int16_t>(486, 445) : Point<int16_t>(482, 292));
            buttons[BT_CHARC_CANCEL]->set_position(named ? Point<int16_t>(560, 445) : Point<int16_t>(555, 292));
        }
        else
        {
            position = usable.getlt();
            dimension = {usable.width(), usable.height()};
            if (named)
            {
                appearance_row_height = std::clamp<int>((dimension.y() - APPEARANCE_HEADER - APPEARANCE_FOOTER) / 5, 20, 56);
                const int16_t pane_height = APPEARANCE_HEADER + 5 * appearance_row_height + APPEARANCE_FOOTER;
                board_position = Point<int16_t>(std::clamp((dimension.x() - APPEARANCE_WIDTH + 92) / 2,
                    0, std::max(0, dimension.x() - APPEARANCE_WIDTH)), std::max(0, (dimension.y() - pane_height) / 2));
                const int16_t actions_y = pane_height - 49;
                buttons[BT_CHARC_OK]->set_position(board_position + Point<int16_t>(132, actions_y));
                buttons[BT_CHARC_CANCEL]->set_position(board_position + Point<int16_t>(222, actions_y));
            }
            else if (dimension.y() < 130)
            {
                board_position = Point<int16_t>(std::max(0, (dimension.x() - nameboard.width() - 180) / 2),
                    dimension.y() / 2 - 116);
                buttons[BT_CHARC_OK]->set_position(Point<int16_t>(board_position.x() + nameboard.width() + 8,
                    std::max(0, dimension.y() / 2 - 20)));
                buttons[BT_CHARC_CANCEL]->set_position(Point<int16_t>(board_position.x() + nameboard.width() + 98,
                    std::max(0, dimension.y() / 2 - 20)));
            }
            else
            {
                const int16_t spare_height = dimension.y() - nameboard.height();
                board_position = Point<int16_t>((dimension.x() - nameboard.width() + 94) / 2,
                    spare_height < 0 ? spare_height : spare_height / 2);
                buttons[BT_CHARC_OK]->set_position(board_position + Point<int16_t>(15, 177));
                buttons[BT_CHARC_CANCEL]->set_position(board_position + Point<int16_t>(101, 177));
            }
            preview_position = Point<int16_t>(std::max(25, board_position.x() / 2), dimension.y() / 2 + 44);
        }

        namechar.set_bounds({board_position + Point<int16_t>(35, 104), board_position + Point<int16_t>(175, 128)});
        for (size_t row = 0; row < appearance_rows.size(); ++row)
        {
            const auto start = appearance_row_position(row);
            const auto id = BT_CHARC_FACEL + row * 2;
            auto* left = static_cast<MapleButton*>(buttons[id].get());
            auto* right = static_cast<MapleButton*>(buttons[id + 1].get());
            left->set_active(named);
            right->set_active(named);
            left->set_position(start + (compact ? Point<int16_t>(58, -4) : Point<int16_t>(60, -1)));
            right->set_position(start + (compact ? Point<int16_t>(173, -4) : Point<int16_t>(184, row == 7 ? -2 : -1)));
            const auto size = compact ? Point<int16_t>(24, 26) : Point<int16_t>();
            left->set_size(size);
            right->set_size(size);
        }
        namechar.update(position);
    }

    void UICharcreation::update()
    {
        UIElement::update();

        newchar.update(Constants::TIMESTEP);
        namechar.update(position);

        cloudfx += 0.25f;
    }

    const std::string& UICharcreation::get_equipname(Equipslot::Id slot) const
    {
        if (int32_t item_id = newchar.get_equips().get_equip(slot))
        {
            return ItemData::get(item_id)
                .get_name();
        }
        else
        {
            static const std::string& nullstr = "Missing name.";
            return nullstr;
        }
    }
}
