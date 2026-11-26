#include "UITouchControls.h"

#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace jrc
{
    namespace
    {
        constexpr std::array ACTIONS{
            KeyAction::UP, KeyAction::DOWN, KeyAction::LEFT, KeyAction::RIGHT,
            KeyAction::PICKUP, KeyAction::NPCCHAT, KeyAction::ATTACK, KeyAction::JUMP
        };

        constexpr size_t MOVEMENT_ACTIONS = 4;

        KeyAction::Id movement_action(const Rectangle<int16_t>& pad, Point<int16_t> pos)
        {
            if (!pad.contains(pos)) return KeyAction::NOACTION;
            const int dx = pos.x() - pad.l() - pad.width() / 2;
            const int dy = pos.y() - pad.t() - pad.height() / 2;
            if (std::max(std::abs(dx), std::abs(dy)) < pad.width() / 6)
                return KeyAction::NOACTION;
            if (std::abs(dx) > std::abs(dy))
                return dx < 0 ? KeyAction::LEFT : KeyAction::RIGHT;
            return dy < 0 ? KeyAction::UP : KeyAction::DOWN;
        }

        std::array<Rectangle<int16_t>, ACTIONS.size()> targets(const UnifiedHudLayout& layout, bool can_talk)
        {
            const auto& pad = layout.joystick;
            const auto cell = [&](int x, int y) -> Rectangle<int16_t> {
                return {static_cast<int16_t>(pad.l() + x * pad.width() / 3),
                    static_cast<int16_t>(pad.l() + (x + 1) * pad.width() / 3),
                    static_cast<int16_t>(pad.t() + y * pad.height() / 3),
                    static_cast<int16_t>(pad.t() + (y + 1) * pad.height() / 3)};
            };
            return {cell(1, 0), cell(1, 2), cell(0, 1), cell(2, 1),
                layout.pickup, can_talk ? layout.talk : Rectangle<int16_t>{}, layout.attack, layout.jump};
        }

        bool present(const Rectangle<int16_t>& area)
        {
            return area.width() > 0 && area.height() > 0;
        }

        struct ControlArt
        {
            Texture normal;
            Texture pressed;
            float angle = 0.0f;
        };

        std::array<ControlArt, ACTIONS.size()> load_art()
        {
            const auto basic = nl::nx::ui["Basic.img"];
            const auto up = basic["BtUP"];
            const auto down = basic["BtDown"];
            const auto icons = nl::nx::ui["UIWindow.img"]["KeyConfig"]["icon"];
            constexpr float QUARTER_TURN = 1.57079632679f;
            return {{
                {up["normal"]["0"], up["pressed"]["0"]},
                {down["normal"]["0"], down["pressed"]["0"]},
                {up["normal"]["0"], up["pressed"]["0"], -QUARTER_TURN},
                {up["normal"]["0"], up["pressed"]["0"], QUARTER_TURN},
                {icons["50"], {}}, {icons["54"], {}}, {icons["52"], {}}, {icons["53"], {}}
            }};
        }

        // Draw texture centered in area at percent of its shorter side.
        void draw_centered(const Texture& texture, const Rectangle<int16_t>& area, int percent, float alpha,
            float angle = 0.0f)
        {
            const int16_t size = std::min(area.width(), area.height()) * percent / 100;
            const auto anchor = area.getlt() +
                Point<int16_t>((area.width() - size) / 2, (area.height() - size) / 2) + texture.get_origin();
            texture.draw({anchor, anchor, {size, size}, 1.0f, 1.0f, alpha, angle});
        }
    }

    UITouchControls::UITouchControls(const Keyboard& keyboard, const Inventory* inventory,
        QuickslotModel::Cooldown cooldown) : quickslots(keyboard, inventory, std::move(cooldown)) {}

    bool UITouchControls::handle_pointer(int id, TouchPhase phase, Point<int16_t> pos,
        const UnifiedHudLayout& layout, bool can_talk, const Dispatch& dispatch, const QuickslotModel::Send& send)
    {
        if (auto tap = taps.find(id); tap != taps.end())
        {
            if (phase == TouchPhase::Move && tap->second && !tap->second->target.contains(pos))
                tap->second.reset();
            else if (phase == TouchPhase::Up || phase == TouchPhase::Cancel)
            {
                const auto pending = tap->second;
                taps.erase(tap);
                if (phase == TouchPhase::Up && pending) finish_tap(*pending, pos, send);
            }
            return true;
        }
        if (captures_pointer(id))
        {
            if (phase == TouchPhase::Up || phase == TouchPhase::Cancel)
            {
                set_action(id, KeyAction::NOACTION, dispatch);
                pointers.erase(id);
                if (movement_pointer == id) movement_pointer.reset();
            }
            else if (phase == TouchPhase::Move && movement_pointer == id)
                set_action(id, movement_action(layout.joystick, pos), dispatch);
            return true;
        }
        if (phase != TouchPhase::Down || !Constants::touch_first() || Constants::portrait_blocked()) return false;

        if (layout.joystick.contains(pos))
        {
            pointers.try_emplace(id);
            if (!movement_pointer)
            {
                movement_pointer = id;
                set_action(id, movement_action(layout.joystick, pos), dispatch);
            }
            return true;
        }

        const auto buttons = targets(layout, can_talk);
        for (size_t i = MOVEMENT_ACTIONS; i < buttons.size(); ++i)
        {
            if (!buttons[i].contains(pos)) continue;
            pointers.try_emplace(id);
            set_action(id, ACTIONS[i], dispatch);
            return true;
        }

        const auto [slot, target] = quickslot_at(pos, layout);
        if (!present(target) || (slot == PAGE && !pages.paged())) return false;
        auto& tap = taps[id];
        if (slot == PAGE)
            tap = Tap{target, PAGE, 0, {}, Constants::viewport_revision()};
        else if (slot >= 0 && quickslots.usable(slot))
            tap = Tap{target, slot, quickslots.key(slot), quickslots.mapping(slot), Constants::viewport_revision()};
        return true;
    }

    void UITouchControls::finish_tap(const Tap& tap, Point<int16_t> pos, const QuickslotModel::Send& send)
    {
        if (!tap.target.contains(pos) || tap.viewport_revision != Constants::viewport_revision()) return;
        if (tap.slot == PAGE)
        {
            pages.step(quickslots, 1);
            return;
        }
        quickslots.update();
        if (quickslots.key(tap.slot) == tap.key && quickslots.mapping(tap.slot) == tap.mapping)
            quickslots.activate(tap.slot, send);
    }

    std::pair<int, Rectangle<int16_t>> UITouchControls::quickslot_at(Point<int16_t> pos,
        const UnifiedHudLayout& layout) const
    {
        if (layout.page.contains(pos)) return {PAGE, layout.page};
        if (layout.potion.contains(pos)) return {potion, layout.potion};
        for (size_t cell = 0; cell < layout.skill_count; ++cell)
            if (layout.skills[cell].contains(pos)) return {pages.slot_at(cell), layout.skills[cell]};
        return {NO_SLOT, {}};
    }

    void UITouchControls::update(const UnifiedHudLayout& layout)
    {
        quickslots.update();
        potion = present(layout.potion) ? quickslots.potion_slot() : NO_SLOT;
        pages.refresh(quickslots, layout.skill_count, potion);
    }

    bool UITouchControls::send_icon(const Icon& icon, Point<int16_t> pos, const UnifiedHudLayout& layout) const
    {
        const auto slot = quickslot_at(pos, layout).first;
        return slot >= 0 && quickslots.bind(slot, icon.get_key_mapping());
    }

    void UITouchControls::set_action(int id, KeyAction::Id action, const Dispatch& dispatch)
    {
        const auto previous = pointers.at(id);
        if (previous.action == action) return;
        pointers.at(id) = {action, false};

        if (previous.held && previous.action != KeyAction::NPCCHAT && !holds(previous.action))
            dispatch(previous.action, false);
        if (action == KeyAction::NOACTION || !captures_pointer(id)) return;

        const bool accepted = holds(action) || dispatch(action, true);
        if (const auto pointer = pointers.find(id); pointer != pointers.end())
            pointer->second.held = accepted;
        else if (accepted && action != KeyAction::NPCCHAT && !holds(action))
            dispatch(action, false);
    }

    void UITouchControls::release_all(const Dispatch& dispatch)
    {
        std::array<bool, ACTIONS.size()> held{};
        for (size_t i = 0; i < ACTIONS.size(); ++i)
            held[i] = ACTIONS[i] != KeyAction::NPCCHAT && holds(ACTIONS[i]);
        pointers.clear();
        taps.clear();
        movement_pointer.reset();
        for (size_t i = 0; i < ACTIONS.size(); ++i)
            if (held[i]) dispatch(ACTIONS[i], false);
    }

    bool UITouchControls::captures_pointer(int id) const
    {
        return pointers.find(id) != pointers.end() || taps.find(id) != taps.end();
    }

    bool UITouchControls::holds(KeyAction::Id action) const
    {
        return action != KeyAction::NOACTION && std::any_of(pointers.begin(), pointers.end(), [action](const auto& entry) {
            return entry.second.held && entry.second.action == action;
        });
    }

    void UITouchControls::draw(const UnifiedHudLayout& layout, bool can_talk) const
    {
        if (!Constants::touch_first() || Constants::portrait_blocked()) return;
        static const auto art = load_art();
        static const Texture page_art = nl::nx::ui["UIWindow2.img"]["UtilDlgEx"]["BtNext"]["normal"]["0"];
        const auto buttons = targets(layout, can_talk);
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            const auto& area = buttons[i];
            if (!present(area)) continue;
            const bool held = holds(ACTIONS[i]);
            if (i >= MOVEMENT_ACTIONS)
            {
                UIStyle::draw_circle(area, UIStyle::PANEL);
                UIStyle::draw_ring(area, UIStyle::BORDER, held ? UIStyle::ACCENT : UIStyle::PANEL_BORDER);
            }
            const auto& texture = held && art[i].pressed.is_valid() ? art[i].pressed : art[i].normal;
            draw_centered(texture, area, i < MOVEMENT_ACTIONS ? 80 : 60, held ? 1.0f : 0.8f, art[i].angle);
        }

        for (size_t cell = 0; cell < layout.skill_count; ++cell)
            draw_quickslot(layout.skills[cell], pages.slot_at(cell));
        if (present(layout.potion)) draw_quickslot(layout.potion, potion);
        if (pages.paged() && present(layout.page))
        {
            UIStyle::draw_circle(layout.page, UIStyle::PANEL);
            UIStyle::draw_ring(layout.page, UIStyle::BORDER, UIStyle::PANEL_BORDER);
            draw_centered(page_art, layout.page, 60, 1.0f);
        }
    }

    void UITouchControls::draw_quickslot(const Rectangle<int16_t>& cell, int slot) const
    {
        const bool assigned = slot >= 0 && quickslots.mapping(slot).type != KeyType::NONE;
        UIStyle::draw_circle(cell, assigned ? UIStyle::CELL : Color(0x0B162866u));
        UIStyle::draw_ring(cell, UIStyle::BORDER, UIStyle::PANEL_BORDER);
        if (!assigned) return;

        if (const auto* icon = quickslots.icon(slot))
        {
            const int16_t size = std::min(cell.width(), cell.height());
            const auto padding = static_cast<int16_t>(std::max(0, (size - 32) / 2));
            icon->draw_scaled(cell.getlt() + Point<int16_t>(padding, padding), std::min(1.0f, size / 32.0f));
        }
        const auto count = quickslots.count(slot);
        const auto cooldown = quickslots.cooldown(slot);
        if (!quickslots.usable(slot)) UIStyle::draw_circle(cell, UIStyle::COOLDOWN);
        const auto value = cooldown > 0 ? cooldown : count;
        if (value < 0) return;
        Text label(Text::A11M, Text::RIGHT, Text::WHITE, std::to_string(value));
        label.draw({static_cast<int16_t>(cell.r() - 4), static_cast<int16_t>(cell.b() - label.height() - 2)});
    }
}
