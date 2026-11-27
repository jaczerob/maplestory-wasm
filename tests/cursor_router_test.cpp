#include <doctest/doctest.h>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Audio/Audio.h"
#include "client/Constants.h"
#include "client/IO/CursorRouter.h"
#include "client/IO/UI.h"
#include "client/IO/Components/PanelShell.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIHudButtons.h"

#include <algorithm>
#include <vector>

using namespace jrc;

namespace
{
    std::vector<KeyAction::Id> menu_actions;

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    size_t hover_sounds()
    {
        return static_cast<size_t>(std::count(test_support::played_sounds.begin(), test_support::played_sounds.end(),
            static_cast<size_t>(Sound::BUTTONOVER)));
    }

    // A window card with one OK button; Close closes it.
    class Probe : public UIPanel
    {
    public:
        explicit Probe(const Rectangle<int16_t>& ok) : UIPanel("Quests")
        {
            buttons[OK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "OK");
            update_screen(Constants::viewwidth(), Constants::viewheight());
            place_button(OK, ok);
        }

        int presses = 0;

    protected:
        Button::State button_pressed(uint16_t) override
        {
            ++presses;
            return Button::NORMAL;
        }

    private:
        static constexpr uint16_t OK = 0;
    };

    // The game's elements under a router, with the HUD icon row below a panel, as in UIStateGame.
    struct Game
    {
        CursorRouter::Elements elements;
        std::list<UIElement::Type> order{UIElement::HUDBUTTONS, UIElement::QUESTLOG};
        UIElement::Type focused = UIElement::NONE;
        CursorRouter router;

        explicit Game(const Rectangle<int16_t>& ok)
        {
            test_support::HudFixture::reset();
            menu_actions.clear();
            elements[UIElement::HUDBUTTONS] = std::make_unique<UIHudButtons>();
            elements[UIElement::QUESTLOG] = std::make_unique<Probe>(ok);
        }

        Probe& panel() { return static_cast<Probe&>(*elements[UIElement::QUESTLOG]); }

        std::optional<Cursor::State> send(Cursor::State state, Point<int16_t> pos)
        {
            const bool clicked = state == Cursor::CLICKING;
            const auto clear = [&](UIElement::Type except) {
                for (const auto type : order)
                    if (type != except && elements[type] && elements[type]->is_active())
                        elements[type]->remove_cursor(clicked, pos);
            };
            return router.route(elements, order, focused, state, pos, clear);
        }

        // A browser click: press, the move GLFW reports with the held state, then release.
        void click(Point<int16_t> pos)
        {
            ++test_support::cursor_press_id;
            send(Cursor::CLICKING, pos);
            send(Cursor::CLICKING, pos);
            send(Cursor::IDLE, pos);
        }
    };

    // The zoomed 1920 x 1080 desktop view: 800 x 450 UI pixels.
    void desktop()
    {
        Constants::set_viewport_metrics(1920, 1080, 1);
        Constants::set_usable_ui(0, 0, 1920, 1080, false, false);
        Constants::zoom_game_ui(true);
    }

    Rectangle<int16_t> cash_shop_icon()
    {
        return UnifiedHudLayout::current().icon_buttons[UnifiedHudLayout::CASHSHOP];
    }
}

namespace jrc
{
    void UI::send_menu(KeyAction::Id action) { menu_actions.push_back(action); }
    void Text::change_color(Color value) { color = value; }
}

TEST_CASE("Moving over a window's button above another element plays the hover sound once per entry")
{
    desktop();
    // The OK button sits over the HUD icon row, so both elements are under the pointer, as the NPC dialogue's
    // OK sits over the HUD's bottom row.
    const auto icon = UnifiedHudLayout::current().icon_buttons[UnifiedHudLayout::MENU];
    Game game(icon);
    REQUIRE(game.elements[UIElement::HUDBUTTONS]->is_in_range(center(icon)));

    for (int16_t dx = -3; dx <= 3; ++dx)
        CHECK(game.send(Cursor::IDLE, center(icon) + Point<int16_t>(dx, 0)) == Cursor::CANCLICK);
    CHECK(hover_sounds() == 1);
    CHECK(menu_actions.empty());

    // Leaving and entering again plays it again; hovering empty panel body plays nothing.
    game.send(Cursor::IDLE, {100, 200});
    game.send(Cursor::IDLE, {101, 200});
    CHECK(hover_sounds() == 1);
    game.send(Cursor::IDLE, center(icon));
    CHECK(hover_sounds() == 2);
}

