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
#include "UIWorldSelect.h"
#include "../../Net/TypedLogin.h"

#include "../../Configuration.h"
#include "../../Graphics/Sprite.h"
#include "../../Graphics/GraphicsGL.h"
#include "../../IO/UI.h"
#include "../../IO/Components/MapleButton.h"
#include "../../IO/Components/AreaButton.h"
#include "../../IO/Components/TwoSpriteButton.h"
#include "../../Net/Packets/LoginPackets.h"

#include "nlnx/nx.hpp"
#include "../../Constants.h"

namespace jrc
{
    namespace
    {
        constexpr Point<int16_t> WORLD_BUTTON{650, 20};
        constexpr Point<int16_t> CHANNEL_PANEL{200, 170};
        constexpr int16_t CHANNEL_ROW_PITCH = 30;
        constexpr uint8_t CHANNEL_COLUMNS = 5;

        class ChannelButton : public TwoSpriteButton
        {
        public:
            ChannelButton(nl::node source)
                : TwoSpriteButton(source["normal"]["0"], source["keyFocused"]["0"], {}),
                  artwork(TwoSpriteButton::bounds({})) {}

            void place(Point<int16_t> anchor, int16_t target_height)
            {
                set_position(anchor);
                extra_height = std::max<int16_t>(0, target_height - artwork.height());
            }

            Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override
            {
                auto lt = parentpos + position + artwork.getlt();
                auto rb = parentpos + position + artwork.getrb();
                lt.shift_y(-extra_height / 2);
                rb.shift_y(extra_height - extra_height / 2);
                return {lt, rb};
            }

        private:
            Rectangle<int16_t> artwork;
            int16_t extra_height = 0;
        };
    }

    UIWorldSelect::UIWorldSelect(std::vector<World> worlds, uint8_t worldcount)
        : UIElement({}, { 800, 600 }) {

        worldid = Setting<DefaultWorld>::get().load();
        channelid = Setting<DefaultChannel>::get().load();

        nl::node back = nl::nx::map["Back"]["login.img"]["back"];
        nl::node worldsrc = nl::nx::ui["Login.img"]["WorldSelect"]["BtWorld"]["release"];
        nl::node channelsrc = nl::nx::ui["Login.img"]["WorldSelect"]["BtChannel"];
        backdrop = {back["11"], Point<int16_t>(370, 300)};
        world_panel = {worldsrc["layer:bg"], Point<int16_t>(650, 45)};
        frame = {nl::nx::ui["Login.img"]["Common"]["frame"], Point<int16_t>(400, 290)};

        buttons[BT_ENTERWORLD] = std::make_unique<MapleButton>(
            channelsrc["button:GoWorld"],
            CHANNEL_PANEL
            );

        if (worldcount == 0 || worlds.empty())
        {
            buttons[BT_ENTERWORLD]->set_state(Button::DISABLED);
            update_screen(Constants::viewwidth(), Constants::viewheight());
            return;
        }

        channel_panel = {channelsrc["layer:bg"], CHANNEL_PANEL};
#ifdef KITTY_TYPED_GAME
        offered_worlds = std::move(worlds);
        worldid = std::min<size_t>(worldid, offered_worlds.size() - 1);
        buttons[BT_WORLD0] = std::make_unique<AreaButton>(WORLD_BUTTON, Point<int16_t>(138, 46));
        world_name = {Text::A13B, Text::LEFT, Text::WHITE};
        configure_channels(offered_worlds[worldid]);
#else
        buttons[BT_WORLD0] = std::make_unique<MapleButton>(worldsrc["button:15"], WORLD_BUTTON);
        buttons[BT_WORLD0]->set_state(Button::PRESSED);
        channel_title = {channelsrc["release"]["layer:15"], CHANNEL_PANEL};
        configure_channels(worlds.front());
#endif
    }

