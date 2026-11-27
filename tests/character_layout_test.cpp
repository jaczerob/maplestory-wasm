#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Character/Look/CharLook.h"
#include "client/Configuration.h"
#include "client/Constants.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UICharCreation.h"
#include "client/IO/UITypes/UICharSelect.h"
#include "client/IO/UITypes/UISoftKey.h"
#include "client/Net/LoginChannels.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>

namespace
{
    using namespace jrc;
    std::vector<float> screen_fills;
    std::vector<std::string> drawn_texts;
    Textfield* focused_textfield = nullptr;
    uint64_t press_id = 1;
    int returns_to_login = 0;

    template<class Element>
    class TestElement : public Element
    {
    public:
        using Element::Element;
        auto button_bounds(uint16_t id) const { return this->buttons.at(id)->bounds(this->position); }
        Button::State button_state(uint16_t id) const { return this->buttons.at(id)->get_state(); }

        bool tap(uint16_t id)
        {
            const auto bounds = button_bounds(id);
            const Point<int16_t> pin((bounds.l() + bounds.r()) / 2, (bounds.t() + bounds.b()) / 2);
            ++press_id;
            const auto handled = this->send_cursor(true, pin).handled;
            this->send_cursor(false, pin);
            return handled;
        }
    };

    class CharacterSelection : public TestElement<UICharSelect>
    {
    public:
        using TestElement::TestElement;
        Point<int16_t> location() const { return position; }
    };

    class CharacterCreation : public TestElement<UICharcreation>
    {
    public:
        Point<int16_t> location() const { return position; }
    };

    struct ResetView
    {
        ~ResetView()
        {
            Constants::set_viewsize(800, 600);
            Constants::set_usable_ui(0, 0, 800, 600, false, false);
        }
    };

    void landscape(double visible_height = 320)
    {
        Constants::set_viewport_metrics(568, 320, 2);
        Constants::set_usable_ui(16, 0, 552, visible_height, true, false);
    }

    bool inside(const jrc::Rectangle<int16_t>& bounds)
    {
        return Constants::usable_ui().contains(bounds.getlt()) && Constants::usable_ui().contains(bounds.getrb());
    }

    auto find_bitmap(size_t id)
    {
        return std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [id](const auto& draw) { return draw.bitmap.id() == id; });
    }
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    void GraphicsGL::drawscreenfill(float, float, float, float alpha) { screen_fills.push_back(alpha); }
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}
    void GraphicsGL::draw(const nl::bitmap&, const Rectangle<int16_t>&, const Color&, float) {}
    void GraphicsGL::addbitmap(const nl::bitmap&) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string& text, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) { drawn_texts.push_back(text); }

    void OutPacket::dispatch() {}
    void return_to_login() { ++returns_to_login; }

    UI::UI() : cursor_press_id(1), enabled(true), quitted(false) {}
    void UI::disable() { enabled = false; }
    void UI::enable() { enabled = true; }
    void UI::quit() { quitted = true; }
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    void UI::focus_textfield(Textfield* textfield) { focused_textfield = textfield; }
    void UI::blur_textfield(Textfield* textfield) { if (focused_textfield == textfield) focused_textfield = nullptr; }
    void UI::remove_textfield() { focused_textfield = nullptr; }

    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}

    Music::Music(const std::string&) {}
    void Music::play() const {}
    Sound::Sound() : id(0) {}
    Sound::Sound(nl::node) : id(0) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
}

