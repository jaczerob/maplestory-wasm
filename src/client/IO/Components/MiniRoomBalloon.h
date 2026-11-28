#pragma once
#include "../../Graphics/Text.h"
#include "../../Template/Rectangle.h"

#include <string>

namespace jrc
{
    // Code-drawn mini-room balloon: an optionally locked title over a detail line, anchored by its bottom center.
    class MiniRoomBalloon
    {
    public:
        MiniRoomBalloon(const std::string& title, const std::string& detail, bool locked);

        void draw(Point<int16_t> anchor) const;
        // Screen area drawn for anchor; the click target.
        Rectangle<int16_t> bounds(Point<int16_t> anchor) const;

        static constexpr int16_t PADDING = 5, LINE_GAP = 2, LOCK = 10, LOCK_GAP = 3;

    private:
        Text title, detail;
        bool locked;
    };
}
