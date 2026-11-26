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
#include "UIStateGame.h"
#include "UITypes/UICashShop.h"
#include "UITypes/UIMTS.h"
#include "../Gameplay/CashShop.h"
#include "UI.h"

#include "UITypes/UIStatusMessenger.h"
#include "UITypes/UIStatusBar.h"
#include "UITypes/UIBuffList.h"
#include "UITypes/UINpcTalk.h"
#include "UITypes/UIShop.h"
#include "UITypes/UIStorage.h"
#include "UITypes/UIStatsInfo.h"
#include "UITypes/UIItemInventory.h"
#include "UITypes/UIEquipInventory.h"
#include "UITypes/UIParty.h"
#include "UITypes/UIMiniMap.h"
#include "UITypes/UISkillBook.h"
#include "UITypes/UIKeyConfig.h"
#include "UITypes/UIWorldMap.h"
#include "UITypes/UIQuestLog.h"
#include "UITypes/UIQuestTracker.h"
#include "UITypes/UIHudMenus.h"
#include "UITypes/UIPlayerStatus.h"
#include "UITypes/UIHudButtons.h"
#include "UITypes/UIActionBar.h"
#include "UITypes/UIAutoBattleButton.h"
#include "UITypes/UIPartyButton.h"
#include "Components/UnifiedHudLayout.h"