    void UIWorldSelect::configure_channels(const World& world)
    {
        nl::node channelsrc = nl::nx::ui["Login.img"]["WorldSelect"]["BtChannel"];
#ifdef KITTY_TYPED_GAME
        world_name.change_text(world.name + (offered_worlds.size() > 1 ? "  >" : ""));
        for (uint8_t i = 0; i < channelcount; ++i) buttons.erase(BT_CHANNEL0 + i);
        const auto first = std::find_if(world.chloads.begin(), world.chloads.end(), [](int load) { return load >= 0; });
        if (channelid >= world.channelcount || world.chloads[channelid] < 0)
            channelid = static_cast<uint8_t>(first - world.chloads.begin());
        buttons[BT_ENTERWORLD]->set_state(first == world.chloads.end() ? Button::DISABLED : Button::NORMAL);
#endif
        if (channelid >= world.channelcount)
            channelid = 0;

        channelcount = world.channelcount;
        if (!channelcount) buttons[BT_ENTERWORLD]->set_state(Button::DISABLED);
        for (uint8_t i = 0; i < channelcount; ++i)
        {
            nl::node chnode = channelsrc["button:" + std::to_string(i)];
            buttons[BT_CHANNEL0 + i] = std::make_unique<ChannelButton>(chnode);
#ifdef KITTY_TYPED_GAME
            if (world.chloads[i] < 0) {
                buttons[BT_CHANNEL0 + i]->set_active(false);
                continue;
            }
#endif
            if (i == channelid)
                buttons[BT_CHANNEL0 + i]->set_state(Button::PRESSED);
        }
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIWorldSelect::draw(float alpha) const
    {
        GraphicsGL::get().drawscreenfill(0.0f, 0.0f, 0.0f, 1.0f);
        backdrop.draw(position, alpha);
        world_panel.draw(position + world_shift, alpha);
        frame.draw(position, alpha);
        channel_panel.draw(position + channel_shift, alpha);
        channel_title.draw(position + channel_shift, alpha);
        UIElement::draw(alpha);
#ifdef KITTY_TYPED_GAME
        world_name.draw(position + world_shift + WORLD_BUTTON + Point<int16_t>(5, 24));
        world_name.draw(position + channel_shift + CHANNEL_PANEL + Point<int16_t>(14, 11));
#endif
    }

    void UIWorldSelect::update()
    {
        backdrop.update();
        world_panel.update();
        frame.update();
        channel_panel.update();
        channel_title.update();
        UIElement::update();
    }

    void UIWorldSelect::update_screen(int16_t width, int16_t height)
    {
        position = { static_cast<int16_t>((width - dimension.x()) / 2),
            static_cast<int16_t>((height - dimension.y()) / 2) };
        const bool touch = Constants::touch_first();
        const auto& usable = Constants::usable_ui();
        const int16_t row_height = touch ? Constants::ui_pixels(44) : 0;
        const auto row_pitch = std::max<int16_t>(CHANNEL_ROW_PITCH, row_height + 2);
        world_shift = {};
        channel_shift = {};
        if (width < dimension.x() || height < dimension.y() || touch)
        {
            constexpr int16_t CHANNEL_WIDTH = 396;
            constexpr int16_t WORLD_WIDTH = 144;
            constexpr int16_t GAP = 12;
            const bool side_by_side = usable.width() >= CHANNEL_WIDTH + WORLD_WIDTH + GAP;
            const int16_t group_width = side_by_side ? CHANNEL_WIDTH + WORLD_WIDTH + GAP : CHANNEL_WIDTH;
            const auto x = static_cast<int16_t>(usable.l() + (usable.width() - group_width) / 2);
            const auto y = static_cast<int16_t>(usable.t() + std::min<int16_t>(24, usable.height() / 12));
            const auto world_x = static_cast<int16_t>(x + (side_by_side ? CHANNEL_WIDTH + GAP : (CHANNEL_WIDTH - WORLD_WIDTH) / 2));
            world_shift = Point<int16_t>(world_x, y) - position - Point<int16_t>(646, 41);
            channel_shift = Point<int16_t>(x, static_cast<int16_t>(y + (side_by_side ? 0 : 50))) - position - CHANNEL_PANEL;
        }
        if (auto world = buttons.find(BT_WORLD0); world != buttons.end())
            world->second->set_position(WORLD_BUTTON + world_shift);
        buttons.at(BT_ENTERWORLD)->set_position(CHANNEL_PANEL + channel_shift);
        for (uint8_t i = 0; i < channelcount; ++i)
        {
            const auto row_shift = static_cast<int16_t>((i / CHANNEL_COLUMNS) * (row_pitch - CHANNEL_ROW_PITCH));
            auto& button = static_cast<ChannelButton&>(*buttons.at(BT_CHANNEL0 + i));
            button.place(CHANNEL_PANEL + channel_shift + Point<int16_t>(0, row_shift), row_height);
        }
    }

    uint8_t UIWorldSelect::get_world_id() const
    {
        return worldid;
    }

    uint8_t UIWorldSelect::get_channel_id() const
    {
        return channelid;
    }

    Button::State UIWorldSelect::button_pressed(uint16_t id)
    {
        if (id == BT_ENTERWORLD)
        {
            UI::get().disable();

#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().select_channel(worldid, channelid, offered_worlds[worldid].name);
#else
            CharlistRequestPacket(worldid, channelid)
                .dispatch();
#endif

            return Button::PRESSED;
        }
        else if (id >= BT_WORLD0 && id < BT_CHANNEL0)
        {
#ifdef KITTY_TYPED_GAME
            worldid = (worldid + 1) % offered_worlds.size();
            configure_channels(offered_worlds[worldid]);
#else
            if (auto previous = buttons.find(BT_WORLD0 + worldid); previous != buttons.end())
                previous->second->set_state(Button::NORMAL);
            worldid = static_cast<uint8_t>(id - BT_WORLD0);
#endif
            return Button::PRESSED;
        }
        else
        {
            buttons[BT_CHANNEL0 + channelid]->set_state(Button::NORMAL);
            channelid = static_cast<uint8_t>(id - BT_CHANNEL0);
            return Button::PRESSED;
        }
    }
}