TEST_CASE("Character selection centers populated actors, name tags and empty slots")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    test_support::NxFile characters("Character.nx", nl::nx::character);
    test_support::NxFile strings("String.nx", nl::nx::string);
    using namespace jrc;

    ResetView reset_view;
    Constants::set_viewsize(800, 600);
    CharLook::init();
    BodyDrawinfo anchors;
    anchors.init();

    CharEntry entry{};
    entry.stats.name = "ViewportHero";
    entry.look.skin = 0;
    entry.look.faceid = 20000;
    entry.look.hairid = 30000;
    CharacterSelection selection({entry}, 1, 9, -1, {}, 0);
    const size_t body = nl::nx::character["00002000.img"]["walk1"]["0"]["body"].get_bitmap().id();
    const size_t tag = ui.root()["Login.img"]["CharSelect"]["nameTag"]["1"]["0"].get_bitmap().id();

    test_support::draws.clear();
    selection.draw(1.0f);
    auto actor = find_bitmap(body);
    auto nametag = find_bitmap(tag);
    REQUIRE(actor != test_support::draws.end());
    REQUIRE(nametag != test_support::draws.end());
    const auto actor_before = actor->bounds;
    const auto tag_before = nametag->bounds;
    const auto slot_id = nl::nx::ui["Login.img"]["CharSelect"]["buyCharacter"]["0"].get_bitmap().id();
    auto slot = find_bitmap(slot_id);
    REQUIRE(slot != test_support::draws.end());
    const auto slot_before = slot->bounds;
    CHECK(std::count_if(test_support::draws.begin(), test_support::draws.end(),
        [slot_id](const auto& draw) { return draw.bitmap.id() == slot_id; }) == 7);

    selection.update_screen(1200, 800);
    test_support::draws.clear();
    selection.draw(1.0f);
    actor = find_bitmap(body);
    nametag = find_bitmap(tag);
    REQUIRE(actor != test_support::draws.end());
    REQUIRE(nametag != test_support::draws.end());
    CHECK(actor->bounds.l() - actor_before.l() == 200);
    CHECK(actor->bounds.t() - actor_before.t() == 100);
    CHECK(nametag->bounds.l() - tag_before.l() == 200);
    CHECK(nametag->bounds.t() - tag_before.t() == 100);
    slot = find_bitmap(slot_id);
    REQUIRE(slot != test_support::draws.end());
    CHECK(slot->bounds.l() - slot_before.l() == 200);
    CHECK(slot->bounds.t() - slot_before.t() == 100);

    CHECK(selection.button_pressed(6) == Button::IDENTITY);
    test_support::draws.clear();
    selection.draw(1.0f);
    CHECK(std::count_if(test_support::draws.begin(), test_support::draws.end(),
        [slot_id](const auto& draw) { return draw.bitmap.id() == slot_id; }) == 1);
    CHECK(find_bitmap(body) == test_support::draws.end());

    landscape();
    selection.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(inside(selection.button_bounds(0)));
    CHECK(inside(selection.button_bounds(1)));
    CHECK(inside(selection.button_bounds(2)));
    CHECK(selection.button_state(2) == Button::DISABLED);
    CHECK_FALSE(selection.tap(2));
    CHECK(selection.tap(5));
    CHECK(selection.button_state(7) == Button::PRESSED);

    std::vector<CharEntry> characters_on_two_pages(9, entry);
    characters_on_two_pages.back().stats.name = "SecondPageHero";
    CharacterSelection paged(std::move(characters_on_two_pages), 9, 9, -1, {}, 0);
    CHECK(paged.tap(6));
    drawn_texts.clear();
    paged.draw(1.0f);
    CHECK(std::find(drawn_texts.begin(), drawn_texts.end(), "SecondPageHero") != drawn_texts.end());
    CHECK(std::find(drawn_texts.begin(), drawn_texts.end(), "ViewportHero") == drawn_texts.end());
    CHECK(paged.button_state(7) == Button::PRESSED);
    CHECK(paged.button_state(6) == Button::DISABLED);
}

TEST_CASE("Character selection shows no world and keeps the channel data")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    test_support::NxFile characters("Character.nx", nl::nx::character);
    test_support::NxFile strings("String.nx", nl::nx::string);
    using namespace jrc;

    ResetView reset_view;
    Constants::set_viewsize(800, 600);
    CharLook::init();
    BodyDrawinfo anchors;
    anchors.init();

    CharEntry entry{};
    entry.stats.name = "RankHero";
    entry.stats.rank = {18, 0};
    entry.stats.jobrank = {77, 0};
    CharacterSelection selection({entry}, 1, 3, -1, {35, 70}, 1);
    CHECK(selection.get_channel_loads() == std::vector<int32_t>{35, 70});
    CHECK(selection.get_channel() == 1);

    test_support::draws.clear();
    drawn_texts.clear();
    selection.draw(1.0f);
    const nl::node login = nl::nx::ui["Login.img"];
    const auto drawn = [](nl::node art) { return find_bitmap(art.get_bitmap().id()) != test_support::draws.end(); };
    CHECK_FALSE(drawn(login["Common"]["selectWorld"]));
    CHECK_FALSE(drawn(login["CharSelect"]["selectedWorld"]["icon"]["15"]));
    CHECK_FALSE(drawn(login["CharSelect"]["selectedWorld"]["name"]["15"]));
    // Plain rank stays; the "World Ranking" row and its value go.
    CHECK(std::find(drawn_texts.begin(), drawn_texts.end(), "18") != drawn_texts.end());
    CHECK(std::find(drawn_texts.begin(), drawn_texts.end(), "77") == drawn_texts.end());

    const size_t info = login["CharSelect"]["charInfo"].get_bitmap().id();
    std::vector<test_support::Draw> pieces;
    std::copy_if(test_support::draws.begin(), test_support::draws.end(), std::back_inserter(pieces),
        [info](const auto& draw) { return draw.bitmap.id() == info; });
    REQUIRE(pieces.size() == 2);
    CHECK(pieces[0].source_top == 0);
    CHECK(pieces[0].source_bottom == 123);
    CHECK(pieces[1].source_top == 145);
    CHECK(pieces[1].source_bottom == 260);
    CHECK(pieces[1].bounds.t() == pieces[0].bounds.b());

    // Back returns to the login screen.
    REQUIRE(selection.is_active());
    const auto back_bounds = selection.button_bounds(15);
    CHECK(Constants::usable_ui().contains(back_bounds.getlt()));
    returns_to_login = 0;
    CHECK(selection.tap(15));
    CHECK(returns_to_login == 1);
    CHECK_FALSE(selection.is_active());
}

