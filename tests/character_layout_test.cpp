#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Character/Look/CharLook.h"
#include "client/Configuration.h"
#include "client/Constants.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/KeyAction.h"
#include "client/IO/UITypes/UICharCreation.h"
#include "client/IO/UITypes/UICharSelect.h"
#include "client/IO/UITypes/UISoftKey.h"
#include "client/Net/LoginChannels.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <set>

namespace
{
    using namespace jrc;
    std::vector<float> screen_fills;
    std::vector<std::string> drawn_texts;
    // Texts laid out without MapleStory formatting codes, in which "#" starts a code.
    std::set<std::string> plain_texts;
    Textfield* focused_textfield = nullptr;
    uint64_t press_id = 1;
    int returns_to_login = 0;
    int enables = 0;
    int disables = 0;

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
    Text::Layout GraphicsGL::createlayout(const std::string& text, Text::Font, Text::Alignment, int16_t, bool formatted)
    {
        if (!formatted) plain_texts.insert(text);
        return {};
    }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string& text, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) { drawn_texts.push_back(text); }

    void OutPacket::dispatch() {}
    void return_to_login() { ++returns_to_login; }

    UI::UI() : cursor_press_id(1), enabled(true), quitted(false) {}
    void UI::disable() { enabled = false; ++disables; }
    void UI::enable() { enabled = true; ++enables; }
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

namespace
{
    // Button ids of UICharSelect: Start, Back, Delete..., then the channel chips and the slots.
    constexpr uint16_t BT_START = 0, BT_BACK = 1, BT_DELETE = 2, BT_CHANNEL0 = 8, BT_SLOT0 = 72;

    CharEntry hero(const std::string& name, int32_t cid, uint16_t level, int32_t mapid)
    {
        CharEntry entry{};
        entry.stats.name = name;
        entry.stats.stats[Maplestat::LEVEL] = level;
        entry.stats.mapid = mapid;
        entry.stats.rank = {18, 0};
        entry.stats.jobrank = {77, 0};
        entry.look.skin = 0;
        entry.look.faceid = 20000;
        entry.look.hairid = 30000;
        entry.cid = cid;
        return entry;
    }

    bool drew_text(const std::string& text)
    {
        return std::find(drawn_texts.begin(), drawn_texts.end(), text) != drawn_texts.end();
    }

    struct EntryAssets
    {
        test_support::NxFile ui{"UI.nx", nl::nx::ui};
        test_support::NxFile map{"Map.nx", nl::nx::map};
        test_support::NxFile characters{"Character.nx", nl::nx::character};
        test_support::NxFile strings{"String.nx", nl::nx::string};
        ResetView reset_view;
        BodyDrawinfo anchors;

        EntryAssets()
        {
            // 1280 x 720 CSS px: 800 x 450 UI px, 1.25 UI px per unit.
            Constants::set_viewsize(800, 450);
            CharLook::init();
            anchors.init();
            Setting<DefaultCharacter>::get().save(0);
            LoginChannels::get().clear();
            test_support::transform = {};
        }
    };
}

