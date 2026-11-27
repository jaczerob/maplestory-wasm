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
#include "UISoftKey.h"

#include "../Components/MapleButton.h"

#include "../../Constants.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>

namespace jrc
{
    UISoftkey::UISoftkey(Callback c, std::function<void()> on_cancel)
        : callback(std::move(c)), cancelled(std::move(on_cancel)) {

        nl::node src = nl::nx::ui["Login.img"]["Common"]["SoftKey"];

        backgrounds = {Texture(src["backgrnd"]), Texture(src["backgrnd2"]), Texture(src["backgrnd3"])};

        buttons[BT_NEXT] = std::make_unique<MapleButton>(src["BtNext"]);
        buttons[BT_BACK] = std::make_unique<MapleButton>(src["BtDel"]);
        buttons[BT_OK] = std::make_unique<MapleButton>(src["BtOK"]);
        buttons[BT_CANCEL] = std::make_unique<MapleButton>(src["BtCancel"]);

        nl::node keys = src["BtNum"];

        for (uint8_t key = 0; key < NUM_KEYS; ++key)
            buttons[BT_0 + key] = std::make_unique<MapleButton>(keys[key]);
        for (const auto& [key, button] : buttons)
            key_art[key] = button->bounds({});

        buttons[BT_OK]->set_state(Button::DISABLED);

        entry = { Text::A11M, Text::LEFT, Text::BLACK };

        shufflekeys();
        update_screen(Constants::viewwidth(), Constants::viewheight());
        active = true;
    }

    void UISoftkey::draw(float alpha) const
    {
        for (const auto& background : backgrounds) background.draw({position, scale, scale});
        draw_buttons(alpha);
        entry.draw(position + Point<int16_t>(std::lround(15 * scale), std::lround(43 * scale)));
    }

    void UISoftkey::update_screen(int16_t, int16_t)
    {
        const auto& usable = Constants::usable_ui();
        const bool touch = Constants::touch_first();
        const int16_t width = touch ? 142 : 140;
        scale = std::min({touch ? 1.6f : 1.0f, usable.width() / 142.0f, usable.height() / 280.0f});
        dimension = Point<int16_t>(std::lround(width * scale), std::lround(280 * scale));
        center_on_screen();
        layout_keys();
    }

    Button::State UISoftkey::button_pressed(uint16_t id)
    {
#ifdef KITTY_TYPED_GAME
        auto& entered = code;
#else
        std::string entered = entry.get_text();
#endif

        switch (id)
        {
        case BT_0:
        case BT_1:
        case BT_2:
        case BT_3:
        case BT_4:
        case BT_5:
        case BT_6:
        case BT_7:
        case BT_8:
        case BT_9:
            if (entered.size() < MAX_SIZE)
            {
                entered.append(std::to_string(id));
                shufflekeys();
            }
            buttons[id]->set_state(Button::NORMAL);
            break;
        case BT_BACK:
            if (entered.size() > 0)
            {
                entered.pop_back();
            }
            buttons[id]->set_state(Button::NORMAL);
            break;
        case BT_CANCEL:
            active = false;
            if (cancelled) cancelled();
            break;
        case BT_OK:
            if (entered.size() >= MIN_SIZE && callback)
            {
                callback(entered);
                active = false;
            }
            break;
        }

        switch (entered.size())
        {
        case MIN_SIZE - 1:
            buttons[BT_OK]->set_state(Button::DISABLED);
            break;
        case MIN_SIZE:
            buttons[BT_OK]->set_state(Button::NORMAL);
            break;
        case MAX_SIZE - 1:
            for (uint8_t i = 0; i < NUM_KEYS; i++)
            {
                buttons[i]->set_state(Button::NORMAL);
            }
            break;
        case MAX_SIZE:
            for (uint8_t i = 0; i < NUM_KEYS; i++)
            {
                buttons[i]->set_state(Button::DISABLED);
            }
            break;
        }

#ifdef KITTY_TYPED_GAME
        if (!active) entered.clear();
        entry.change_text(std::string(entered.size(), '*'));
#else
        entry.change_text(entered);
#endif

        return Button::IDENTITY;
    }

    void UISoftkey::shufflekeys()
    {
        std::vector<uint8_t> reserve;
        for (uint8_t i = 0; i < NUM_KEYS; i++)
        {
            reserve.push_back(i);
        }
        for (uint8_t i = 0; i < NUM_KEYS; i++)
        {
            size_t rand = random.next_int(reserve.size());
            key_slots[i] = reserve[rand];
            reserve.erase(reserve.begin() + rand);
        }
        layout_keys();
    }

    void UISoftkey::layout_keys()
    {
        const bool touch = Constants::touch_first();
        const auto place = [&](uint16_t id, Point<int16_t> offset, int16_t height)
        {
            const auto& art = key_art[id];
            const auto top_left = offset + art.getlt();
            auto* button = static_cast<MapleButton*>(buttons[id].get());
            button->set_position(Point<int16_t>(std::lround(top_left.x() * scale),
                std::lround(top_left.y() * scale)) - art.getlt());
            button->set_size(Point<int16_t>(std::lround(art.width() * scale), std::lround(height * scale)));
        };
        for (uint8_t i = 0; i < NUM_KEYS; ++i)
            place(BT_0 + i, keypos(key_slots[i]), touch ? 34 : key_art[BT_0 + i].height());
        place(BT_NEXT, touch ? Point<int16_t>(2, 0) : Point<int16_t>(), touch ? 34 : key_art[BT_NEXT].height());
        place(BT_BACK, touch ? Point<int16_t>(-1, 0) : Point<int16_t>(), touch ? 34 : key_art[BT_BACK].height());
        place(BT_OK, {72, 235}, key_art[BT_OK].height());
        place(BT_CANCEL, {13, 235}, key_art[BT_CANCEL].height());
    }

    Point<int16_t> UISoftkey::keypos(uint8_t num) const
    {
        const bool touch = Constants::touch_first();
        return Point<int16_t>((touch ? 8 : 12) + (num % 3) * (touch ? 42 : 39), 94 + (num / 3) * 35);
    }
}
