#pragma once
#include "../../Constants.h"
#include "../../Template/Rectangle.h"

#include <algorithm>
#include <cmath>

namespace jrc
{
    // Login screen rectangles in UI pixels. Sizes are in units u = min(W / 640, H / 360) of the screen:
    // a cover-scaled sky, the art at the bottom left, and a 200 u window 40 u from the right with the logo above it.
    struct LoginLayout
    {
        Rectangle<int16_t> sky, art, logo, window, header, account, password, error, remember, check, submit, link;
        double unit = 1;
        int16_t radius = 0;

        // screen: the whole canvas; usable: the area left by safe-area insets and the on-screen keyboard.
        // sky, art and logo are artwork sizes (empty while unloaded). error and link reserve their rows.
        static LoginLayout compute(const Rectangle<int16_t>& screen, const Rectangle<int16_t>& usable,
            Point<int16_t> sky, Point<int16_t> art, Point<int16_t> logo, bool error, bool link)
        {
            LoginLayout layout;
            const double u = layout.unit = Constants::ui_zoom_for(screen.width(), screen.height());
            const auto U = [u](double units) { return static_cast<int16_t>(std::lround(units * u)); };
            const auto rect = [](double l, double t, double w, double h) {
                return Rectangle<int16_t>(static_cast<int16_t>(std::lround(l)), static_cast<int16_t>(std::lround(l + w)),
                    static_cast<int16_t>(std::lround(t)), static_cast<int16_t>(std::lround(t + h)));
            };
            const double W = screen.width(), H = screen.height();

            if (sky.x() > 0 && sky.y() > 0)
            {
                const double scale = std::max(W / sky.x(), H / sky.y());
                const double w = sky.x() * scale, h = sky.y() * scale;
                // Horizon detail sits low in the sky art, so its overflow crops 70 % from the top.
                layout.sky = rect(screen.l() + (W - w) / 2, screen.t() + (H - h) * 0.7, w, h);
            }
            if (art.x() > 0 && art.y() > 0)
            {
                // Capped by width so a 4:3 screen shrinks the art instead of sliding it under the window.
                const double h = std::min(1.04 * H, 0.53 * W);
                layout.art = rect(screen.l(), screen.b() + 0.04 * H - h, h * art.x() / art.y(), h);
            }

            // Window rows in u from its top: header, fields, optional error, Remember ID, Log in, optional link.
            constexpr double HEADER = 24, PAD = 9, FIELD = 24, GAP = 6, LINE = 10, BUTTON = 26, LINK = 9;
            const double account_top = HEADER + PAD, password_top = account_top + FIELD + GAP;
            const double error_top = password_top + FIELD + GAP;
            const double remember_top = error_top + (error ? LINE + GAP : 0);
            const double submit_top = remember_top + LINE + GAP;
            const double link_top = submit_top + BUTTON + GAP;
            const double height = (link ? link_top + LINK : submit_top + BUTTON) + PAD;

            const int16_t right = usable.r() - U(40);
            const int16_t left = right - U(200);
            const int16_t margin = U(4);
            int top = screen.t() + screen.height() / 2 - U(60);
            // A short usable area (on-screen keyboard) keeps the fields, then Log in, inside it.
            top = std::min(top, usable.b() - margin - U(submit_top + BUTTON));
            top = std::max(top, usable.t() + margin - U(account_top));

            const auto row = [&](double offset, double h, double inset) {
                return Rectangle<int16_t>(static_cast<int16_t>(left + U(inset)), static_cast<int16_t>(right - U(inset)),
                    static_cast<int16_t>(top + U(offset)), static_cast<int16_t>(top + U(offset + h)));
            };
            layout.radius = U(8);
            layout.window = row(0, height, 0);
            layout.header = row(0, HEADER, 0);
            layout.account = row(account_top, FIELD, PAD);
            layout.password = row(password_top, FIELD, PAD);
            layout.error = error ? row(error_top, LINE, PAD) : Rectangle<int16_t>();
            layout.remember = row(remember_top, LINE, PAD);
            layout.check = {layout.remember.l(), static_cast<int16_t>(layout.remember.l() + layout.remember.height()),
                layout.remember.t(), layout.remember.b()};
            layout.submit = row(submit_top, BUTTON, PAD);
            layout.link = link ? row(link_top, LINK, PAD) : Rectangle<int16_t>();

            if (logo.x() > 0 && logo.y() > 0)
            {
                const double w = 170 * u, h = w * logo.y() / logo.x();
                layout.logo = rect((left + right - w) / 2, top - U(4) - h, w, h);
            }
            return layout;
        }
    };
}
