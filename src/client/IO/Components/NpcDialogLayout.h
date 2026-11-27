#pragma once

#include "../../Template/Rectangle.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace jrc
{
    // NPC dialogue band in UI pixels: a fade above a solid region holding the sprite column with its name plate,
    // the scrolling text, End Chat, and the footer buttons. The band grows with its content up to 60% of the area.
    struct NpcDialogLayout
    {
        using Rect = Rectangle<int16_t>;

        // dialog is the whole band and solid its opaque part below the fade. portrait is the sprite area, which
        // rises above the band; it and the name plate are empty without a speaking NPC. footer is empty without
        // buttons, and the text takes its place.
        Rect dialog, solid, portrait, name, text, bar, footer, end;
        int32_t max_scroll = 0;

        // Band across the bottom of area; scale is UI pixels per CSS pixel.
        static NpcDialogLayout compute(Rect area, double scale, bool portrait, int32_t content_height, bool touch,
            bool buttons = true)
        {
            const auto px = [scale](double css) { return static_cast<int>(std::ceil(css * scale)); };
            const auto rect = [](int l, int r, int t, int b) {
                return Rect(static_cast<int16_t>(l), static_cast<int16_t>(std::max(l, r)),
                    static_cast<int16_t>(t), static_cast<int16_t>(std::max(t, b)));
            };
            const int pad = px(12), gap = px(8), bar = px(12), button = px(touch ? 44 : 36), line = px(20);
            const int left = area.l(), right = area.r(), plate_height = px(32), chip = px(touch ? 44 : 28);
            const int column = std::min(area.width() * 25 / 100, px(220));
            const bool show = portrait && column >= px(100);
            // The solid region: padding, the text, and the footer; the text scrolls beyond 60% of the area. It
            // stays tall enough for the name plate and for End Chat above the footer.
            const int footer_height = buttons ? button + gap : 0;
            const int chrome = 2 * pad + footer_height;
            const int min_body = std::max({line, buttons ? chip - pad : 0, show ? plate_height - footer_height : 0});
            const int max_body = std::max(min_body, area.height() * 60 / 100 - px(32) - chrome);
            const int body = std::clamp<int>(content_height, min_body, max_body);
            const int solid = std::min<int>(area.height(), chrome + body);
            const int fade = std::clamp<int>(area.height() - solid, 0, px(32));
            const int solid_top = area.b() - solid, top = solid_top - fade;

            NpcDialogLayout layout;
            layout.dialog = rect(left, right, top, area.b());
            layout.solid = rect(left, right, solid_top, area.b());
            if (show)
            {
                const int plate = std::min(px(160), column - gap);
                const int plate_left = left + (column - plate) / 2;
                layout.name = rect(plate_left, plate_left + plate, area.b() - pad - plate_height, area.b() - pad);
                layout.portrait = rect(left, left + column, std::min(top, layout.name.t() - px(200)),
                    layout.name.t() - gap / 2);
            }
            layout.end = rect(right - pad - px(112), right - pad, solid_top + gap / 2, solid_top + gap / 2 + chip);
            const int text_left = show ? left + column + pad : left + pad;
            const int text_right = std::min(text_left + area.width() * 70 / 100, layout.end.l() - 2 * gap - bar);
            const int text_bottom = buttons ? area.b() - pad - button - gap : area.b() - pad;
            if (buttons) layout.footer = rect(text_left, right - pad, area.b() - pad - button, area.b() - pad);
            layout.text = rect(text_left, text_right, solid_top + pad, text_bottom);
            layout.bar = rect(text_right + gap, text_right + gap + bar, layout.text.t(), layout.text.b());
            layout.max_scroll = std::max<int32_t>(0, content_height - layout.text.height());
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
