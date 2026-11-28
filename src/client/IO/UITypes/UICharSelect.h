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
#pragma once
#include "../UIElement.h"

#include "../Components/CharSelectLayout.h"
#include "../Components/MapPrefetch.h"
#include "../Components/TownBackdrop.h"

#include "../../Character/Look/CharLook.h"
#include "../../Graphics/Animation.h"
#include "../../Graphics/Text.h"
#include "../../Net/Login.h"

#include <optional>
#include <vector>

namespace jrc
{
    // Character select: the account's characters standing on a town's ground, an info card with the channel
    // chips, and Start. Empty slots open character creation.
    class UICharSelect : public UIElement
    {
    public:
        static constexpr Type TYPE = CHARSELECT;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        // Channel load the server reports for a full channel.
        static constexpr int32_t FULL_LOAD = 800;

        // channel_loads: the channel loads from the server list; channel: the selected (0-based) one.
        // Draws nothing until its first update has built the town and looks, then replaces the login screen.
        UICharSelect(std::vector<CharEntry> characters,
                     uint8_t count,
                     uint8_t slots,
                     int8_t pic,
                     std::vector<int32_t> channel_loads,
                     uint8_t channel);

        // Shows a character list received again (a channel switch), keeping the town, the looks of characters
        // that kept their place, the selected character and its page.
        void replace_list(std::vector<CharEntry> characters, uint8_t slots, int8_t pic,
                          std::vector<int32_t> channel_loads, uint8_t channel);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        void doubleclick(Point<int16_t> cursorpos) override;
        // Left and right select the previous and next character; Enter starts.
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        Button::State button_pressed(uint16_t id) override;

        // Adds a created character; character creation stays on screen until its look is built.
        void add_character(CharEntry&& character);
        void remove_char(int32_t cid);
        bool handle_pic_failure(int8_t message, int32_t cid = -1);
        void clear_pending_pic_request();

        const CharEntry& get_character(int32_t cid);
        // Index of the selected character; the character count when there is none.
        size_t get_selected() const { return selected; }
        const CharSelectLayout& get_layout() const { return layout; }
        bool has_free_slot() const { return characters.size() < slots; }

        const std::vector<int32_t>& get_channel_loads() const { return channel_loads; }
        uint8_t get_channel() const { return channel; }
        // Re-requests the character list on channel (0-based); false when out of range or a request is in flight.
        bool switch_channel(uint8_t channel);
        // The server refused the requested channel: the screen re-enables, its chip stops pending and a note says so.
        void channel_rejected();
        // The channel whose list is in flight, if any.
        std::optional<uint8_t> get_pending_channel() const { return pending_channel; }

    private:
        enum class PicAction
        {
            NONE,
            REGISTER,
            SELECT,
            DELETE_CHARACTER
        };

        enum Buttons : uint16_t
        {
            BT_START,
            BT_BACK,
            BT_DELETE,
            BT_PAGELEFT,
            BT_PAGERIGHT,
            BT_CHANNEL0 = 8,
            BT_SLOT0 = BT_CHANNEL0 + 64
        };

        void dispatch_pic_action(PicAction action, int32_t cid, const std::string& pic, bool auto_submit);
        void prompt_pic_entry(PicAction action, int32_t cid);
        void send_selection();
        void send_deletion();
        void confirm_deletion();
        void load_art();
        // Removes the screens shown while this one built (login, character creation) and enables input.
        void reveal();
        void layout_controls();
        // Selects a character (clamped), showing its page and prefetching its map.
        void select(size_t index);
        void refresh_card();
        size_t first_slot() const { return page * layout.per_page; }

        void draw_slot(size_t slot, int16_t x, float alpha) const;
        void draw_card() const;

        TownBackdrop town;
        MapPrefetch prefetch;
        CharSelectLayout layout;
        Animation beam;

        std::vector<CharEntry> characters;
        // Looks build in update(), after the character data is readable.
        std::vector<CharLook> charlooks;
        std::vector<Text> tags;
        std::vector<int32_t> channel_loads;
        uint8_t channel = 0;
        std::optional<uint8_t> pending_channel;
        bool channel_refused = false;
        int8_t require_pic = 0;
        PicAction pending_pic_action;
        int32_t pending_pic_cid;
        uint8_t slots = 0;
        size_t selected = 0;
        size_t page = 0;
        bool art_loaded = false;
        bool revealed = false;

        Text title, create, level, name, job, channel_label, note, rank, remove, pill;
        std::vector<Text> stat_names, stat_values, chips;
    };
}
