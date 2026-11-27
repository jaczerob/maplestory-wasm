#pragma once

#include "../KeyAction.h"
#include "../TouchPhase.h"
#include "../Components/QuickslotModel.h"
#include "../../Template/Point.h"

#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

namespace jrc
{
    struct UnifiedHudLayout;

    // Touch-first joystick, action buttons, item row, and quickslot arc.
    class UITouchControls
    {
    public:
        using Dispatch = std::function<bool(KeyAction::Id, bool)>;

        UITouchControls(const Keyboard& keyboard, const Inventory* inventory, QuickslotModel::Cooldown cooldown);

        bool handle_pointer(int id, TouchPhase phase, Point<int16_t> pos, const UnifiedHudLayout& layout,
            bool can_talk, const Dispatch& dispatch, const QuickslotModel::Send& send);
        void release_all(const Dispatch& dispatch);
        bool captures_pointer(int id) const;
        bool holds(KeyAction::Id action) const;
        // Refresh quickslot bindings, the item row, and skill pages.
        void update(const UnifiedHudLayout& layout);
        // Binds a dropped skill or item to the quickslot cell under pos; the item row takes items only.
        bool send_icon(const Icon& icon, Point<int16_t> pos, const UnifiedHudLayout& layout) const;
        void draw(const UnifiedHudLayout& layout, bool can_talk) const;

    private:
        static constexpr int NO_SLOT = -1;
        static constexpr int PAGE = -2;

        // A finger holding an action; area is the pressed button, empty on the joystick.
        struct Capture
        {
            KeyAction::Id action = KeyAction::NOACTION;
            bool held = false;
            Rectangle<int16_t> area;
        };

        // Floating joystick: the base appears under the thumb and the knob follows it.
        struct Stick
        {
            int id;
            Point<int16_t> base;
            Point<int16_t> knob;
        };

        // A pending quickslot or page tap; released inside its target to activate.
        struct Tap
        {
            Rectangle<int16_t> target;
            int slot;
            uint8_t key;
            Keyboard::Mapping mapping;
            uint32_t viewport_revision;
        };

        void set_action(int id, KeyAction::Id action, const Dispatch& dispatch);
        void steer(Point<int16_t> pos, const Rectangle<int16_t>& zone, const Dispatch& dispatch);
        // Quickslot, PAGE, or NO_SLOT under pos, with its target rectangle.
        std::pair<int, Rectangle<int16_t>> quickslot_at(Point<int16_t> pos, const UnifiedHudLayout& layout) const;
        void finish_tap(const Tap& tap, Point<int16_t> pos, const UnifiedHudLayout& layout,
            const QuickslotModel::Send& send);
        bool pressed(const Rectangle<int16_t>& area) const;
        void draw_joystick(const Rectangle<int16_t>& zone) const;
        // A round arc cell or a square item cell drawn as face; empty cells are quieter.
        void draw_quickslot(const Rectangle<int16_t>& cell, const Rectangle<int16_t>& face, int slot, bool round) const;
        // Icon or glyph, cooldown sweep, and count of a bound quickslot.
        void draw_binding(const Rectangle<int16_t>& bounds, int slot, bool round) const;

        std::unordered_map<int, Capture> pointers;
        std::unordered_map<int, std::optional<Tap>> taps;
        std::optional<Stick> stick;
        QuickslotModel quickslots;
        QuickslotPager pages;
        // Item row slots: item bindings first, then empty slots to drop items on.
        std::vector<int> items;
    };
}
