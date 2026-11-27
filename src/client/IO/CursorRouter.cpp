#include "CursorRouter.h"

#include "UI.h"

namespace jrc
{
    std::optional<Cursor::State> CursorRouter::route(Elements& elements, std::list<UIElement::Type>& order,
        UIElement::Type& focused, Cursor::State state, Point<int16_t> pos, const Clear& clear)
    {
        const bool clicked = state == Cursor::CLICKING;
        if (UIElement* holder = elements[captured].get(); holder && holder->is_active())
        {
            clear(captured);
            const auto result = holder->send_cursor(clicked, pos);
            if (!clicked) captured = UIElement::NONE;
            return result.state;
        }
        captured = UIElement::NONE;
        // The element that handled this press has closed: the rest of the press reaches nothing else.
        if (clicked && held_press == UI::get().get_cursor_press_id()) return Cursor::IDLE;

        if (UIElement* element = elements[focused].get())
        {
            if (element->is_active()) return send(*element, focused, clicked, pos, clear);
            focused = UIElement::NONE;
            return state;
        }

        const auto type = front(elements, order, clicked, pos);
        if (type == UIElement::NONE) return std::nullopt;
        if (clicked)
        {
            order.remove(type);
            order.push_back(type);
        }
        return send(*elements[type], type, clicked, pos, clear);
    }

    void CursorRouter::hold(UIElement::Type type)
    {
        captured = type;
        held_press = UI::get().get_cursor_press_id();
    }

    Cursor::State CursorRouter::send(UIElement& element, UIElement::Type type, bool clicked, Point<int16_t> pos,
        const Clear& clear)
    {
        clear(type);
        const auto result = element.send_cursor(clicked, pos);
        if (clicked && result.handled) hold(type);
        return result.state;
    }

    UIElement::Type CursorRouter::front(Elements& elements, const std::list<UIElement::Type>& order, bool clicked,
        Point<int16_t> pos)
    {
        UIElement::Type top = UIElement::NONE;
        for (const auto type : order)
        {
            auto& element = elements[type];
            if (!element || !element->is_active() ||
                !(element->is_in_range(pos) || element->remove_cursor(clicked, pos)))
                continue;
            // The covered element loses its hover; the new top keeps its own, so its buttons do not re-enter.
            if (top != UIElement::NONE) elements[top]->remove_cursor(false, pos);
            top = type;
        }
        return top;
    }
}