TEST_CASE("A press that closes a window activates nothing beneath it on that press or its release")
{
    desktop();
    const auto close = PanelFrame::compute(Constants::usable_ui(), Constants::ui_per_css(), false, false, false).close;
    const auto icon = cash_shop_icon();
    const Rectangle<int16_t> both{std::max(close.l(), icon.l()), std::min(close.r(), icon.r()),
        std::max(close.t(), icon.t()), std::min(close.b(), icon.b())};
    // The Close glyph covers the Cash Shop icon at the top right.
    REQUIRE(both.width() > 0);
    REQUIRE(both.height() > 0);
    Game game(Rectangle<int16_t>{});

    game.click(center(both));
    CHECK_FALSE(game.panel().is_active());
    CHECK(menu_actions.empty());
    // Dragging on with the button held still reaches nothing.
    CHECK(game.send(Cursor::CLICKING, center(icon)) == Cursor::IDLE);
    CHECK(menu_actions.empty());
    game.send(Cursor::IDLE, center(icon));

    // The next press reaches the icon as usual.
    game.click(center(icon));
    CHECK((menu_actions == std::vector<KeyAction::Id>{KeyAction::CASHSHOP}));
}

TEST_CASE("A press on a window's backdrop is claimed, nothing beneath reacts, and the window stays open")
{
    desktop();
    const auto icon = cash_shop_icon();
    const auto card = PanelFrame::compute(Constants::usable_ui(), Constants::ui_per_css(), false, false, false).card;
    // The Cash Shop icon reaches past the card's right edge onto the backdrop.
    const Point<int16_t> backdrop(static_cast<int16_t>((card.r() + icon.r()) / 2), center(icon).y());
    REQUIRE(icon.contains(backdrop));
    REQUIRE_FALSE(card.contains(backdrop));
    Game game(Rectangle<int16_t>{});

    game.click(backdrop);
    CHECK(game.panel().is_active());
    CHECK(menu_actions.empty());
    CHECK(hover_sounds() == 0);
    // The press stays with the window while it is held, even over the icon.
    ++test_support::cursor_press_id;
    CHECK(game.send(Cursor::CLICKING, backdrop).has_value());
    CHECK(game.router.captured == UIElement::QUESTLOG);
    game.send(Cursor::CLICKING, center(icon));
    game.send(Cursor::IDLE, center(icon));
    CHECK(menu_actions.empty());
    // Below the card, over the EXP line, nothing reaches the world either.
    const auto exp_line = UnifiedHudLayout::current().exp;
    REQUIRE(exp_line.t() > card.b());
    ++test_support::cursor_press_id;
    CHECK(game.send(Cursor::CLICKING, center(exp_line)).has_value());
    game.send(Cursor::IDLE, center(exp_line));
    CHECK(game.panel().is_active());

    // Without the window, the icon works again.
    game.panel().deactivate();
    game.click(backdrop);
    CHECK((menu_actions == std::vector<KeyAction::Id>{KeyAction::CASHSHOP}));
}

TEST_CASE("A window that handles a press keeps the press while open, and unhandled presses reach the world")
{
    desktop();
    const auto icon = UnifiedHudLayout::current().icon_buttons[UnifiedHudLayout::MENU];
    Game game(Rectangle<int16_t>(100, 200, 100, 140));

    // Pressing OK and dragging over the icon row keeps the press on the panel.
    ++test_support::cursor_press_id;
    CHECK(game.send(Cursor::CLICKING, {150, 120}) == Cursor::CLICKING);
    CHECK(game.panel().presses == 1);
    CHECK(game.router.captured == UIElement::QUESTLOG);
    game.send(Cursor::CLICKING, center(icon));
    CHECK(menu_actions.empty());
    game.send(Cursor::IDLE, center(icon));
    CHECK(game.router.captured == UIElement::NONE);
    CHECK(game.panel().presses == 1);

    // With the panel closed, a press on empty space belongs to the world and a press on the icon to the HUD.
    game.panel().deactivate();
    ++test_support::cursor_press_id;
    CHECK_FALSE(game.send(Cursor::CLICKING, {400, 300}).has_value());
    game.send(Cursor::IDLE, {400, 300});
    game.click(center(icon));
    CHECK((menu_actions == std::vector<KeyAction::Id>{KeyAction::MAINMENU}));
    // The pressed element moves to the front.
    CHECK(game.order.back() == UIElement::HUDBUTTONS);
}

TEST_CASE("A focused element that closes on a press passes nothing on, and a closed focus is released")
{
    desktop();
    const auto icon = cash_shop_icon();
    Game game(Rectangle<int16_t>{});
    game.focused = UIElement::QUESTLOG;
    const auto close = PanelFrame::compute(Constants::usable_ui(), Constants::ui_per_css(), false, false, false).close;

    ++test_support::cursor_press_id;
    game.send(Cursor::CLICKING, center(close));
    CHECK_FALSE(game.panel().is_active());
    CHECK(game.send(Cursor::CLICKING, center(icon)) == Cursor::IDLE);
    CHECK(menu_actions.empty());

    // The release drops the closed focus without routing; after that the HUD gets presses again.
    CHECK(game.send(Cursor::IDLE, center(icon)) == Cursor::IDLE);
    CHECK(game.focused == UIElement::NONE);
    game.click(center(icon));
    CHECK((menu_actions == std::vector<KeyAction::Id>{KeyAction::CASHSHOP}));
}
