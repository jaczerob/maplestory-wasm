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
#include "UIState.h"

#include "Components/EquipTooltip.h"
#include "Components/ItemTooltip.h"
#include "Components/MapTooltip.h"
#include "Components/SkillTooltip.h"
#include "Components/TextTooltip.h"
#include "UITypes/UITouchControls.h"

#include "../Template/EnumMap.h"
#include "../Template/Optional.h"

#include <list>
#include <memory>
#include <unordered_set>

namespace jrc
{
    class UIStateGame : public UIState
    {
    public:
        explicit UIStateGame(bool cash_shop = false);

        void draw(float inter, Point<int16_t> cursor) const override;
        void update() override;

        void doubleclick(Point<int16_t> pos) override;
        void rightclick(Point<int16_t> pos) override;
        void send_key(KeyType::Id type, int32_t action, bool pressed, bool escape) override;
        Cursor::State send_cursor(Cursor::State mst, Point<int16_t> pos) override;
        void send_scroll(Point<int16_t> pos, double yoffset) override;
        void send_close() override;

        void cancel_drag() override;
        void drag_icon(Icon* icon) override;
        void clear_tooltip(Tooltip::Parent parent) override;
        void show_equip(Tooltip::Parent parent, int16_t slot) override;
        void show_item(Tooltip::Parent parent, int32_t itemid) override;
        void show_skill(Tooltip::Parent parent, int32_t skill_id,
            int32_t level, int32_t masterlevel, int64_t expiration) override;
        void show_text(Tooltip::Parent parent, const std::string& text) override;
        void show_map(Tooltip::Parent parent, const std::string& title,
            const std::string& description, int32_t mapid, bool bolded, bool portal) override;

        Iterator pre_add(UIElement::Type type, bool toggled, bool focused) override;
        void remove(UIElement::Type type) override;
        UIElement* get(UIElement::Type type) override;
        UIElement* get_front(const std::list<UIElement::Type>& types) override;
        UIElement* get_front(Point<int16_t> pos) override;
        UIElement* active_modal() override;
        bool touch_controls_pointer(int id, TouchPhase phase, Point<int16_t> pos) override;
        void cancel_touch_controls() override;
        void begin_primary_touch(Point<int16_t> pos) override;
        void validate_primary_touch(Point<int16_t> pos) override;
        void clear_primary_touch() override;
        bool release_game_action(int32_t action) override;
        void send_action(KeyType::Id type, int32_t action, bool pressed) override;

    private:
        void clear_cursors(bool clicked, Point<int16_t> pos, UIElement::Type except);
        void drop_icon(const Icon& icon, Point<int16_t> pos);
        template <class T, typename...Args>
        void emplace(Args&&...args);

        EnumMap<UIElement::Type, UIElement::UPtr, UIElement::NUM_TYPES> elements;
        std::list<UIElement::Type> elementorder;
        UIElement::Type focused;
        UIElement::Type cursor_captured;

        EquipTooltip eqtooltip;
        ItemTooltip ittooltip;
        SkillTooltip sktooltip;
        TextTooltip txttooltip;
        MapTooltip mtooltip;
        Optional<Tooltip> tooltip;
        Tooltip::Parent tooltipparent;

        Optional<Icon> draggedicon;
        bool cash_shop;
        std::unique_ptr<UITouchControls> touch_controls;
        std::unordered_set<int32_t> keyboard_actions;
        bool touch_controls_visible = false;
        UIElement* touch_modal() const;
        bool allows_touch_controls();
        bool dispatch_touch_action(KeyAction::Id action, bool pressed);
        void route_key(KeyType::Id type, int32_t action, bool pressed, bool escape, bool keyboard_input);
        int16_t view_width;
        int16_t view_height;
        uint32_t viewport_revision = 0;
    };
}