TEST_CASE("Character selection switches channel only when one is free")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    ResetView reset_view;
    Constants::set_viewsize(800, 600);
    Setting<DefaultChannel>::get().save(0);
    CharacterSelection selection({}, 0, 3, -1, {10, 20}, 0);
    LoginChannels::get().clear();
    CHECK_FALSE(selection.switch_channel(1));

    World world{};
    world.wid = 0;
    world.chloads = {10, 20};
    REQUIRE(LoginChannels::get().list(world));
    // The first character list is still in flight.
    CHECK_FALSE(selection.switch_channel(1));
    LoginChannels::get().received();
    CHECK_FALSE(selection.switch_channel(2));
    CHECK(selection.switch_channel(1));
    CHECK_FALSE(selection.switch_channel(0));
    LoginChannels::get().received();
    CHECK(LoginChannels::get().get_selected() == 1);
}

TEST_CASE("Character creation recenters its naming field and controls")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    test_support::NxFile etc("Etc.nx", nl::nx::etc);
    test_support::NxFile characters("Character.nx", nl::nx::character);
    test_support::NxFile strings("String.nx", nl::nx::string);
    using namespace jrc;

    ResetView reset_view;
    Constants::set_viewsize(800, 600);
    CharLook::init();
    BodyDrawinfo anchors;
    anchors.init();

    CharacterCreation creation;
    const size_t nameboard_id = ui.root()["Login.img"]["NewChar"]["charName"].get_bitmap().id();
    test_support::draws.clear();
    creation.draw(1.0f);
    auto board = find_bitmap(nameboard_id);
    REQUIRE(board != test_support::draws.end());
    const auto original_board = board->bounds;

    CHECK(creation.location() == Point<int16_t>(0, 0));
    Constants::set_viewsize(1200, 800);
    creation.update_screen(1200, 800);
    CHECK(creation.location() == Point<int16_t>(200, 100));
    CHECK_FALSE(creation.send_cursor(true, {500, 220}).handled);
    CHECK(creation.send_cursor(true, {700, 320}).handled);
    REQUIRE(focused_textfield != nullptr);
    focused_textfield->add_string("Kitty");
    CHECK(focused_textfield->get_text() == "Kitty");
    CHECK(focused_textfield->get_bounds().getlt() == Point<int16_t>(690, 319));
    auto* namefield = focused_textfield;

    test_support::draws.clear();
    creation.draw(1.0f);
    board = find_bitmap(nameboard_id);
    REQUIRE(board != test_support::draws.end());
    CHECK(board->bounds.l() - original_board.l() == 200);
    CHECK(board->bounds.t() - original_board.t() == 100);

    const auto resized_ok = creation.button_bounds(0);
    creation.send_naming_result(false);
    auto named_ok = creation.button_bounds(0);
    CHECK(named_ok.l() - resized_ok.l() == 4);
    CHECK(named_ok.t() - resized_ok.t() == 153);
    CHECK(namefield->get_text() == "Kitty");

    creation.update_screen(1000, 700);
    CHECK(creation.location() == Point<int16_t>(100, 50));
    named_ok = creation.button_bounds(0);
    CHECK(named_ok.l() == 586);
    CHECK(named_ok.t() == 495);
    CHECK(namefield->get_text() == "Kitty");

    landscape();
    creation.update_screen(Constants::viewwidth(), Constants::viewheight());
    for (uint16_t id = 0; id < 20; ++id)
        CHECK(inside(creation.button_bounds(id)));
    CHECK(creation.tap(1));
    CHECK(creation.is_active());

    landscape(93);
    creation.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(inside(namefield->get_bounds()));
    CHECK(inside(creation.button_bounds(0)));
    CHECK(inside(creation.button_bounds(1)));
    CHECK(namefield->get_browser_input() == Textfield::BrowserInput::Text);
    creation.send_naming_result(true);
    CHECK(namefield->get_text() == "Kitty");
}

TEST_CASE("The original PIC keypad fits the touch safe area and keeps its minimum length")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    ResetView reset_view;
    landscape();

    std::string submitted;
    TestElement<UISoftkey> key([&](const std::string& digits) { submitted = digits; });
    for (uint16_t id = 0; id < 14; ++id)
        CHECK(inside(key.button_bounds(id)));
    CHECK_FALSE(key.tap(13));
    CHECK(submitted.empty());
    for (uint16_t id = 0; id < 4; ++id)
        CHECK(key.tap(id));
    const auto before = key.button_bounds(0);

    landscape(270);
    key.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(key.button_bounds(0).width() < before.width());
    CHECK(key.tap(13));
    CHECK(submitted == "0123");
}
