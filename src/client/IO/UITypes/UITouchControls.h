#pragma once

#include "../KeyAction.h"
#include "../TouchPhase.h"
#include "../Components/QuickslotModel.h"
#include "../../Template/Point.h"

#include <functional>
#include <optional>
#include <unordered_map>

namespace jrc
{
    struct UnifiedHudLayout;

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
        // Refresh quickslot bindings, the potion slot, and skill pages.
        void update(const UnifiedHudLayout& layout);
        // Binds a dropped skill or item to the quickslot cell under pos.
        bool send_icon(const Icon& icon, Point<int16_t> pos, const UnifiedHudLayout& layout) const;
        void draw(const UnifiedHudLayout& layout, bool can_talk) const;

    private:
        static constexpr int NO_SLOT = -1;
        static constexpr int PAGE = -2;

        struct Capture
        {
            KeyAction::Id action = KeyAction::NOACTION;
            bool held = false;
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
        // Quickslot, PAGE, or NO_SLOT under pos, with its target rectangle.
        std::pair<int, Rectangle<int16_t>> quickslot_at(Point<int16_t> pos, const UnifiedHudLayout& layout) const;
        void finish_tap(const Tap& tap, Point<int16_t> pos, const QuickslotModel::Send& send);
        void draw_quickslot(const Rectangle<int16_t>& cell, int slot) const;

        std::unordered_map<int, Capture> pointers;
        std::unordered_map<int, std::optional<Tap>> taps;
        std::optional<int> movement_pointer;
        QuickslotModel quickslots;
        QuickslotPager pages;
        int potion = NO_SLOT;
    };
}
