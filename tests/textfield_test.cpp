#include <doctest/doctest.h>
#include "client/IO/Components/Textfield.h"
#include "client/IO/UI.h"
#include "client/IO/Components/ScrollingNotice.h"
#include "client/Graphics/Animation.h"
#include "client/Graphics/Texture.h"

namespace jrc
{
    std::vector<std::pair<std::string, Point<int16_t>>> text_draws;

    Text::Layout::Layout() {}
    Text::Text(Font f, Alignment a, Color c, Background b, const std::string& t, uint16_t mw, bool fm)
        : font(f), alignment(a), color(c), background(b), maxwidth(mw), formatted(fm), text(t) {}
    Text::Text(Font f, Alignment a, Color c, const std::string& t, uint16_t mw, bool fm)
        : Text(f, a, c, NONE, t, mw, fm) {}
    Text::Text() : Text(A11M, LEFT, BLACK) {}
    void Text::change_text(const std::string& value) { text = value; }
    const std::string& Text::get_text() const { return text; }
    uint16_t Text::advance(size_t pos) const { return static_cast<uint16_t>(pos * 8); }
    int16_t Text::width() const { return static_cast<int16_t>(text.size() * 8); }
    void Text::draw(const DrawArgument& args) const { text_draws.emplace_back(text, args.getpos()); }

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
    Texture::~Texture() {}
}

TEST_CASE("Textfield inserts mapped characters on key press and repeat")
{
    using namespace jrc;
    Textfield field(Text::A11M, Text::LEFT, Text::LIGHTGREY, {{0, 0}, {100, 20}}, 3);

    field.send_key(KeyType::LETTER, 'a', true);
    CHECK(field.get_text() == "a");
    field.send_key(KeyType::LETTER, 'a', false);
    CHECK(field.get_text() == "a");
    field.send_key(KeyType::LETTER, 'A', true);
    CHECK(field.get_text() == "aA");
    field.send_key(KeyType::NUMBER, '2', true);
    CHECK(field.get_text() == "aA2");
    field.send_key(KeyType::LETTER, 'A', true);
    CHECK(field.get_text() == "aA2");
    field.send_key(KeyType::ACTION, KeyAction::BACK, true);
    CHECK(field.get_text() == "aA");
    field.send_key(KeyType::ACTION, KeyAction::BACK, false);
    CHECK(field.get_text() == "aA");
}

TEST_CASE("Textfield keeps content and focus and accepts edits after bounds shrink")
{
    using namespace jrc;
    Textfield field(Text::A11M, Text::LEFT, Text::LIGHTGREY, {{0, 0}, {300, 20}}, 0);
    field.change_text("typed text");
    field.set_state(Textfield::FOCUSED);

    field.set_bounds({{10, 5}, {100, 25}});

    CHECK(field.get_text() == "typed text");
    CHECK(field.get_state() == Textfield::FOCUSED);
    CHECK(field.get_bounds().getlt() == Point<int16_t>(10, 5));
    CHECK(field.get_bounds().getrb() == Point<int16_t>(100, 25));

    text_draws.clear();
    field.draw({});
    CHECK(text_draws[0].first == "typed text");

    field.set_bounds({{10, 5}, {50, 25}});
    text_draws.clear();
    field.draw({});
    CHECK(text_draws[0].first == "text");
    CHECK(text_draws[1].second.x() == 42);

    field.send_key(KeyType::ACTION, KeyAction::LEFT, true);
    field.send_key(KeyType::ACTION, KeyAction::LEFT, true);
    text_draws.clear();
    field.draw({});
    CHECK(text_draws[0].first == "d te");

    field.set_bounds({{10, 5}, {10, 25}});
    text_draws.clear();
    field.draw({});
    CHECK(text_draws.size() == 1);
    CHECK(text_draws[0].first.empty());

    field.set_bounds({{10, 5}, {100, 25}});
    field.send_key(KeyType::ACTION, KeyAction::RIGHT, true);
    field.send_key(KeyType::ACTION, KeyAction::RIGHT, true);

    for (int i = 0; i < 7; ++i)
        field.send_key(KeyType::ACTION, KeyAction::BACK, true);
    field.send_key(KeyType::LETTER, 'x', true);
    field.send_key(KeyType::LETTER, 'y', true);
    CHECK(field.get_text() == "typxy");
    field.send_key(KeyType::LETTER, 'z', true);
    CHECK(field.get_text() == "typxy");
}

TEST_CASE("Browser edits keep the caret and enforce the current field limits")
{
    using namespace jrc;
    Textfield field(Text::A11M, Text::LEFT, Text::LIGHTGREY, {{0, 0}, {300, 20}}, 4);
    field.set_browser_input(Textfield::BrowserInput::Text);
    field.apply_browser_edit("ab\ncde", 2);
    CHECK(field.get_text() == "abcd");
    field.send_key(KeyType::ACTION, KeyAction::BACK, true);
    CHECK(field.get_text() == "acd");

    field.set_browser_input(Textfield::BrowserInput::Number);
    field.apply_browser_edit("a1+23b", 6);
    CHECK(field.get_text() == "123");
    field.apply_browser_edit("", 0);
    CHECK(field.empty());
}

TEST_CASE("Soft-keyboard deletions match desktop Backspace at the caret")
{
    using namespace jrc;
    Textfield browser(Text::A11M, Text::LEFT, Text::LIGHTGREY, {{0, 0}, {300, 20}}, 0);
    Textfield desktop(Text::A11M, Text::LEFT, Text::LIGHTGREY, {{0, 0}, {300, 20}}, 0);
    browser.set_browser_input(Textfield::BrowserInput::Text);
    browser.apply_browser_edit("abcd", 4);
    desktop.change_text("abcd");

    // One character per press, then mid-text: the caret stays in the gap for the next letter.
    browser.apply_browser_edit("abc", 3);
    desktop.send_key(KeyType::ACTION, KeyAction::BACK, true);
    CHECK(browser.get_text() == desktop.get_text());
    browser.apply_browser_edit("ac", 1);
    desktop.send_key(KeyType::ACTION, KeyAction::LEFT, true);
    desktop.send_key(KeyType::ACTION, KeyAction::BACK, true);
    for (auto* field : {&browser, &desktop})
        field->send_key(KeyType::LETTER, 'x', true);
    CHECK(browser.get_text() == "axc");
    CHECK(desktop.get_text() == "axc");

    // Held to empty, and once more on an empty field, is harmless.
    browser.apply_browser_edit("", 0);
    browser.apply_browser_edit("", 0);
    CHECK(browser.empty());

    // A caret past the end clamps to it.
    browser.apply_browser_edit("ab", 99);
    browser.send_key(KeyType::LETTER, 'z', true);
    CHECK(browser.get_text() == "abz");
}
