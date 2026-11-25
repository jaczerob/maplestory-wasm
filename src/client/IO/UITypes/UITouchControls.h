#pragma once

#include "../KeyAction.h"
#include "../TouchPhase.h"
#include "../../Template/Point.h"

#include <functional>
#include <optional>
#include <unordered_map>

namespace jrc
{
    struct TouchHudLayout;

    class UITouchControls
    {
    public:
        using Dispatch = std::function<bool(KeyAction::Id, bool)>;

        bool handle_pointer(int id, TouchPhase phase, Point<int16_t> pos,
            const TouchHudLayout& layout, bool can_talk, const Dispatch& dispatch);
        void release_all(const Dispatch& dispatch);
        bool captures_pointer(int id) const;
        bool holds(KeyAction::Id action) const;
        void draw(const TouchHudLayout& layout, bool can_talk) const;

    private:
        struct Capture
        {
            KeyAction::Id action = KeyAction::NOACTION;
            bool held = false;
        };

        void set_action(int id, KeyAction::Id action, const Dispatch& dispatch);

        std::unordered_map<int, Capture> pointers;
        std::optional<int> movement_pointer;
    };
}
