//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "UILogin.h"
#include "../../Net/TypedLogin.h"
#include "UILoginWait.h"

#include "../UI.h"
#include "../Components/AreaButton.h"
#include "../Components/PanelShell.h"
#include "../Components/TextFit.h"
#include "../Components/TownBackdrop.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"

#include "../../Configuration.h"
#include "../../Audio/Audio.h"
#include "../../Graphics/GraphicsGL.h"
#include "../../Net/Packets/LoginPackets.h"
#include "../../Constants.h"

#include "nlnx/nx.hpp"

#ifdef MS_PLATFORM_WASM
#include <emscripten.h>
#endif

#include <cmath>
#include <cstdlib>

namespace jrc
{
    namespace
    {
        // The window's soft drop shadow: black at 25 %.
        constexpr Color WINDOW_SHADOW{0x00000040u};

        // Draws texture smoothly stretched over area, whatever its origin.
        void draw_into(const Texture& texture, const Rectangle<int16_t>& area)
        {
            if (area.empty()) return;
            GraphicsGL::get().set_smooth(true);
            texture.draw(DrawArgument(area.getlt() + texture.get_origin(), Point<int16_t>(area.width(), area.height())));
            GraphicsGL::get().set_smooth(false);
        }

        // Module.LazyFS.WebsiteUrl from config.json, read like the other config keys; empty when unset.
        std::string website_url()
        {
#ifdef MS_PLATFORM_WASM
            char* value = (char*)EM_ASM_INT({
                var url = typeof Module !== 'undefined' && Module.LazyFS ? Module.LazyFS.WebsiteUrl : null;
                if (url === undefined || url === null) return 0;
                var str = url.toString();
                var length = lengthBytesUTF8(str) + 1;
                var heap = _malloc(length);
                stringToUTF8(str, heap, length);
                return heap;
            });
            if (!value) return {};
            std::string url(value);
            free(value);
            return url;
#else
            return {};
#endif
        }
    }

    UILogin::UILogin()
        : title(Text::A13B, Text::LEFT, Text::WHITE, "Log in"),
          account_hint(Text::A12M, Text::LEFT, Text::MUTED, "Maple ID"),
          password_hint(Text::A12M, Text::LEFT, Text::MUTED, "Password"),
          remember_label(Text::A11B, Text::LEFT, Text::SLATE, "Remember ID"),
          link_label(Text::A11B, Text::LEFT, Text::WHITE, "Create account"),
          error_label(Text::A11B, Text::LEFT, Text::WHITE),
          website(website_url())
    {
        Music("BgmUI.img/Title").play();
        TownBackdrop::new_visit();

        buttons[BT_LOGIN] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Log in", PanelButton::PRIMARY);
        buttons[BT_REMEMBER] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
        if (!website.empty())
            buttons[BT_CREATE_ACCOUNT] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());

        account = { Text::A12M, Text::LEFT, Text::SLATE, {}, 12 };
        account.set_key_callback(KeyAction::TAB, [&] {
            account.set_state(Textfield::NORMAL);
            password.set_state(Textfield::FOCUSED);
        });
        account.set_enter_callback([&](std::string) { login(); });
        account.set_browser_input(Textfield::BrowserInput::Username);

        password = { Text::A12M, Text::LEFT, Text::SLATE, {}, 12 };
        password.set_key_callback(KeyAction::TAB, [&] {
            password.set_state(Textfield::NORMAL);
            account.set_state(Textfield::FOCUSED);
        });
        password.set_enter_callback([&](std::string) { login(); });
#ifdef KITTY_TYPED_GAME
        password.set_limit(128);
#endif
        password.set_cryptchar('*');
        password.set_browser_input(Textfield::BrowserInput::Password);

        saveid = Setting<SaveLogin>::get().load();
        if (saveid)
        {
            account.change_text(Setting<DefaultAccount>::get().load());
            password.set_state(Textfield::FOCUSED);
        }
        else
        {
            account.set_state(Textfield::FOCUSED);
        }

