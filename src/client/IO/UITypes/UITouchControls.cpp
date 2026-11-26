#include "UITouchControls.h"

#include "../Components/PanelControls.h"
#include "../Components/UIIcons.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"
#include "../../Graphics/Text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // The other axis must lead the held one by this percentage to switch direction.
        constexpr int HYSTERESIS = 125;
        constexpr Color THUMB{0xFFFFFFE6u};
        // HUD_FILL at half its alpha, and the plus glyph's share of the cell, for empty quickslots.
        constexpr Color EMPTY_CELL{0x1B202A5Cu};
        constexpr int EMPTY_PLUS = 40;

        bool present(const Rect& area)
        {
            return area.width() > 0 && area.height() > 0;
        }

        Point<int16_t> center(const Rect& area)
        {
            return {area.get_horizontal().center(), area.get_vertical().center()};
        }

        Rect around(Point<int16_t> point, int radius)
        {
            return {static_cast<int16_t>(point.x() - radius), static_cast<int16_t>(point.x() + radius),
                static_cast<int16_t>(point.y() - radius), static_cast<int16_t>(point.y() + radius)};
        }

        // Knob travel from the joystick base; the dead zone is a quarter of it.
        int travel(const Rect& zone)
        {
            return zone.width() / 3;
        }

        // Arrow for a joystick offset: none in the dead zone, else the dominant axis favoring the held one.
        KeyAction::Id direction(int dx, int dy, int dead_zone, KeyAction::Id held)
        {
            if (dx * dx + dy * dy < dead_zone * dead_zone) return KeyAction::NOACTION;
            const int x = std::abs(dx), y = std::abs(dy);
            bool horizontal = x >= y;
            if (held == KeyAction::LEFT || held == KeyAction::RIGHT) horizontal = y * 100 <= x * HYSTERESIS;
            else if (held == KeyAction::UP || held == KeyAction::DOWN) horizontal = x * 100 > y * HYSTERESIS;
            if (horizontal) return dx < 0 ? KeyAction::LEFT : KeyAction::RIGHT;
            return dy < 0 ? KeyAction::UP : KeyAction::DOWN;
        }

        std::array<std::pair<Rect, KeyAction::Id>, 4> buttons(const UnifiedHudLayout& layout, bool can_talk)
        {
            return {{{layout.attack, KeyAction::ATTACK}, {layout.jump, KeyAction::JUMP},
                {layout.pickup, KeyAction::PICKUP}, {can_talk ? layout.talk : Rect{}, KeyAction::NPCCHAT}}};
        }

        // Talk starts a conversation on press and has nothing to release.
        bool releases(KeyAction::Id action)
        {
            return action != KeyAction::NPCCHAT;
        }

        // Round HUD_FILL button; pressed buttons shrink and darken.
        Rect draw_button(const Rect& area, bool pressed, const Color& fill)
        {
            const auto inset = static_cast<int16_t>(pressed ? std::min(area.width(), area.height()) / 16 : 0);
            const Rect bounds(area.l() + inset, area.r() - inset, area.t() + inset, area.b() - inset);
            UIStyle::draw_circle(bounds, pressed ? UIStyle::shade(fill, -0.10f) : fill);
            return bounds;
        }
    }

    UITouchControls::UITouchControls(const Keyboard& keyboard, const Inventory* inventory,
        QuickslotModel::Cooldown cooldown) : quickslots(keyboard, inventory, std::move(cooldown)) {}

    bool UITouchControls::handle_pointer(int id, TouchPhase phase, Point<int16_t> pos,
        const UnifiedHudLayout& layout, bool can_talk, const Dispatch& dispatch, const QuickslotModel::Send& send)
    {
        const bool ends = phase == TouchPhase::Up || phase == TouchPhase::Cancel;
        if (auto tap = taps.find(id); tap != taps.end())
        {
            if (phase == TouchPhase::Move && tap->second && !tap->second->target.contains(pos))
                tap->second.reset();
            else if (ends)
            {
                const auto pending = tap->second;
                taps.erase(tap);
                if (phase == TouchPhase::Up && pending) finish_tap(*pending, pos, layout, send);
            }
            return true;
        }
        if (pointers.count(id))
        {
            const bool steering = stick && stick->id == id;
            if (ends)
            {
                if (steering) stick.reset();
                set_action(id, KeyAction::NOACTION, dispatch);
                pointers.erase(id);
            }
            else if (phase == TouchPhase::Move && steering)
                steer(pos, layout.joystick, dispatch);
            return true;
        }
        if (phase != TouchPhase::Down || !Constants::touch_first() || Constants::portrait_blocked()) return false;

        if (layout.joystick.contains(pos))
        {
            pointers.try_emplace(id);
            if (!stick)
            {
                // Keep the base inside the zone; touching near an edge moves at once.
                const auto& zone = layout.joystick;
                const int reach = travel(zone);
                const Point<int16_t> base(
                    static_cast<int16_t>(std::clamp<int>(pos.x(), zone.l() + reach, zone.r() - reach)),
                    static_cast<int16_t>(std::clamp<int>(pos.y(), zone.t() + reach, zone.b() - reach)));
                stick = Stick{id, base, base};
                steer(pos, zone, dispatch);
            }
            return true;
        }

        for (const auto& [area, action] : buttons(layout, can_talk))
        {
            if (!area.contains(pos)) continue;
            pointers[id].area = area;
            set_action(id, action, dispatch);
            return true;
        }

        const auto [slot, target] = quickslot_at(pos, layout);
        if (!present(target) || (slot == PAGE && !pages.paged())) return false;
        const auto mapping = quickslots.mapping(slot);
        if (slot >= 0 && mapping.type == KeyType::ACTION)
        {
            pointers[id].area = target;
            set_action(id, KeyAction::actionbyid(mapping.action), dispatch);
            return true;
        }
        auto& tap = taps[id];
        if (slot == PAGE || (slot >= 0 && quickslots.usable(slot)))
            tap = Tap{target, slot, quickslots.key(slot), mapping, Constants::viewport_revision()};
        return true;
    }

    void UITouchControls::steer(Point<int16_t> pos, const Rect& zone, const Dispatch& dispatch)
    {
        const int reach = travel(zone);
        const int dx = pos.x() - stick->base.x(), dy = pos.y() - stick->base.y();
        const double length = std::hypot(dx, dy);
        const double scale = length > reach ? reach / length : 1.0;
        stick->knob = stick->base + Point<int16_t>(static_cast<int16_t>(std::lround(dx * scale)),
            static_cast<int16_t>(std::lround(dy * scale)));
        const int id = stick->id;
        set_action(id, direction(dx, dy, reach / 4, pointers.at(id).action), dispatch);
    }

    void UITouchControls::finish_tap(const Tap& tap, Point<int16_t> pos, const UnifiedHudLayout& layout,
        const QuickslotModel::Send& send)
    {
        // A page change or new layout since the press shows a different binding under the finger.
        if (tap.viewport_revision != Constants::viewport_revision() ||
            quickslot_at(pos, layout) != std::pair{tap.slot, tap.target})
            return;
        if (tap.slot == PAGE)
        {
            pages.step(quickslots, 1);
            return;
        }
        quickslots.update();
        if (quickslots.key(tap.slot) == tap.key && quickslots.mapping(tap.slot) == tap.mapping)
            quickslots.activate(tap.slot, send);
    }

    std::pair<int, Rect> UITouchControls::quickslot_at(Point<int16_t> pos, const UnifiedHudLayout& layout) const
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
        auto& pointer = pointers.at(id);
        const auto previous = pointer;
        if (previous.action == action) return;
        pointer.action = action;
        pointer.held = false;

        // Dispatch may release everything, so the pointer is looked up again afterwards.
        if (previous.held && releases(previous.action) && !holds(previous.action))
            dispatch(previous.action, false);
        if (action == KeyAction::NOACTION || !pointers.count(id)) return;

        const bool accepted = holds(action) || dispatch(action, true);
        if (const auto current = pointers.find(id); current != pointers.end())
            current->second.held = accepted;
        else if (accepted && releases(action) && !holds(action))
            dispatch(action, false);
    }

    void UITouchControls::release_all(const Dispatch& dispatch)
    {
        std::set<KeyAction::Id> held;
        for (const auto& entry : pointers)
            if (entry.second.held && releases(entry.second.action)) held.insert(entry.second.action);
        pointers.clear();
        taps.clear();
        stick.reset();
        for (const auto action : held) dispatch(action, false);
    }

    bool UITouchControls::captures_pointer(int id) const
    {
        return pointers.count(id) || taps.count(id);
    }

    bool UITouchControls::holds(KeyAction::Id action) const
    {
        return action != KeyAction::NOACTION && std::any_of(pointers.begin(), pointers.end(), [action](const auto& entry) {
            return entry.second.held && entry.second.action == action;
        });
    }

    bool UITouchControls::pressed(const Rect& area) const
    {
        return std::any_of(pointers.begin(), pointers.end(), [&](const auto& entry) {
            return entry.second.area == area;
        }) || std::any_of(taps.begin(), taps.end(), [&](const auto& entry) {
            return entry.second && entry.second->target == area;
        });
    }

    void UITouchControls::draw(const UnifiedHudLayout& layout, bool can_talk) const
    {
        if (!Constants::touch_first() || Constants::portrait_blocked()) return;
        if (present(layout.joystick)) draw_joystick(layout.joystick);
        for (const auto& [area, action] : buttons(layout, can_talk))
            if (present(area))
                UIIcons::draw_glyph(*binding_glyph({KeyType::ACTION, action}),
                    draw_button(area, pressed(area), UIStyle::HUD_FILL), Color::WHITE, true);

        for (size_t cell = 0; cell < layout.skill_count; ++cell)
            draw_quickslot(layout.skills[cell], pages.slot_at(cell));
        if (present(layout.potion)) draw_quickslot(layout.potion, potion);
        if (pages.paged() && present(layout.page))
            UIIcons::draw_glyph(UIIcons::Glyph::CHEVRON_RIGHT, draw_button(layout.page, pressed(layout.page),
                UIStyle::HUD_FILL), Color::WHITE, true);
    }

    void UITouchControls::draw_joystick(const Rect& zone) const
    {
        const auto base = stick ? stick->base : center(zone);
        const auto knob = stick ? stick->knob : base;
        const bool moving = stick && pointers.at(stick->id).action != KeyAction::NOACTION;
        const auto ring = around(base, travel(zone));
        UIStyle::draw_circle(ring, UIStyle::HUD_FILL);
        const auto thumb = around(knob, zone.width() / 6);
        UIStyle::draw_circle(thumb, moving ? Color(Color::WHITE) : THUMB);
    }

    void UITouchControls::draw_quickslot(const Rect& cell, int slot) const
    {
        const bool assigned = slot >= 0 && quickslots.mapping(slot).type != KeyType::NONE;
        // Empty cells stay quiet: a fainter fill and a small plus.
        const auto bounds = draw_button(cell, pressed(cell), assigned ? UIStyle::HUD_FILL : EMPTY_CELL);
        if (assigned) draw_binding(bounds, slot);
        else UIIcons::draw_glyph_in(UIIcons::Glyph::PLUS, UIIcons::glyph_bounds(bounds, EMPTY_PLUS), Color::WHITE, true);
        if (const auto& label = quickslots.key_label(slot); slot >= 0 && !label.empty()) draw_key_chip(bounds, label);
    }

    void UITouchControls::draw_binding(const Rect& bounds, int slot) const
    {
        if (const auto* icon = quickslots.icon(slot))
        {
            const int16_t size = std::min(bounds.width(), bounds.height());
            const auto padding = static_cast<int16_t>(std::max(0, (size - 32) / 2));
            icon->draw_scaled(bounds.getlt() + Point<int16_t>(padding, padding), std::min(1.0f, size / 32.0f));
        }
        else
            UIIcons::draw_glyph(binding_glyph(quickslots.mapping(slot)).value_or(UIIcons::Glyph::PLUS), bounds,
                Color::WHITE, true);
        if (const auto cooldown = quickslots.cooldown(slot); cooldown > 0)
        {
            UIStyle::draw_cooldown(bounds, quickslots.cooldown_fraction(slot), UIStyle::TRACK);
            Text seconds(Text::A12B, Text::CENTER, Text::WHITE, std::to_string(cooldown));
            draw_text_in(seconds, bounds, Text::CENTER, Color::WHITE, true);
        }
        else if (!quickslots.usable(slot))
            UIStyle::draw_circle(bounds, UIStyle::TRACK);

        if (const auto count = quickslots.count(slot); count >= 0)
        {
            Text label(Text::A11B, Text::RIGHT, Text::WHITE, std::to_string(count));
            draw_text_in(label, {bounds.l(), static_cast<int16_t>(bounds.r() - 4), static_cast<int16_t>(bounds.b() - 18),
                static_cast<int16_t>(bounds.b() - 2)}, Text::RIGHT, Color::WHITE, true);
        }
    }
}
