#pragma once
#include "UIElement.h"

#include "../Template/EnumMap.h"

#include <functional>
#include <list>
#include <optional>

namespace jrc
{
    // Routes game pointer events: to the element holding the press, else the focused element, else the
    // topmost element under the pointer. A press reaches only the element that handled it, even after it closes.
    class CursorRouter
    {
    public:
        using Elements = EnumMap<UIElement::Type, UIElement::UPtr, UIElement::NUM_TYPES>;
        // Drops the hover of every element except the given one.
        using Clear = std::function<void(UIElement::Type except)>;

        // The new cursor state, or nullopt when no element takes the event and the world should.
        std::optional<Cursor::State> route(Elements& elements, std::list<UIElement::Type>& order,
            UIElement::Type& focused, Cursor::State state, Point<int16_t> pos, const Clear& clear);
        // Records that an element handled the current press.
        void hold(UIElement::Type type);

        // The element holding the current press, or NONE.
        UIElement::Type captured = UIElement::NONE;

    private:
        Cursor::State send(UIElement& element, UIElement::Type type, bool clicked, Point<int16_t> pos,
            const Clear& clear);
        static UIElement::Type front(Elements& elements, const std::list<UIElement::Type>& order, bool clicked,
            Point<int16_t> pos);

        uint64_t held_press = 0;
    };
}
