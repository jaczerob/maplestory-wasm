#pragma once

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace jrc
{
    enum class HudStyle { MODERN, CLASSIC };

    inline HudStyle& hud_style_value()
    {
        static HudStyle value = [] {
#ifdef __EMSCRIPTEN__
            const bool classic = EM_ASM_INT({
                try { return localStorage.getItem('kitty.hudStyle') === 'classic' ? 1 : 0; }
                catch (_) { return 0; }
            });
            return classic ? HudStyle::CLASSIC : HudStyle::MODERN;
#else
            return HudStyle::MODERN;
#endif
        }();
        return value;
    }

    inline HudStyle hud_style() { return hud_style_value(); }

    inline bool set_hud_style(HudStyle style)
    {
        if (style != HudStyle::MODERN && style != HudStyle::CLASSIC) return false;
        hud_style_value() = style;
#ifdef __EMSCRIPTEN__
        return EM_ASM_INT({
            try {
                localStorage.setItem('kitty.hudStyle', $0 ? 'classic' : 'modern');
                return 1;
            } catch (_) { return 0; }
        }, style == HudStyle::CLASSIC);
#else
        return true;
#endif
    }
}
