#include "UITouchControls.h"

#include "../Components/UIHudLayout.h"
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

        std::array<Rectangle<int16_t>, ACTIONS.size()> targets(const TouchHudLayout& layout, bool can_talk)
        {
            const auto& pad = layout.movement;
            const auto cell = [&](int x, int y) -> Rectangle<int16_t> {
                return {static_cast<int16_t>(pad.l() + x * pad.width() / 3),
                    static_cast<int16_t>(pad.l() + (x + 1) * pad.width() / 3),
                    static_cast<int16_t>(pad.t() + y * pad.height() / 3),
                    static_cast<int16_t>(pad.t() + (y + 1) * pad.height() / 3)};
            };
            return {cell(1, 0), cell(1, 2), cell(0, 1), cell(2, 1),
                layout.loot, can_talk ? layout.talk : Rectangle<int16_t>{}, layout.attack, layout.jump};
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
    }

    bool UITouchControls::handle_pointer(int id, TouchPhase phase, Point<int16_t> pos,
        const TouchHudLayout& layout, bool can_talk, const Dispatch& dispatch)
    {
        if (captures_pointer(id))
        {
            if (phase == TouchPhase::Up || phase == TouchPhase::Cancel)
            {
                set_action(id, KeyAction::NOACTION, dispatch);
                pointers.erase(id);
                if (movement_pointer == id) movement_pointer.reset();
            }
            else if (phase == TouchPhase::Move && movement_pointer == id)
                set_action(id, movement_action(layout.movement, pos), dispatch);
            return true;
        }
        if (phase != TouchPhase::Down || !Constants::touch_first() || Constants::portrait_blocked()) return false;

        if (layout.movement.contains(pos))
        {
            pointers.try_emplace(id);
            if (!movement_pointer)
            {
                movement_pointer = id;
                set_action(id, movement_action(layout.movement, pos), dispatch);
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
        return false;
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
        movement_pointer.reset();
        for (size_t i = 0; i < ACTIONS.size(); ++i)
            if (held[i]) dispatch(ACTIONS[i], false);
    }

    bool UITouchControls::captures_pointer(int id) const
    {
        return pointers.find(id) != pointers.end();
    }

    bool UITouchControls::holds(KeyAction::Id action) const
    {
        return action != KeyAction::NOACTION && std::any_of(pointers.begin(), pointers.end(), [action](const auto& entry) {
            return entry.second.held && entry.second.action == action;
        });
    }

    void UITouchControls::draw(const TouchHudLayout& layout, bool can_talk) const
    {
        if (!Constants::touch_first() || Constants::portrait_blocked()) return;
        static const auto art = load_art();
        const auto buttons = targets(layout, can_talk);
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            const auto& area = buttons[i];
            if (area.width() <= 0 || area.height() <= 0) continue;
            const bool held = holds(ACTIONS[i]);
            const auto& texture = held && art[i].pressed.is_valid() ? art[i].pressed : art[i].normal;
            const int16_t size = std::min(area.width(), area.height()) * 4 / 5;
            const auto anchor = area.getlt() +
                Point<int16_t>((area.width() - size) / 2, (area.height() - size) / 2) + texture.get_origin();
            texture.draw({anchor, anchor, {size, size}, 1.0f, 1.0f, held ? 1.0f : 0.8f, art[i].angle});
        }
    }
}
