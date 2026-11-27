#include <doctest/doctest.h>
#include "client/IO/UIStateLogin.h"
#include "client/IO/UI.h"
#include "client/IO/KeyAction.h"
#include "client/IO/KeyType.h"
#include "client/IO/UITypes/UILogin.h"
#include "client/IO/Components/ScrollingNotice.h"
#include "client/Graphics/Animation.h"
#include "client/Graphics/Texture.h"
#include "client/Constants.h"

#include <string>
#include <vector>

namespace
{
    std::vector<std::string> drawn;

    class Probe : public jrc::UIElement
    {
    public:
        Probe(jrc::UIElement::Type type, std::string name) : name(std::move(name))
        {
            set_type(type);
        }

        void draw(float) const override { drawn.push_back(name); }
        void update() override { ++updates; }
        void update_screen(int16_t width, int16_t height) override
        {
            ++resizes;
            screen_size = {width, height};
        }
        void send_key(int32_t keycode, bool pressed, bool) override { if (pressed) keys.push_back(keycode); }
        void doubleclick(jrc::Point<int16_t>) override { ++doubleclicks; }
        bool is_in_range(jrc::Point<int16_t>) const override { return true; }
        int updates = 0;
        int resizes = 0;
        int doubleclicks = 0;
        std::vector<int32_t> keys;
        jrc::Point<int16_t> screen_size;

    private:
        std::string name;
    };

    Probe* add(jrc::UIStateLogin& state, jrc::UIElement::Type type,
        const std::string& name, bool focused = false)
    {
        auto iter = state.pre_add(type, false, focused);
        auto element = std::make_unique<Probe>(type, name);
        Probe* result = element.get();
        iter.second() = std::move(element);
        return result;
    }
}

namespace jrc
{
    Text::Layout::Layout() {}
    Text::Text(Font f, Alignment a, Color c, Background b, const std::string& t, uint16_t mw, bool fm)
        : font(f), alignment(a), color(c), background(b), maxwidth(mw), formatted(fm), text(t) {}
    Text::Text(Font f, Alignment a, Color c, const std::string& t, uint16_t mw, bool fm)
        : Text(f, a, c, NONE, t, mw, fm) {}
    Text::Text() : Text(A11M, LEFT, BLACK) {}
    void Text::change_text(const std::string& value) { text = value; }
    uint16_t Text::advance(size_t pos) const { return static_cast<uint16_t>(pos * 8); }
    void Text::draw(const DrawArgument&) const {}
    Text::Metrics Text::metrics() const { return {}; }

    UI::UI() {}
    void UI::quit() {}
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    Keyboard::Keyboard() {}
    Cursor::Cursor() {}
    ScrollingNotice::ScrollingNotice() {}
    Animation::Animation() {}
    Frame::Frame() {}
    ColorBox::ColorBox() {}
    Texture::Texture() {}
    Texture::~Texture() {}

    UIElement::UIElement() : position(), dimension(), active(true), type(NONE), handled_button_press_id(0) {}
    void UIElement::draw(float) const {}
    void UIElement::draw_checked(float alpha) const { draw(alpha); }
    void UIElement::update() {}
    void UIElement::update_screen(int16_t, int16_t) {}
    void UIElement::makeactive() { active = true; }
    void UIElement::deactivate() { active = false; }
    bool UIElement::is_active() const { return active; }
    void UIElement::toggle_active() { active = !active; }
    Button::State UIElement::button_pressed(uint16_t) { return Button::NORMAL; }
    void UIElement::send_icon(const Icon&, Point<int16_t>) {}
    void UIElement::doubleclick(Point<int16_t>) {}
    void UIElement::rightclick(Point<int16_t>) {}
    bool UIElement::is_in_range(Point<int16_t>) const { return false; }
    bool UIElement::remove_cursor(bool, Point<int16_t>) { return false; }
    UIElement::CursorResult UIElement::send_cursor(bool, Point<int16_t>) { return {}; }
    void UIElement::send_scroll(double) {}
    void UIElement::send_key(int32_t, bool, bool) {}
    UIElement::Type UIElement::get_type() const { return type; }
    void UIElement::set_type(Type value) { type = value; }

    UILogin::UILogin() : UIElement() {}
    void UILogin::draw(float) const {}
    void UILogin::update() {}
    void UILogin::update_screen(int16_t, int16_t) {}
    UIElement::CursorResult UILogin::send_cursor(bool, Point<int16_t>) { return {}; }
    Button::State UILogin::button_pressed(uint16_t) { return Button::NORMAL; }
}

TEST_CASE("Focused login notice draws above character creation")
{
    using namespace jrc;
    UIStateLogin state;
    Probe* creation = add(state, UIElement::CHARCREATION, "creation");
    Probe* notice = add(state, UIElement::LOGINNOTICE, "notice", true);

    state.draw(1.0f, {});
    CHECK((drawn == std::vector<std::string>{"creation", "notice"}));

    drawn.clear();
    notice->deactivate();
    state.draw(1.0f, {});
    CHECK((drawn == std::vector<std::string>{"creation"}));
    CHECK(creation->is_active());
}

TEST_CASE("Login resize reaches inactive retained elements without updating them")
{
    using namespace jrc;
    Constants::set_viewsize(800, 600);
    UIStateLogin state;
    Probe* creation = add(state, UIElement::CHARCREATION, "creation");
    Probe* notice = add(state, UIElement::LOGINNOTICE, "notice", true);
    creation->deactivate();

    Constants::set_viewsize(640, 480);
    state.update();

    CHECK(creation->resizes == 1);
    CHECK(creation->screen_size == Point<int16_t>(640, 480));
    CHECK(creation->updates == 0);
    CHECK(notice->resizes == 1);
    CHECK(notice->updates == 1);

    creation->makeactive();
    state.update();
    CHECK(creation->updates == 1);
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Character select takes keys and double-clicks unless a dialog is open")
{
    using namespace jrc;
    UIStateLogin state;
    Probe* select = add(state, UIElement::CHARSELECT, "select");

    state.send_key(KeyType::ACTION, KeyAction::RIGHT, true, false);
    state.send_key(KeyType::ACTION, KeyAction::RETURN, true, false);
    state.doubleclick({10, 10});
    CHECK((select->keys == std::vector<int32_t>{KeyAction::RIGHT, KeyAction::RETURN}));
    CHECK(select->doubleclicks == 1);

    // A focused notice is modal: it takes both and character select gets neither.
    Probe* notice = add(state, UIElement::LOGINNOTICE, "notice", true);
    state.send_key(KeyType::ACTION, KeyAction::LEFT, true, false);
    state.doubleclick({10, 10});
    CHECK((notice->keys == std::vector<int32_t>{KeyAction::LEFT}));
    CHECK(notice->doubleclicks == 1);
    CHECK(select->keys.size() == 2);
    CHECK(select->doubleclicks == 1);

    // Inactive screens take nothing.
    notice->deactivate();
    select->deactivate();
    state.send_key(KeyType::ACTION, KeyAction::LEFT, true, false);
    CHECK(select->keys.size() == 2);
}