        update_screen(Constants::viewwidth(), Constants::viewheight());
        active = true;
    }

    void UILogin::load_art()
    {
        art_loaded = true;
        sky = nl::nx::map["Back"]["login.img"]["back"]["24"];
        art = nl::nx::ui["Login.img"]["RaceSelect_new"]["Back0"]["1"]["0"];
        logo = nl::nx::ui["Login.img"]["Title_new"]["MSTitle"];
        layout_controls();
        town.start(TownBackdrop::TOWNS[TownBackdrop::visit_town()].mapid);
    }

    void UILogin::layout_controls()
    {
        layout = LoginLayout::compute(Constants::screen_ui(), Constants::layout_ui(), sky.get_dimensions(),
            art.get_dimensions(), logo.get_dimensions(), !error_text.empty(), !website.empty());
        const auto U = [this](double units) { return static_cast<int16_t>(std::lround(units * layout.unit)); };
        keyboard = Constants::keyboard_open() ? KeyboardBar::compute(Constants::screen_ui(), Constants::usable_ui(),
            layout.unit, 80, !error_text.empty()) : KeyboardBar{};

        account.set_padding(U(7));
        password.set_padding(U(7));
        dock_fields();
        auto& submit = static_cast<PanelButton&>(*buttons[BT_LOGIN]);
        submit.set_area(keyboard.shown() ? keyboard.button : layout.submit);
        submit.set_label_box(keyboard.shown() ? static_cast<float>(KeyboardBar::LABEL * layout.unit) : 0);

        // Remember ID and the link answer on their visible extent only.
        auto& remember = static_cast<AreaButton&>(*buttons[BT_REMEMBER]);
        remember.set_position(layout.remember.getlt());
        remember.set_size({static_cast<int16_t>(layout.check.width() + U(4) + remember_label.width()),
            layout.remember.height()});
        if (!website.empty())
        {
            auto& link = static_cast<AreaButton&>(*buttons[BT_CREATE_ACCOUNT]);
            link.set_position(layout.link.getlt());
            link.set_size({link_label.width(), layout.link.height()});
        }
        error_label.change_text(error_text);
        fit_text(error_label, layout.error.width());
    }

    void UILogin::dock_fields()
    {
        password_docked = password.get_state() == Textfield::FOCUSED;
        account.set_bounds(keyboard.shown() && !password_docked ? keyboard.field : layout.account);
        password.set_bounds(keyboard.shown() && password_docked ? keyboard.field : layout.password);
    }

    void UILogin::draw(float) const
    {
        GraphicsGL::get().drawscreenfill(0.0f, 0.0f, 0.0f, 1.0f);
        draw_into(sky, layout.sky);
        draw_into(art, layout.art);
        draw_into(logo, layout.logo);

        const auto U = [this](double units) { return static_cast<int16_t>(std::lround(units * layout.unit)); };
        const auto& window = layout.window;
        const auto& header = layout.header;
        UIStyle::draw_rounded({window.l(), window.r(), static_cast<int16_t>(window.t() + U(3)),
            static_cast<int16_t>(window.b() + U(3))}, layout.radius, WINDOW_SHADOW);
        UIStyle::draw_rounded(window, layout.radius, UIStyle::BODY);
        // A rounded header over a square strip keeps only its top corners round.
        UIStyle::draw_rounded(header, layout.radius, UIStyle::HEADER);
        UIStyle::draw_rounded({header.l(), header.r(), static_cast<int16_t>(header.t() + layout.radius), header.b()}, 0,
            UIStyle::HEADER);
        draw_text_in(title, {static_cast<int16_t>(header.l() + U(9)), header.r(), header.t(), header.b()}, Text::LEFT);

        const auto field = [&](const Textfield& input, const Text& hint, const Rectangle<int16_t>& box) {
            UIStyle::draw_rounded(box, U(5), UIStyle::WELL);
            if (input.get_state() == Textfield::FOCUSED)
                UIStyle::draw_outline(box, U(5), std::max<int16_t>(1, U(1)), UIStyle::STEEL);
            else if (input.empty())
                draw_text_in(hint, {static_cast<int16_t>(box.l() + U(7)), box.r(), box.t(), box.b()}, Text::LEFT);
            // A field docked in the keyboard bar also draws here, so the dimmed window keeps its text.
            input.draw(position + box.getlt() - input.get_bounds().getlt());
        };
        field(account, account_hint, layout.account);
        field(password, password_hint, layout.password);

        draw_text_in(error_label, layout.error, Text::LEFT, UIStyle::ORANGE_EDGE);

        const auto& check = layout.check;
        if (saveid)
        {
            UIStyle::draw_rounded(check, U(2.5), UIStyle::STEEL);
            UIIcons::draw_glyph_in(UIIcons::Glyph::CHECK, check);
        }
        else
        {
            UIStyle::draw_rounded(check, U(2.5), UIStyle::CARD);
            UIStyle::draw_outline(check, U(2.5), std::max<int16_t>(1, U(1)), UIStyle::TEXT_MUTED);
        }
        draw_text_in(remember_label, {static_cast<int16_t>(check.r() + U(4)), layout.remember.r(),
            layout.remember.t(), layout.remember.b()}, Text::LEFT);

        // Log in joins the keyboard bar, over the dimmed screen.
        for (const auto& [id, button] : buttons)
            if (!keyboard.shown() || id != BT_LOGIN) button->draw(position);

        if (!website.empty())
        {
            const bool hovered = buttons.at(BT_CREATE_ACCOUNT)->get_state() == Button::MOUSEOVER;
            draw_text_in(link_label, layout.link, Text::LEFT,
                hovered ? UIStyle::shade(UIStyle::SLATE, -0.3f) : UIStyle::SLATE);
        }
        if (!keyboard.shown()) return;
        keyboard.draw(Constants::screen_ui(), layout.unit, password_docked ? password : account,
            password_docked ? password_hint : account_hint, error_label);
        buttons.at(BT_LOGIN)->draw(position);
    }

    void UILogin::update()
    {
        if (!art_loaded) load_art();
        UIElement::update();
        town.update();

        // Focus can move between the fields while the bar shows (Tab, a tap on the other field).
        if (keyboard.shown()) dock_fields();
        account.update(position);
        password.update(position);
    }

    void UILogin::update_screen(int16_t width, int16_t height)
    {
        position = {};
        dimension = {width, height};
        layout_controls();
    }

    void UILogin::show_error(const std::string& text)
    {
        error_text = text;
        layout_controls();
    }

    std::string UILogin::failure_text(int32_t reason)
    {
        switch (reason)
        {
        case 2:
        case 3:
            return "This account is banned.";
        case 4:
            return "Incorrect password.";
        case 5:
            return "This Maple ID is not registered.";
        case 7:
            return "This account is already logged in.";
        // System errors, too many connections, and admission throttling.
        case 6:
        case 8:
        case 9:
        case 10:
        case 16:
            return SERVER_UNAVAILABLE;
        default:
            return {};
        }
    }

    void UILogin::login()
    {
        show_error({});
        UI::get().disable();
        UI::get().emplace<UILoginwait>();

        account.set_state(Textfield::NORMAL);
        password.set_state(Textfield::NORMAL);

#ifdef KITTY_TYPED_GAME
        game::TypedLogin::get().login(account.get_text(), password.get_text());
        password.change_text("");
#else
        LoginPacket(
            account.get_text(),
            password.get_text()
        ).dispatch();
#endif
    }

    Button::State UILogin::button_pressed(uint16_t id)
    {
        switch (id)
        {
        case BT_LOGIN:
            login();
            return Button::NORMAL;
        case BT_REMEMBER:
            saveid = !saveid;
            Setting<SaveLogin>::get().save(saveid);
            return Button::MOUSEOVER;
        case BT_CREATE_ACCOUNT:
#ifdef MS_PLATFORM_WASM
            EM_ASM({ window.open(UTF8ToString($0), '_blank', 'noopener'); }, website.c_str());
#endif
            return Button::MOUSEOVER;
        default:
            return Button::NORMAL;
        }
    }

    UIElement::CursorResult UILogin::send_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (Cursor::State new_state = account.send_cursor(cursorpos, clicked))
            return { new_state, true };

        if (Cursor::State new_state = password.send_cursor(cursorpos, clicked))
            return { new_state, true };

        // Under the keyboard bar the dimmed screen takes no presses.
        if (keyboard.shown() && !keyboard.button.contains(cursorpos))
            return { Cursor::IDLE, true };
        return UIElement::send_cursor(clicked, cursorpos);
    }
}
