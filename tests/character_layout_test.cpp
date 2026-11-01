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
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>

namespace
{
    using namespace jrc;
    std::vector<float> screen_fills;
    Textfield* focused_textfield = nullptr;

    class CharacterSelection : public UICharSelect
    {
    public:
        using UICharSelect::UICharSelect;
        Point<int16_t> location() const { return position; }
    };

    class CharacterCreation : public UICharcreation
    {
    public:
        Point<int16_t> location() const { return position; }
        Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
    };

    struct ResetView
    {
        ~ResetView() { Constants::set_viewsize(800, 600); }
    };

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
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}

    void OutPacket::dispatch() {}

    UI::UI() : cursor_press_id(1), enabled(true), quitted(false) {}
    void UI::disable() { enabled = false; }
    void UI::enable() { enabled = true; }
    void UI::quit() { quitted = true; }
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id; }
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
    CharacterSelection selection({entry}, 1, 9, 0, -1);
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
}