TEST_CASE("Character select stands characters on the town's ground with tags, beam and ghosts")
{
    EntryAssets assets;
    CharacterSelection selection({hero("ViewportHero", 7, 10, 100000000)}, 1, 3, -1, {35, 70}, 0);
    selection.update();

    test_support::draws.clear();
    drawn_texts.clear();
    selection.draw(1.0f);
    const auto& layout = selection.get_layout();
    const int16_t ground = layout.ground;
    CHECK(std::abs(ground - (-10 + 0.7 * 450)) <= 1);
    CHECK(test_support::transform.scale == 1.0f);

    // The selected character walks in place with its feet on the ground line, at 0.9 u per pixel.
    const auto body = find_bitmap(nl::nx::character["00002000.img"]["walk1"]["0"]["body"].get_bitmap().id());
    REQUIRE(body != test_support::draws.end());
    CHECK(std::abs(body->bounds.b() - ground) <= 6);
    CHECK(std::abs((body->bounds.l() + body->bounds.r()) / 2 - layout.slots[0]) <= 12);
    // The light beam stands behind it, 110 u tall, on the ground.
    const auto beam = find_bitmap(nl::nx::ui["Login.img"]["CharSelect"]["effect"]["1"]["0"].get_bitmap().id());
    REQUIRE(beam != test_support::draws.end());
    CHECK(beam < body);
    CHECK(std::abs(beam->bounds.b() - ground) <= 2);
    CHECK(std::abs(beam->bounds.height() - 110 * 1.25) <= 3);

    CHECK(drew_text("Select Character"));
    CHECK(drew_text("Lv. 10 ViewportHero"));
    CHECK(std::count(drawn_texts.begin(), drawn_texts.end(), "Create") == 2);
    CHECK(drew_text("Lv. 10"));
    CHECK(drew_text("ViewportHero"));
    CHECK(drew_text("Rank #18"));
    CHECK(plain_texts.count("Rank #18") == 1);
    CHECK(drew_text("CHANNEL"));
    CHECK(drew_text("1"));
    CHECK(drew_text("2"));
    CHECK(drew_text("Start"));
    CHECK(drew_text("Delete..."));
    // No world rank, world badge, or the old wooden screen.
    CHECK_FALSE(drew_text("77"));
    CHECK_FALSE(drew_text("Channel unavailable"));
    const nl::node login = nl::nx::ui["Login.img"];
    for (nl::node art : {login["CharSelect"]["charInfo"], login["CharSelect"]["buyCharacter"]["0"],
        login["Common"]["frame"], login["CharSelect"]["selectedWorld"]["icon"]["15"]})
        CHECK(find_bitmap(art.get_bitmap().id()) == test_support::draws.end());

    // The town fills the screen from the transformed scene.
    CHECK(std::count_if(test_support::draws.begin(), test_support::draws.end(),
        [ground](const auto& draw) { return draw.bounds.b() > ground + 20; }) > 0);
}

TEST_CASE("Character select keys, double-click, taps and back")
{
    EntryAssets assets;
    std::vector<CharEntry> roster{hero("One", 1, 5, 100000000), hero("Two", 2, 6, 104000000),
        hero("Three", 3, 7, 200000000)};
    CharacterSelection selection(roster, 3, 3, 2, {0}, 0);
    selection.update();
    CHECK(selection.get_selected() == 0);

    selection.send_key(KeyAction::RIGHT, true, false);
    CHECK(selection.get_selected() == 1);
    for (int i = 0; i < 5; ++i) selection.send_key(KeyAction::RIGHT, true, false);
    CHECK(selection.get_selected() == 2);
    selection.send_key(KeyAction::LEFT, false, false);
    CHECK(selection.get_selected() == 2);
    selection.send_key(KeyAction::LEFT, true, false);
    selection.send_key(KeyAction::LEFT, true, false);
    selection.send_key(KeyAction::LEFT, true, false);
    CHECK(selection.get_selected() == 0);

    CHECK(selection.tap(BT_SLOT0 + 1));
    CHECK(selection.get_selected() == 1);
    drawn_texts.clear();
    selection.draw(1.0f);
    CHECK(drew_text("Two"));

    // Enter starts the selected character and remembers it.
    enables = disables = 0;
    selection.send_key(KeyAction::RETURN, true, false);
    CHECK(disables == 1);
    CHECK(Setting<DefaultCharacter>::get().load() == 1);

    // A double-click on another character selects and starts it; one between slots does nothing.
    const auto third = selection.button_bounds(BT_SLOT0 + 2);
    selection.doubleclick({static_cast<int16_t>((third.l() + third.r()) / 2), static_cast<int16_t>(third.t() + 4)});
    CHECK(selection.get_selected() == 2);
    CHECK(disables == 2);
    selection.doubleclick({5, 5});
    CHECK(disables == 2);

    // Delete... and Start sit inside the screen; Back returns to the login screen.
    CHECK(inside(selection.button_bounds(BT_START)));
    CHECK(inside(selection.button_bounds(BT_DELETE)));
    returns_to_login = 0;
    CHECK(selection.tap(BT_BACK));
    CHECK(returns_to_login == 1);
    CHECK_FALSE(selection.is_active());
}

