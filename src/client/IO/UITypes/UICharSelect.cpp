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
#include "UICharSelect.h"
#include "../../Net/TypedLogin.h"
#ifdef KITTY_TYPED_GAME
#include "UINotice.h"
#endif

#include "UISoftKey.h"
#include "UICharCreation.h"
#include "UILoginNotice.h"

#include "../UI.h"
#include "../Components/MapleButton.h"
#include "../Components/AreaButton.h"

#include "../../Constants.h"
#include "../../Graphics/GraphicsGL.h"
#include "../../Configuration.h"
#include "../../Audio/Audio.h"
#include "../../Console.h"
#include "../../Character/Job.h"
#include "../../Net/Packets/SelectCharPackets.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
#ifndef KITTY_TYPED_GAME
        constexpr const char* AUTO_PIC = "1010";
#endif
    }

    UICharSelect::UICharSelect(std::vector<CharEntry> cs,
                               uint8_t c,
                               uint8_t s,
                               uint8_t channel_id,
                               int8_t p)
        : characters(cs),        require_pic(p),
          pending_pic_action(PicAction::NONE), pending_pic_cid(-1),
          charcount_absolute(c), slots_absolute(s)
    {
        selected_absolute = Setting<DefaultCharacter>::get().load();
        selected_relative = selected_absolute % PAGESIZE;
        page = std::min<int>(selected_absolute / PAGESIZE, std::max(0, (s - 1) / PAGESIZE));

        nl::node back       = nl::nx::map["Back"]["login.img"]["back"];
        nl::node title      = nl::nx::ui["Login.img"]["Title"];
        nl::node common     = nl::nx::ui["Login.img"]["Common"];
        nl::node charselect = nl::nx::ui["Login.img"]["CharSelect"];

        // Compatibility: base login background exists across more UI.nx variants
        // than Title/worldsel.
        if (back["11"])
        {
            sprites.emplace_back(back["11"], Point<int16_t>(370, 300));
        }
        else if (back["0"])
        {
            sprites.emplace_back(back["0"], Point<int16_t>(370, 300));
        }

        // Keep legacy world-select art as an optional overlay when available.
        if (title["worldsel"])
        {
            sprites.emplace_back(title["worldsel"]);
        }

        if (common["frame"])
        {
            sprites.emplace_back(common["frame"], Point<int16_t>(400, 290));
        }
        else
        {
            Console::get().print("[UICharSelect] Missing Login.img/Common/frame for this UI.nx variant.");
        }

        info_panel = charselect["charInfo"];
#ifdef KITTY_TYPED_GAME
        world_badge[0] = Texture(common["selectWorld"]);
        world_badge[3] = Texture(charselect["selectedWorld"]["ch"][channel_id]);
        world_label = {Text::A13B, Text::LEFT, Text::BLACK, game::TypedLogin::get().world_name(), 136, false};
#else
        world_badge = {Texture(common["selectWorld"]), Texture(charselect["selectedWorld"]["icon"]["15"]),
            Texture(charselect["selectedWorld"]["name"]["15"]), Texture(charselect["selectedWorld"]["ch"][channel_id])};
#endif

        emptyslot = charselect["buyCharacter"];
        nametag   = charselect["nameTag"];

        buttons[BT_SELECTCHAR] = std::make_unique<MapleButton>(charselect["BtSelect"]);
        buttons[BT_CREATECHAR] = std::make_unique<MapleButton>(charselect["BtNew"]);
        buttons[BT_DELETECHAR] = std::make_unique<MapleButton>(charselect["BtDelete"]);
        buttons[BT_PAGELEFT]   = std::make_unique<MapleButton>(charselect["pageL"]);
        buttons[BT_PAGERIGHT]  = std::make_unique<MapleButton>(charselect["pageR"]);

        for (uint8_t i = 0; i < PAGESIZE; ++i)
        {
            buttons[BT_CHAR0 + i] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>(50, 80));
        }

        levelset = { charselect["lv"], Charset::CENTER };

        namelabel = { Text::A18M, Text::CENTER };
        for (size_t i = 0; i < NUM_LABELS; ++i)
        {
            infolabels[i] = { Text::A11M, Text::RIGHT };
        }

        for (const auto& entry : characters)
        {
            charlooks.emplace_back(entry.look);
            nametags.emplace_back(nametag, Text::A13M, Text::WHITE, entry.stats.name);
        }

        update_counts();
        update_selection();

        update_screen(Constants::viewwidth(), Constants::viewheight());
        active    = true;
    }

    void UICharSelect::draw(float alpha) const
    {
        GraphicsGL::get().drawscreenfill(0.0f, 0.0f, 0.0f, 1.0f);
        for (const auto& sprite : sprites) sprite.draw(background_position, alpha);
        info_panel.draw(position + charinfopos);
        for (const auto& badge : world_badge) badge.draw(position + selworldpos);
#ifdef KITTY_TYPED_GAME
        world_label.draw(position + selworldpos + Point<int16_t>(12, 18));
#endif
        draw_buttons(alpha);

        for (uint8_t i = 0; i < charcount_relative; ++i)
        {
            Point<int16_t> charpos = position + get_char_pos(i);
            uint8_t index = i + page * PAGESIZE;
            charlooks[index].draw(charpos, alpha);
            nametags[index].draw(charpos);
        }

        if (selected_relative < charcount_relative)
        {
            const StatsEntry& stats = characters[selected_absolute].stats;

            std::string levelstr = std::to_string(stats.stats[Maplestat::LEVEL]);
            int16_t lvx = levelset.draw(levelstr, position + charinfopos + Point<int16_t>(23, -93));
            levelset.draw('l', position + charinfopos + Point<int16_t>(-7 - lvx / 2, -93));

            namelabel.draw(position + charinfopos + Point<int16_t>(0, -85));

            for (size_t i = 0; i < NUM_LABELS; ++i)
            {
                Point<int16_t> labelpos = position + charinfopos + get_label_pos(i);
                infolabels[i].draw(labelpos);
            }
        }

        for (uint8_t i = charcount_relative; i < slots_relative; ++i)
        {
            Point<int16_t> position_slot = position + get_char_pos(i);
            emptyslot.draw(position_slot, alpha);
        }
    }

    void UICharSelect::update_screen(int16_t width, int16_t height)
    {
        const auto& usable = Constants::usable_ui();
        const bool compact = width < 800 || height < 600 ||
            (Constants::touch_first() && (usable.width() < 800 || usable.height() < 580));
        background_position = Point<int16_t>((width - 800) / 2, (height - 600) / 2);
        if (compact)
        {
            position = usable.getlt();
            dimension = {usable.width(), usable.height()};
            const int16_t roster_width = dimension.x() - 196;
            const int16_t controls_y = dimension.y() - 53;
            const int16_t row_gap = std::max<int16_t>(83, (dimension.y() - 142) / 2);
            roster_first = {static_cast<int16_t>(roster_width / 8), static_cast<int16_t>(controls_y - 14 - row_gap)};
            roster_step = {static_cast<int16_t>(roster_width / 4), row_gap};
            selworldpos = Point<int16_t>((roster_width - world_badge[0].width()) / 2, 5);
            charinfopos = Point<int16_t>(dimension.x() - info_panel.width() / 2 - 6, dimension.y() / 2);
            buttons[BT_CREATECHAR]->set_position(Point<int16_t>(roster_width / 2 - 115, controls_y + 5));
            buttons[BT_DELETECHAR]->set_position(Point<int16_t>(roster_width / 2 + 5, controls_y + 5));
            buttons[BT_PAGELEFT]->set_position(Point<int16_t>(4, controls_y));
            buttons[BT_PAGERIGHT]->set_position(Point<int16_t>(roster_width - 43, controls_y));
        }
        else
        {
            position = background_position;
            dimension = {800, 600};
            roster_first = {130, 250};
            roster_step = {120, 200};
            selworldpos = {578, 112};
            charinfopos = {662, 305};
            buttons[BT_CREATECHAR]->set_position({200, 495});
            buttons[BT_DELETECHAR]->set_position({320, 495});
            buttons[BT_PAGELEFT]->set_position({100, 490});
            buttons[BT_PAGERIGHT]->set_position({490, 490});
        }
        buttons[BT_SELECTCHAR]->set_position(charinfopos + Point<int16_t>(-76, 72));
        for (uint8_t i = 0; i < PAGESIZE; ++i)
            buttons[BT_CHAR0 + i]->set_position(get_char_pos(i) - Point<int16_t>(25, 80));
    }

    void UICharSelect::update()
    {
        UIElement::update();

        emptyslot.update();

        for (auto& chit : charlooks)
        {
            chit.update(Constants::TIMESTEP);
        }
    }

    Button::State UICharSelect::button_pressed(uint16_t bid)
    {
        if (bid >= BT_CHAR0)
        {
            const auto slot = bid - BT_CHAR0;
            if (slot >= charcount_relative) return Button::IDENTITY;
            clear_selection_appearance();
            selected_relative = static_cast<uint8_t>(slot);
            selected_absolute = selected_relative + page * PAGESIZE;
            update_selection();

            return Button::IDENTITY;
        }
        else
        {
            switch (bid)
            {
            case BT_SELECTCHAR:
                send_selection();
                return Button::NORMAL;
            case BT_CREATECHAR:
#ifdef KITTY_TYPED_GAME
                if (charcount_absolute >= slots_absolute || !game::TypedLogin::get().can_create())
                {
                    UI::get().emplace<UILoginNotice>(std::string("Character creation is unavailable."));
                    return Button::NORMAL;
                }
#endif
                active = false;
                UI::get().emplace<UICharcreation>();
                return Button::NORMAL;
            case BT_DELETECHAR:
                send_deletion();
                return Button::PRESSED;
            case BT_PAGERIGHT:
                if (static_cast<int>(page + 1) * PAGESIZE >= slots_absolute) return Button::IDENTITY;
                clear_selection_appearance();
                page++;
                update_counts();
                update_selection();
                return Button::IDENTITY;
            case BT_PAGELEFT:
                if (!page) return Button::IDENTITY;
                clear_selection_appearance();
                page--;
                update_counts();
                update_selection();
                return Button::IDENTITY;
            default:
                return Button::PRESSED;
            }
        }
    }

    void UICharSelect::update_selection()
    {
        if (selected_absolute >= charcount_absolute || selected_relative >= charcount_relative)
        {
            return;
        }

        charlooks[selected_absolute].set_stance(Stance::WALK1);
        nametags[selected_absolute].set_selected(true);

        buttons[BT_CHAR0 + selected_relative]->set_state(Button::PRESSED);
        namelabel.change_text(characters[selected_absolute].stats.name);

        for (size_t i = 0; i < NUM_LABELS; ++i)
        {
            infolabels[i].change_text(get_label_string(i));
        }
    }

    void UICharSelect::clear_selection_appearance()
    {
        if (selected_absolute >= charcount_absolute) return;
        nametags[selected_absolute].set_selected(false);
        charlooks[selected_absolute].set_stance(Stance::STAND1);
        buttons[BT_CHAR0 + selected_relative]->set_state(Button::NORMAL);
    }

    void UICharSelect::update_counts()
    {
        if (page > 0)
        {
            buttons[BT_PAGELEFT]->set_state(Button::NORMAL);
        }
        else
        {
            buttons[BT_PAGELEFT]->set_state(Button::DISABLED);
        }

        const int first_slot = page * PAGESIZE;
        if (first_slot + PAGESIZE < slots_absolute)
        {
            buttons[BT_PAGERIGHT]->set_state(Button::NORMAL);
        }
        else
        {
            buttons[BT_PAGERIGHT]->set_state(Button::DISABLED);
        }

        charcount_relative = std::clamp<int>(charcount_absolute - first_slot, 0, PAGESIZE);
        slots_relative = std::clamp<int>(slots_absolute - first_slot, 0, PAGESIZE);
        if (selected_absolute < first_slot || selected_absolute >= first_slot + charcount_relative)
            selected_absolute = first_slot;
        selected_relative = selected_absolute - first_slot;
        buttons[BT_SELECTCHAR]->set_state(charcount_relative ? Button::NORMAL : Button::DISABLED);

        if (charcount_relative < slots_relative)
        {
            buttons[BT_CREATECHAR]->set_state(Button::NORMAL);
        }
        else
        {
            buttons[BT_CREATECHAR]->set_state(Button::DISABLED);
        }

        if (charcount_relative > 0)
        {
            buttons[BT_DELETECHAR]->set_state(Button::NORMAL);
        }
        else
        {
            buttons[BT_DELETECHAR]->set_state(Button::DISABLED);
        }

        for (uint8_t i = 0; i < PAGESIZE; ++i)
        {
            if (i < charcount_relative)
            {
                buttons[BT_CHAR0 + i]->set_state(Button::NORMAL);
            }
            else
            {
                buttons[BT_CHAR0 + i]->set_state(Button::DISABLED);
            }
        }
    }

    void UICharSelect::dispatch_pic_action(PicAction action, int32_t cid, const std::string& pic, bool auto_submit)
    {
        UI::get().disable();

        if (auto_submit)
        {
            pending_pic_action = action;
            pending_pic_cid = cid;
        }
        else
        {
            clear_pending_pic_request();
        }

        switch (action)
        {
        case PicAction::REGISTER:
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().register_code(cid, pic);
#else
            RegisterPicPacket(cid, pic).dispatch();
#endif
            break;
        case PicAction::SELECT:
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().select_character(cid, pic);
#else
            SelectCharPicPacket(pic, cid).dispatch();
#endif
            break;
        case PicAction::DELETE_CHARACTER:
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().delete_character(cid, pic);
#else
            DeleteCharPacket(pic, cid).dispatch();
#endif
            break;
        case PicAction::NONE:
            clear_pending_pic_request();
            UI::get().enable();
            break;
        }
    }

    void UICharSelect::prompt_pic_entry(PicAction action, int32_t cid)
    {
        clear_pending_pic_request();
        UI::get().emplace<UISoftkey>([this, action, cid](const std::string& pic) {
            dispatch_pic_action(action, cid, pic, false);
        });
    }

    bool UICharSelect::handle_pic_failure(int8_t message, int32_t cid)
    {
        if (pending_pic_action == PicAction::NONE)
        {
            return false;
        }

        if (cid != -1 && pending_pic_cid != cid)
        {
            return false;
        }

        switch (message)
        {
        case UILoginNotice::SECOND_PASSWORD_INCORRECT:
        case UILoginNotice::SECOND_PASSWORD_NOT_DIFFERENT:
            Console::get().print("Auto PIC was rejected. Prompting for manual PIC entry.");
            prompt_pic_entry(pending_pic_action, pending_pic_cid);
            return true;
        default:
            clear_pending_pic_request();
            return false;
        }
    }

    void UICharSelect::clear_pending_pic_request()
    {
        pending_pic_action = PicAction::NONE;
        pending_pic_cid = -1;
    }

    void UICharSelect::send_selection()
    {
        if (selected_relative >= charcount_relative)
        {
            buttons[BT_SELECTCHAR]->set_state(Button::MOUSEOVER);
            return;
        }

        Setting<DefaultCharacter>::get().save(selected_absolute);
        int32_t cid = characters[selected_absolute].cid;
        switch (require_pic)
        {
        case 0:
#ifdef KITTY_TYPED_GAME
            prompt_pic_entry(PicAction::REGISTER, cid);
#else
            dispatch_pic_action(PicAction::REGISTER, cid, AUTO_PIC, true);
#endif
            break;
        case 1:
#ifdef KITTY_TYPED_GAME
            prompt_pic_entry(PicAction::SELECT, cid);
#else
            dispatch_pic_action(PicAction::SELECT, cid, AUTO_PIC, true);
#endif
            break;
        case 2:
            clear_pending_pic_request();
            UI::get().disable();
            Sound(Sound::SELECTCHAR).play();
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().select_character(cid);
#else
            SelectCharPacket(cid).dispatch();
#endif
            break;
        default:
            Console::get().print("require_pic = " + std::to_string(require_pic));
            break;
        }
    }

    void UICharSelect::send_deletion()
    {
        if (selected_relative >= charcount_relative)
        {
            buttons[BT_DELETECHAR]->set_state(Button::MOUSEOVER);
            return;
        }

        int32_t cid = characters[selected_absolute].cid;
#ifdef KITTY_TYPED_GAME
        UI::get().emplace<UIYesNo>("Delete " + characters[selected_absolute].stats.name + "?", [this, cid](bool yes) {
            if (!yes) return;
            if (game::TypedLogin::get().delete_requires_code())
                prompt_pic_entry(PicAction::DELETE_CHARACTER, cid);
            else
                dispatch_pic_action(PicAction::DELETE_CHARACTER, cid, "", false);
        }, "Delete", "Cancel", "Delete character");
#else
        dispatch_pic_action(PicAction::DELETE_CHARACTER, cid, AUTO_PIC, true);
#endif
    }

    void UICharSelect::add_character(CharEntry&& character)
    {
        characters.emplace_back(std::forward<CharEntry>(character));
        const CharEntry& created_character = characters.back();
        charlooks.emplace_back(created_character.look);
        nametags.emplace_back(nametag, Text::A13M, Text::WHITE, created_character.stats.name);

        if (selected_absolute < charlooks.size() - 1)
        {
            charlooks[selected_absolute].set_stance(Stance::STAND1);
            nametags[selected_absolute].set_selected(false);

            if (selected_relative < PAGESIZE)
            {
                buttons[BT_CHAR0 + selected_relative]->set_state(Button::NORMAL);
            }
        }

        charcount_absolute++;
        selected_absolute = charcount_absolute - 1;
        page = selected_absolute / PAGESIZE;
        selected_relative = selected_absolute % PAGESIZE;

        update_counts();
        update_selection();
    }

    void UICharSelect::remove_char(int32_t cid)
    {
        size_t index = 0;
        for (const auto& character : characters)
        {
            if (character.cid == cid)
            {
                break;
            }

            index++;
        }

        if (index == characters.size())
        {
            return;
        }

        clear_selection_appearance();
        if (index < selected_absolute) --selected_absolute;
        characters.erase(characters.begin() + index);
        charlooks.erase(charlooks.begin() + index);
        nametags.erase(nametags.begin() + index);

        charcount_absolute--;
        update_counts();
        update_selection();
    }

    const CharEntry& UICharSelect::get_character(int32_t cid)
    {
        for (const auto& character : characters)
        {
            if (character.cid == cid)
            {
                return character;
            }
        }

        Console::get().print(
            __func__,
            "Warning: Invalid cid (" + std::to_string(cid) + ")"
        );

        static const CharEntry null_entry{ {}, {}, 0 };
        return null_entry;
    }

    std::string UICharSelect::get_label_string(size_t label) const
    {
        const StatsEntry& stats = characters[selected_absolute].stats;
        switch (label)
        {
        case JOB:
            return Job(stats.stats[Maplestat::JOB]).get_name();
        case WORLDRANK:
            return std::to_string(stats.rank.first);
        case JOBRANK:
            return std::to_string(stats.jobrank.first);
        case STR:
            return std::to_string(stats.stats[Maplestat::STR]);
        case DEX:
            return std::to_string(stats.stats[Maplestat::DEX]);
        case INT:
            return std::to_string(stats.stats[Maplestat::INT]);
        case LUK:
            return std::to_string(stats.stats[Maplestat::LUK]);
        default:
            return "";
        }
    }

    Point<int16_t> UICharSelect::get_label_pos(size_t label) const
    {
        switch (label)
        {
        case JOB:
            return { 72, -48 };
        case WORLDRANK:
            return { 72, -24 };
        case JOBRANK:
            return { 72, -4 };
        case STR:
            return { -5, 26 };
        case DEX:
            return { -5, 48 };
        case INT:
            return { 72, 26 };
        case LUK:
            return { 72, 48 };
        default:
            return {};
        }
    }

    Point<int16_t> UICharSelect::get_char_pos(size_t i) const
    {
        return roster_first + Point<int16_t>(roster_step.x() * (i % 4), roster_step.y() * (i / 4));
    }
}