#include "../Constants.h"
#include "../Character/Inventory/InventoryType.h"
#include "../Gameplay/Stage.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        Tooltip::Parent tooltip_parent_for_type(UIElement::Type type)
        {
            switch (type)
            {
            case UIElement::EQUIPINVENTORY:
                return Tooltip::EQUIPINVENTORY;
            case UIElement::ITEMINVENTORY:
                return Tooltip::ITEMINVENTORY;
            case UIElement::SKILLBOOK:
                return Tooltip::SKILLBOOK;
            case UIElement::SHOP:
                return Tooltip::SHOP;
            case UIElement::STORAGE:
                return Tooltip::SHOP;
            case UIElement::MINIMAP:
                return Tooltip::MINIMAP;
            case UIElement::WORLDMAP:
                return Tooltip::WORLDMAP;
            case UIElement::ACTIONBAR:
                return Tooltip::ACTIONBAR;
            default:
                return Tooltip::NONE;
            }
        }

        int32_t skill_cooldown(int32_t skill_id)
        {
            return Stage::get().get_player().cooldown_seconds(skill_id);
        }
    }

    UIStateGame::UIStateGame(bool cash_shop) : cash_shop(cash_shop)
    {
        focused       = UIElement::NONE;
        cursor_captured = UIElement::NONE;
        tooltipparent = Tooltip::NONE;
        view_width    = Constants::viewwidth();
        view_height   = Constants::viewheight();

        if (cash_shop)
        {
            if (CashShop::get().trading)
                emplace<UIMTS>();
            else
                emplace<UICashShop>();
            return;
        }

        const CharLook&  look      = Stage::get().get_player().get_look();
        const CharStats& stats     = Stage::get().get_player().get_stats();
        const Inventory& inventory = Stage::get().get_player().get_inventory();

        emplace<UIStatusMessenger>();
        emplace<UIStatusbar>();
        emplace<UIPlayerStatus>(stats);
        emplace<UIHudButtons>(UI::get().get_keyboard());
        emplace<UIActionBar>(UI::get().get_keyboard(), &inventory, skill_cooldown,
            &Stage::get().get_player().get_skills());
        emplace<UIMiniMap>(stats);
        emplace<UIPartyButton>([]() {
            auto statusbar = UI::get().get_element<UIStatusbar>();
            return statusbar && statusbar->get_party_id() > 0;
        });
        emplace<UIAutoBattleButton>([]() { return Stage::get().autobattle_active(); },
            []() { return Stage::get().toggle_autobattle(); },
            [](const std::string& message) {
                if (auto messenger = UI::get().get_element<UIStatusMessenger>())
                    messenger->show_status(Text::WHITE, message);
            });
        emplace<UIBuffList>();
        emplace<UIQuestTracker>(
            inventory,
            Stage::get().get_player().get_quests()
        );
        emplace<UINpcTalk>();
        emplace<UIShop>(look, inventory);
        emplace<UIStorage>(inventory);
    }

    void UIStateGame::draw(float inter, Point<int16_t> cursor) const
    {
        const auto* modal = touch_modal();
        if (!modal && touch_controls_visible && touch_controls)
            touch_controls->draw(UnifiedHudLayout::current(), Stage::get().can_talk_to_nearby_npc());

        for (const auto& type : elementorder)
        {
            auto& element = elements[type];
            if (element && element.get() != modal && element->is_active())
            {
                element->draw_checked(inter);
            }
        }
        if (modal) modal->draw_checked(inter);

        if (tooltip)
        {
            tooltip->draw(cursor);
        }

        if (draggedicon)
        {
            draggedicon->dragdraw(cursor);
        }
    }

    void UIStateGame::update()
    {
        if (allows_touch_controls())
        {
            ensure_touch_controls().update(UnifiedHudLayout::current());
            touch_controls_visible = true;
        }
        else
            cancel_touch_controls();

        int16_t new_width = Constants::viewwidth();
        int16_t new_height = Constants::viewheight();
        bool screen_changed = viewport_revision != Constants::viewport_revision();
        if (screen_changed)
        {
            view_width = new_width;
            view_height = new_height;
            viewport_revision = Constants::viewport_revision();
        }

        for (const auto& type : elementorder)
        {
            auto& element = elements[type];
            if (element)
            {
                if (screen_changed)
                {
                    element->update_screen(new_width, new_height);
                }
                if (element->is_active())
                {
#ifdef MS_PLATFORM_WASM
                    UI::get().set_browser_field_owner(element.get());
#endif
                    element->update();
                }
            }
        }
    }

    UIElement* UIStateGame::active_modal()
    {
        if (auto* modal = touch_modal()) return modal;
        auto* element = get(focused);
        return element && element->is_active() ? element : nullptr;
    }

    UIElement* UIStateGame::touch_modal() const
    {
        if (!Constants::touch_first() || cash_shop) return nullptr;
        const auto active = [this](UIElement::Type type) -> UIElement* {
            const auto& element = elements[type];
            return element && element->is_active() ? element.get() : nullptr;
        };
        if (auto* modal = active(focused)) return modal;
        for (auto type : {UIElement::NPCTALK, UIElement::SHOP, UIElement::STORAGE,
             UIElement::WORLDMAP, UIElement::SYSTEMMENU, UIElement::MAINMENU})
        {
            if (auto* modal = active(type)) return modal;
        }
        if (auto* statusbar = static_cast<UIStatusbar*>(active(UIElement::STATUSBAR));
            statusbar && statusbar->is_chat_open())
            return statusbar;
        return nullptr;
    }

    bool UIStateGame::allows_touch_controls()
    {
        if (!Constants::touch_first() || cash_shop || CashShop::get().active() ||
            !UI::get().accepts_touch_actions() || !Stage::get().accepts_touch_actions() || active_modal())
            return false;
        return !get_front({UIElement::NPCTALK, UIElement::SHOP, UIElement::STORAGE});
    }

    bool UIStateGame::dispatch_touch_action(KeyAction::Id action, bool pressed)
    {
        if (pressed && !allows_touch_controls()) return false;
        if (action == KeyAction::NPCCHAT)
            return !pressed || Stage::get().try_talk_to_nearby_npc();
        if (!keyboard_actions.count(action)) Stage::get().send_key(KeyType::ACTION, action, pressed);
        return true;
    }

    bool UIStateGame::touch_controls_pointer(int id, TouchPhase phase, Point<int16_t> pos)
    {
        if (!allows_touch_controls())
        {
            cancel_touch_controls();
            return false;
        }
        auto& controls = ensure_touch_controls();
        if (phase == TouchPhase::Down && !controls.captures_pointer(id) && get_front(pos)) return false;
        return controls.handle_pointer(id, phase, pos, UnifiedHudLayout::current(),
            Stage::get().can_talk_to_nearby_npc(), [this](KeyAction::Id action, bool pressed) {
                return dispatch_touch_action(action, pressed);
            }, [](KeyType::Id type, int32_t action, bool pressed) {
                return UI::get().send_action(type, action, pressed);
            });
    }

    UITouchControls& UIStateGame::ensure_touch_controls()
    {
        if (!touch_controls)
        {
            touch_controls = std::make_unique<UITouchControls>(UI::get().get_keyboard(),
                &Stage::get().get_player().get_inventory(), skill_cooldown);
            touch_controls->update(UnifiedHudLayout::current());
        }
        return *touch_controls;
    }

    void UIStateGame::cancel_touch_controls()
    {
        touch_controls_visible = false;
        if (touch_controls)
            touch_controls->release_all([this](KeyAction::Id action, bool pressed) {
                return dispatch_touch_action(action, pressed);
            });
    }

    bool UIStateGame::release_game_action(int32_t action)
    {
        if (!keyboard_actions.erase(action)) return false;
        if (!touch_controls || !touch_controls->holds(KeyAction::actionbyid(action)))
            Stage::get().send_key(KeyType::ACTION, action, false);
        return true;
    }

    void UIStateGame::drop_icon(const Icon& icon, Point<int16_t> pos)
    {
        if (UIElement* front = get_front(pos))
        {
            front->send_icon(icon, pos);
        }
        else if (!touch_controls_visible || !touch_controls ||
            !touch_controls->send_icon(icon, pos, UnifiedHudLayout::current()))
        {
            icon.drop_on_stage();
        }
    }

    void UIStateGame::doubleclick(Point<int16_t> pos)
    {
        if (!cash_shop && CashShop::get().active()) return;
        if (UIElement* front = get_front(pos))
        {
            front->doubleclick(pos);
        }
    }

    void UIStateGame::rightclick(Point<int16_t> pos)
    {
        if (!cash_shop && CashShop::get().active()) return;
        if (UIElement* front = get_front(pos))
        {
            front->rightclick(pos);
        }
    }

    void UIStateGame::send_key(KeyType::Id type, int32_t action, bool pressed, bool escape)
    {
        route_key(type, action, pressed, escape, true);
    }

    void UIStateGame::send_action(KeyType::Id type, int32_t action, bool pressed)
    {
        route_key(type, action, pressed, false, false);
    }

    void UIStateGame::route_key(KeyType::Id type, int32_t action, bool pressed, bool escape, bool keyboard_input)
    {
        if (UIElement* focusedelement = get(focused))
        {
            if (focusedelement->is_active())
            {
                focusedelement->send_key(action, pressed, escape);
                return;
            }

            focused = UIElement::NONE;
        }

        if (cash_shop)
        {
            if (auto* shop = get(UIElement::CASHSHOP))
                shop->send_key(action, pressed, escape);
            return;
        }
        if (CashShop::get().active())
            return;
        if (auto* modal = touch_modal())
        {
            const auto modal_type = modal->get_type();
            if (pressed && escape)
            {
                if (modal_type == UIElement::STATUSBAR)
                    static_cast<UIStatusbar*>(modal)->dismiss_chat();
                else if (modal_type == UIElement::WORLDMAP)
                    modal->deactivate();
                else
                    modal->send_key(action, pressed, escape);
                return;
            }
            if (type == KeyType::ACTION || type == KeyType::SKILL || type == KeyType::ITEM || type == KeyType::FACE)
            {
                if (modal_type == UIElement::STATUSBAR && type == KeyType::ACTION &&
                    action == KeyAction::RETURN && pressed)
                    static_cast<UIStatusbar*>(modal)->focus_chatfield();
                else if (modal_type == UIElement::NPCTALK && type == KeyType::ACTION)
                    modal->send_key(action, pressed, escape);
                return;
            }
        }
        if (pressed && escape)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>(); statusbar && statusbar->is_chat_open())
                statusbar->dismiss_chat();
            else
                emplace<UIMainMenu>();
            return;
        }

        // Releases pass through so held movement keys still end in the stage.
        if (pressed && type == KeyType::ACTION)
            if (auto talk = UI::get().get_element<UINpcTalk>(); talk && talk->wants_key(action))
            {
                talk->send_key(action, pressed, escape);
                return;
            }

        if (pressed && type == KeyType::ACTION && action == KeyAction::RETURN)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
            {
                statusbar->focus_chatfield();
            }
            return;
        }

        if (type == KeyType::ACTION && action == KeyAction::NPCCHAT)
        {
            if (auto talk = UI::get().get_element<UINpcTalk>(); talk && (talk->is_active() || !pressed))
            {
                talk->send_key(action, pressed, escape);
                return;
            }
        }

        switch (type)
        {
        case KeyType::MENU:
            if (pressed)
            {
                switch (action)
                {
                case KeyAction::MAINMENU:
                    emplace<UIMainMenu>();
                    break;
                case KeyAction::CASHSHOP:
                    CashShop::get().enter();
                    break;
                case KeyAction::MTS:
                    CashShop::get().enter(true);
                    break;
                case KeyAction::CHARSTATS:
                    emplace<UIStatsinfo>(
                        Stage::get().get_player().get_stats()
                    );
                    break;
                case KeyAction::INVENTORY:
                    emplace<UIItemInventory>(
                        Stage::get().get_player().get_inventory()
                    );
                    break;
                case KeyAction::EQUIPS:
                    emplace<UIEquipInventory>(
                        Stage::get().get_player().get_inventory(),
                        &Stage::get().get_player().get_look()
                    );
                    break;
                case KeyAction::SKILLBOOK:
                    emplace<UISkillbook>(
                        Stage::get().get_player().get_stats(),
                        Stage::get().get_player().get_skills()
                    );
                    break;
                case KeyAction::QUESTLOG:
                    emplace<UIQuestLog>(
                        Stage::get().get_player().get_stats(),
                        Stage::get().get_player().get_inventory(),
                        Stage::get().get_player().get_quests()
                    );
                    break;
                case KeyAction::KEYCONFIG:
                    emplace<UIKeyConfig>(
                        Stage::get().get_player().get_inventory(),
                        Stage::get().get_player().get_skills()
                    );
                    break;
                case KeyAction::MINIMAP:
                    if (auto minimap = UI::get().get_element<UIMiniMap>(); minimap && minimap->is_active())
                    {
                        minimap->send_key(action, pressed, escape);
                    }
                    else
                    {
                        emplace<UIMiniMap>(Stage::get().get_player().get_stats());
                    }
                    break;
                case KeyAction::WORLDMAP:
                    emplace<UIWorldMap>();
                    break;
                case KeyAction::CHATALL:
                    if (auto statusbar = UI::get().get_element<UIStatusbar>())
                        statusbar->set_chat_target(UIChatbar::CHT_ALL);
                    break;
                case KeyAction::CHATPT:
                    if (auto statusbar = UI::get().get_element<UIStatusbar>())
                        statusbar->set_chat_target(UIChatbar::CHT_PARTY);
                    break;
                case KeyAction::CHATBUDDY:
                    if (auto statusbar = UI::get().get_element<UIStatusbar>())
                        statusbar->set_chat_target(UIChatbar::CHT_BUDDY);
                    break;
                case KeyAction::CHATGUILD:
                    if (auto statusbar = UI::get().get_element<UIStatusbar>())
                        statusbar->set_chat_target(UIChatbar::CHT_GUILD);
                    break;
                case KeyAction::CHATALLIANCE:
                    if (auto statusbar = UI::get().get_element<UIStatusbar>())
                        statusbar->set_chat_target(UIChatbar::CHT_ALLIANCE);
                    break;
                case KeyAction::CHATSQUAD:
                    if (auto statusbar = UI::get().get_element<UIStatusbar>())
                        statusbar->set_chat_target(UIChatbar::CHT_SQUAD);
                    break;
                case KeyAction::PARTY:
                    emplace<UIParty>();
                    break;
                default:
                    break;
                }
            }
            break;
        case KeyType::ACTION:
            if (action != KeyAction::NPCCHAT)
            {
                if (keyboard_input && pressed) keyboard_actions.insert(action);
                if (!keyboard_input && keyboard_actions.count(action)) break;
                if (touch_controls && touch_controls->holds(KeyAction::actionbyid(action))) break;
            }
            Stage::get().send_key(type, action, pressed);
            break;
        case KeyType::FACE:
        case KeyType::ITEM:
        case KeyType::SKILL:
            Stage::get().send_key(type, action, pressed);
            break;
        default:
            break;
        }
    }

    Cursor::State UIStateGame::send_cursor(Cursor::State mst, Point<int16_t> pos)
    {
        if (!cash_shop && CashShop::get().active()) return Cursor::IDLE;
        if (draggedicon)
        {
            switch (mst)
            {
            case Cursor::IDLE:
                drop_icon(*draggedicon, pos);
                draggedicon->reset();
                draggedicon = {};
                return mst;
            default:
                return Cursor::GRABBING;
            }
        }
        else
        {
            bool clicked = mst == Cursor::CLICKING;
            if (auto* modal = touch_modal())
            {
                const auto type = modal->get_type();
                const bool chat = type == UIElement::STATUSBAR;
                const bool outside = chat ? !UnifiedHudLayout::current().chat_tray.contains(pos) : !modal->is_in_range(pos);
                if (outside && cursor_captured != type &&
                    (chat || type == UIElement::MAINMENU || type == UIElement::SYSTEMMENU))
                {
                    if (clicked)
                    {
                        if (chat) static_cast<UIStatusbar*>(modal)->dismiss_chat();
                        else modal->deactivate();
                        cursor_captured = UIElement::NONE;
                    }
                    return Cursor::IDLE;
                }
                clear_cursors(clicked, pos, type);
                const auto result = modal->send_cursor(clicked, pos);
                cursor_captured = clicked && result.handled && touch_modal() == modal ? type : UIElement::NONE;
                return result.state;
            }
            if (UIElement* capturedelement = get(cursor_captured))
            {
                if (capturedelement->is_active())
                {
                    clear_cursors(clicked, pos, cursor_captured);
                    UIElement::CursorResult result = capturedelement->send_cursor(clicked, pos);
                    if (!clicked)
                    {
                        cursor_captured = UIElement::NONE;
                    }
                    return result.state;
                }

                cursor_captured = UIElement::NONE;
            }

            if (UIElement* focusedelement = get(focused))
            {
                if (focusedelement->is_active())
                {
                    clear_cursors(clicked, pos, focused);
                    UIElement::CursorResult result = focusedelement->send_cursor(clicked, pos);
                    if (clicked && result.handled)
                    {
                        cursor_captured = focused;
                    }
                    return result.state;
                }
                else
                {
                    focused = UIElement::NONE;
                    return mst;
                }
            }
            else
            {
                UIElement*      front     = nullptr;
                UIElement::Type fronttype = UIElement::NONE;

                for (const auto& type : elementorder)
                {
                    auto& element = elements[type];
                    if (element && element->is_active())
                    {
                        bool found =
                            element->is_in_range(pos) ?
                                true :
                                element->remove_cursor(clicked, pos);
                        if (found)
                        {
                            if (front)
                            {
                                element->remove_cursor(false, pos);
                            }

                            front     = element.get();
                            fronttype = type;
                        }
                    }
                }

                if (front)
                {
                    if (clicked)
                    {
                        elementorder.remove(fronttype);
                        elementorder.push_back(fronttype);
                    }
                    clear_cursors(clicked, pos, fronttype);
                    UIElement::CursorResult result = front->send_cursor(clicked, pos);
                    if (clicked && result.handled)
                    {
                        cursor_captured = fronttype;
                    }
                    return result.state;
                }
                else
                {
                    cursor_captured = UIElement::NONE;
                    clear_cursors(clicked, pos, UIElement::NONE);
                    return Stage::get().send_cursor(clicked, pos);
                }
            }
        }
    }

    void UIStateGame::send_scroll(Point<int16_t> pos, double yoffset)
    {
        if (UIElement* front = get_front(pos))
        {
            front->send_scroll(yoffset);
        }
    }

    void UIStateGame::send_close()
    {
        UI::get().quit();
    }

    void UIStateGame::cancel_drag()
    {
        if (draggedicon)
        {
            // Double-click actions can mutate inventory before mouse-up arrives.
            // Drop the transient drag state first so release does not use a stale icon pointer.
            draggedicon->reset();
            draggedicon = {};
        }
    }

    void UIStateGame::drag_icon(Icon* drgic)
    {
        draggedicon = drgic;
    }

    void UIStateGame::clear_cursors(bool clicked, Point<int16_t> pos, UIElement::Type except)
    {
        // Focused dialogs and captured clicks bypass normal hover dispatch,
        // but must still dismiss tooltips belonging to another window.
        if (tooltip_parent_for_type(except) != tooltipparent)
        {
            clear_tooltip(tooltipparent);
        }

        for (const auto& type : elementorder)
        {
            if (type == except)
            {
                continue;
            }

            auto& element = elements[type];
            if (element && element->is_active())
            {
                element->remove_cursor(clicked, pos);
            }
        }
    }

    void UIStateGame::clear_tooltip(Tooltip::Parent parent)
    {
        if (parent == tooltipparent)
        {
            eqtooltip.set_equip(Tooltip::NONE, 0);
            ittooltip.set_item(0);
            txttooltip.set_text("");
            mtooltip.reset();
            tooltip       = {};
            tooltipparent = Tooltip::NONE;
        }
    }

    void UIStateGame::show_equip(Tooltip::Parent parent, int16_t slot)
    {
        eqtooltip.set_equip(parent, slot);

        if (slot)
        {
            tooltip       = eqtooltip;
            tooltipparent = parent;
        }
    }

    void UIStateGame::show_item(Tooltip::Parent parent, int32_t itemid)
    {
        if (parent == Tooltip::SHOP && InventoryType::by_item_id(itemid) == InventoryType::EQUIP)
        {
            eqtooltip.set_item(parent, itemid);

            if (itemid)
            {
                tooltip       = eqtooltip;
                tooltipparent = parent;
            }
            return;
        }

        ittooltip.set_item(itemid);

        if (itemid)
        {
            tooltip       = ittooltip;
            tooltipparent = parent;
        }
    }

    void UIStateGame::show_skill(Tooltip::Parent parent, int32_t skill_id,
        int32_t level, int32_t masterlevel, int64_t expiration) {

        sktooltip.set_skill(skill_id, level, masterlevel, expiration);

        if (skill_id)
        {
            tooltip = sktooltip;
            tooltipparent = parent;
        }
    }

    void UIStateGame::show_text(Tooltip::Parent parent, const std::string& text)
    {
        if (txttooltip.set_text(text))
        {
            tooltip = txttooltip;
            tooltipparent = parent;
        }
    }

    void UIStateGame::show_map(Tooltip::Parent parent, const std::string& title,
        const std::string& description, int32_t mapid, bool bolded, bool portal) {

        mtooltip.set_title(parent, title, bolded);
        mtooltip.set_desc(description);
        mtooltip.set_mapid(mapid, portal);

        tooltip = mtooltip;
        tooltipparent = parent;
    }

    template <class T, typename...Args>
    void UIStateGame::emplace(Args&&...args)
    {
        if (auto iter = pre_add(T::TYPE, T::TOGGLED, T::FOCUSED))
        {
            auto element = std::make_unique<T>(
                std::forward<Args>(args)...
            );
            element->set_type(T::TYPE);
            element->update_screen(view_width, view_height);
            (*iter).second = std::move(element);
        }
    }

    UIState::Iterator UIStateGame::pre_add(UIElement::Type type,
                                           bool is_toggled,
                                           bool is_focused)
    {
        auto& element = elements[type];
        if (element && is_toggled)
        {
            elementorder.remove(type);
            elementorder.push_back(type);
            element->toggle_active();
            return elements.end();
        }
        else
        {
            remove(type);
            elementorder.push_back(type);

            if (is_focused)
            {
                // A modal can open during an inventory click. Clear both the
                // hover and capture so mouse-up cannot restore its old tooltip.
                clear_tooltip(tooltipparent);
                cursor_captured = UIElement::NONE;
                focused = type;
            }

            return elements.find(type);
        }
    }

    void UIStateGame::remove(UIElement::Type type)
    {
        if (type == focused)
        {
            focused = UIElement::NONE;
        }

        if (type == cursor_captured)
        {
            cursor_captured = UIElement::NONE;
        }

        if (tooltip_parent_for_type(type) == tooltipparent)
        {
            clear_tooltip(tooltipparent);
        }

        elementorder.remove(type);

        if (auto& element = elements[type])
        {
            element->deactivate();
            element.reset();
        }
    }

    UIElement* UIStateGame::get(UIElement::Type type)
    {
        return elements[type].get();
    }

    UIElement* UIStateGame::get_front(const std::list<UIElement::Type>& types)
    {
        for (auto iter = elementorder.rbegin(); iter != elementorder.rend(); ++iter)
        {
            if (std::find(types.begin(), types.end(), *iter) == types.end())
            {
                continue;
            }

            auto& element = elements[*iter];
            if (element && element->is_active())
            {
                return element.get();
            }
        }

        return nullptr;
    }

    UIElement* UIStateGame::get_front(Point<int16_t> pos)
    {
        if (auto* modal = touch_modal()) return modal;
        if (cash_shop)
            if (auto* modal = get(focused); modal && modal->is_active())
                return modal;
        auto begin = elementorder.rbegin();
        auto end   = elementorder.rend();
        for (auto iter = begin; iter != end; ++iter)
        {
            auto& element = elements[*iter];
            if (element && element->is_active() && element->is_in_range(pos))
            {
                return element.get();
            }
        }
        return nullptr;
    }
}
