#pragma once

#include "../../Template/Rectangle.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace jrc
{
    // Bottom NPC dialog geometry in UI pixels: portrait and name plate, scrolling text, footer buttons.
    struct NpcDialogLayout
    {
        using Rect = Rectangle<int16_t>;

        // Empty portrait and name when the portrait is hidden.
        Rect dialog, portrait, name, text, bar, footer;
        int32_t max_scroll = 0;

        // Dialog across the bottom of area; scale is UI pixels per CSS pixel.
        static NpcDialogLayout compute(Rect area, double scale, bool portrait, int32_t content_height)
        {
            const auto px = [scale](double css) { return static_cast<int>(std::ceil(css * scale)); };
            const auto rect = [](int l, int r, int t, int b) {
                return Rect(static_cast<int16_t>(l), static_cast<int16_t>(std::max(l, r)),
                    static_cast<int16_t>(t), static_cast<int16_t>(std::max(t, b)));
            };
            const int pad = px(12), gap = px(8), target = px(44), bar = px(12), line = px(20), name = px(22);
            const int width = std::min<int>(area.width(), px(760));
            const int left = area.l() + (area.width() - width) / 2, right = left + width;
            const int max_body = std::max(line, static_cast<int>(area.height() * 0.6) - 2 * pad - gap - target);
            const int face = std::min(px(96), max_body - name - gap / 2);
            const bool show = portrait && width >= px(400) && face >= px(40);
            const int min_body = show ? face + name + gap / 2 : line;
            const int body = std::clamp<int>(content_height, min_body, std::max(min_body, max_body));
            const int bottom = area.b(), top = bottom - (2 * pad + body + gap + target);

            NpcDialogLayout layout;
            layout.dialog = rect(left, right, top, bottom);
            if (show)
            {
                layout.portrait = rect(left + pad, left + pad + face, top + pad, top + pad + face);
                layout.name = rect(left + pad, left + pad + face, layout.portrait.b() + gap / 2,
                    layout.portrait.b() + gap / 2 + name);
            }
            const int text_left = left + pad + (show ? face + gap : 0);
            layout.bar = rect(right - pad - bar, right - pad, top + pad, top + pad + body);
            layout.text = rect(text_left, layout.bar.l() - gap, top + pad, top + pad + body);
            layout.footer = rect(left + pad, right - pad, layout.text.b() + gap, layout.text.b() + gap + target);
            layout.max_scroll = std::max<int32_t>(0, content_height - body);
            return layout;
        }

        struct Navigation { bool prev; bool next; bool ok; };
        static Navigation navigation(int16_t style, bool has_flags)
        {
            const bool prev = has_flags && (style & 0x00FF) != 0;
            const bool next = has_flags && (style & 0xFF00) != 0;
            // A last page still has a forward response even when Prev exists.
            return {prev, next, !next};
        }
    };
}