TEST_CASE("Character select keeps the selection through additions and deletions")
{
    EntryAssets assets;
    CharacterSelection selection({hero("One", 1, 5, 100000000), hero("Two", 2, 6, 104000000)}, 2, 3, -1, {0}, 0);
    selection.update();
    selection.send_key(KeyAction::RIGHT, true, false);
    CHECK(selection.get_selected() == 1);

    selection.remove_char(1);
    CHECK(selection.get_selected() == 0);
    drawn_texts.clear();
    selection.draw(1.0f);
    CHECK(drew_text("Two"));
    CHECK(std::count(drawn_texts.begin(), drawn_texts.end(), "Create") == 2);

    selection.remove_char(99);
    CHECK(selection.get_selected() == 0);
    selection.add_character(hero("Three", 3, 1, 10000));
    CHECK(selection.get_selected() == 1);

    selection.remove_char(2);
    selection.remove_char(3);
    CHECK(selection.get_selected() == 0);
    drawn_texts.clear();
    selection.draw(1.0f);
    CHECK(drew_text("No characters yet"));
    CHECK(std::count(drawn_texts.begin(), drawn_texts.end(), "Create") == 3);
    CHECK_FALSE(drew_text("Delete..."));
    // Nothing to start or delete.
    disables = 0;
    selection.send_key(KeyAction::RETURN, true, false);
    CHECK(disables == 0);
    CHECK_FALSE(selection.tap(BT_DELETE));
}

TEST_CASE("Character select switches channel, shows it pending and recovers from a refusal")
{
    EntryAssets assets;
    CharacterSelection selection({hero("One", 1, 5, 100000000)}, 1, 3, -1, {10, 800}, 0);
    CHECK(selection.get_channel_loads() == std::vector<int32_t>{10, 800});
    CHECK(selection.get_channel() == 0);
    // No channels known yet: nothing to switch to.
    CHECK_FALSE(selection.switch_channel(1));

    World world{};
    world.wid = 0;
    world.chloads = {10, 800};
    REQUIRE(LoginChannels::get().list(world));
    LoginChannels::get().received();

    // The current channel and channels out of range send nothing.
    selection.tap(BT_CHANNEL0);
    CHECK_FALSE(selection.get_pending_channel());
    CHECK_FALSE(selection.switch_channel(2));

    enables = disables = 0;
    CHECK(selection.tap(BT_CHANNEL0 + 1));
    REQUIRE(selection.get_pending_channel());
    CHECK(*selection.get_pending_channel() == 1);
    CHECK(disables == 1);
    // While in flight, another chip waits.
    CHECK_FALSE(selection.switch_channel(0));

    // The server refuses: the handler frees the request and the screen re-enables with a note.
    REQUIRE(LoginChannels::get().rejected());
    selection.channel_rejected();
    CHECK_FALSE(selection.get_pending_channel());
    CHECK(enables == 1);
    drawn_texts.clear();
    selection.draw(1.0f);
    CHECK(drew_text("Channel unavailable"));
    CHECK(selection.get_channel() == 0);

    // Trying again works and clears the note.
    CHECK(selection.switch_channel(1));
    drawn_texts.clear();
    selection.draw(1.0f);
    CHECK_FALSE(drew_text("Channel unavailable"));
}

TEST_CASE("Character select fits phones and pins the card inside the safe area")
{
    EntryAssets assets;
    landscape();
    CharacterSelection selection({hero("One", 1, 5, 100000000)}, 1, 3, -1, {10, 20}, 0);
    selection.update_screen(Constants::viewwidth(), Constants::viewheight());
    const auto& layout = selection.get_layout();
    CHECK(inside(selection.button_bounds(BT_START)));
    CHECK(inside(selection.button_bounds(BT_BACK)));
    CHECK(inside(selection.button_bounds(BT_CHANNEL0 + 1)));
    CHECK(layout.card.r() < Constants::usable_ui().r());
    REQUIRE(layout.slots.size() == 3);
    CHECK(layout.slots.back() < layout.card.l());
}

TEST_CASE("Character select shows the overall rank as Rank #N and hides an unknown rank")
{
    EntryAssets assets;
    CharEntry unranked = hero("Fresh", 2, 1, 10000);
    unranked.stats.rank = {0, 0};
    CharacterSelection selection({hero("Ranked", 1, 30, 100000000), unranked}, 2, 3, -1, {0, 0}, 0);
    // The rank reads the same on every channel: the overall rank, laid out without format codes.
    for (uint8_t channel : {0, 1})
    {
        CharacterSelection on_channel({hero("Ranked", 1, 30, 100000000)}, 1, 3, -1, {0, 0}, channel);
        drawn_texts.clear();
        on_channel.draw(1.0f);
        CHECK(drew_text("Rank #18"));
    }
    CHECK(plain_texts.count("Rank #18") == 1);

    selection.send_key(KeyAction::RIGHT, true, false);
    drawn_texts.clear();
    selection.draw(1.0f);
    CHECK(drew_text("Fresh"));
    CHECK(std::none_of(drawn_texts.begin(), drawn_texts.end(),
        [](const std::string& text) { return text.rfind("Rank", 0) == 0; }));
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
