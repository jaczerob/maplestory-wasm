#include "support/assets.h"
#include "support/typed_login_double.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Character/Look/CharLook.h"
#include "client/Configuration.h"
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/KeyAction.h"
#include "client/IO/UITypes/UICharCreation.h"
#include "client/IO/UITypes/UICharSelect.h"
#include "client/IO/UITypes/UISoftKey.h"
#include "client/Net/LoginChannels.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace
{
    using namespace jrc;
    std::vector<float> screen_fills;
    std::vector<std::string> drawn_texts;
    // Texts laid out without MapleStory formatting codes, in which "#" starts a code.
    std::set<std::string> plain_texts;
    Textfield* focused_textfield = nullptr;
    uint64_t press_id = 1;
    int enables = 0;
    int disables = 0;
    using Calls = std::vector<std::string>;
    Calls& sent = test_support::login_commands;
    std::vector<UIElement::Type> removed;
    // The character select screen UI::get_element finds, if any.
    UIElement* charselect_element = nullptr;

    class EntryState : public UIStateNull
    {
    public:
        UIElement* get(UIElement::Type type) override
        {
            return type == UIElement::CHARSELECT ? charselect_element : nullptr;
        }
    };

    template<class Element>
    class TestElement : public Element
    {
    public:
        using Element::Element;
        auto button_bounds(uint16_t id) const { return this->buttons.at(id)->bounds(this->position); }
        Button::State button_state(uint16_t id) const { return this->buttons.at(id)->get_state(); }
        bool has_button(uint16_t id) const { return this->buttons.count(id) > 0; }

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

    using CharacterCreation = TestElement<UICharcreation>;

    struct ResetView
    {
        ~ResetView()
        {
            Constants::set_viewsize(800, 600);
            Constants::set_usable_ui(0, 0, 800, 600, false, false);
        }
    };

    // editor: a browser editor is open, so a short visible height is the on-screen keyboard.
    void landscape(double visible_height = 320, bool editor = false)
    {
        Constants::set_viewport_metrics(568, 320, 2);
        Constants::set_usable_ui(16, 0, 552, visible_height, true, false, editor);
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


    UI::UI() : state(std::make_unique<EntryState>()), cursor_press_id(1), enabled(true), quitted(false) {}
    void UI::disable() { enabled = false; ++disables; }
    void UI::enable() { enabled = true; ++enables; }
    void UI::quit() { quitted = true; }
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    void UI::focus_textfield(Textfield* textfield) { focused_textfield = textfield; }
    void UI::blur_textfield(Textfield* textfield) { if (focused_textfield == textfield) focused_textfield = nullptr; }
    void UI::remove_textfield() { focused_textfield = nullptr; }
    void UI::remove(UIElement::Type type) { removed.push_back(type); }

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
    sent.clear();
    CHECK(selection.tap(BT_BACK));
    CHECK(sent == Calls{"return"});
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
    selection.update();
    CHECK(selection.get_channel_loads() == std::vector<int32_t>{10, 800});
    CHECK(selection.get_channel() == 0);
    // No channels known yet: nothing to switch to.
    CHECK_FALSE(selection.switch_channel(1));

    REQUIRE(LoginChannels::get().list({10, 800}));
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

namespace
{
    // Body frames drawn: one per character standing or walking on the ground.
    size_t bodies_drawn()
    {
        std::set<size_t> ids;
        for (const char* stance : {"stand1", "walk1"})
            for (nl::node frame : nl::nx::character["00002000.img"][stance])
                ids.insert(frame["body"].get_bitmap().id());
        return static_cast<size_t>(std::count_if(test_support::draws.begin(), test_support::draws.end(),
            [&ids](const auto& draw) { return ids.count(draw.bitmap.id()) > 0; }));
    }

    size_t draw_bodies(const UICharSelect& selection)
    {
        test_support::draws.clear();
        drawn_texts.clear();
        selection.draw(1.0f);
        return bodies_drawn();
    }
}

TEST_CASE("Character select draws only once built, then replaces the login screen and enables input")
{
    EntryAssets assets;
    CharacterSelection selection({hero("One", 1, 5, 100000000), hero("Two", 2, 6, 104000000)}, 2, 3, -1, {0}, 0);
    removed.clear();
    enables = 0;
    // Before the first update the login screen stays on screen: nothing drawn, nothing removed.
    CHECK(draw_bodies(selection) == 0);
    CHECK(test_support::draws.empty());
    CHECK(drawn_texts.empty());
    CHECK(removed.empty());
    CHECK(enables == 0);

    // The first update builds the town and both looks before the next draw.
    selection.update();
    CHECK(draw_bodies(selection) == 2);
    CHECK(drew_text("Select Character"));
    CHECK(removed == std::vector<UIElement::Type>{UIElement::LOGIN, UIElement::CHARCREATION});
    CHECK(enables == 1);
    selection.update();
    CHECK(removed.size() == 2);
    CHECK(enables == 1);

    // A created character: character creation stays until the next update has built its look.
    selection.add_character(hero("Three", 3, 1, 100000000));
    CHECK(draw_bodies(selection) == 2);
    CHECK(removed.size() == 2);
    selection.update();
    CHECK(draw_bodies(selection) == 3);
    CHECK(removed.size() == 4);
    CHECK(removed.back() == UIElement::CHARCREATION);
    CHECK(enables == 2);
}

TEST_CASE("A channel switch updates character select in place")
{
    EntryAssets assets;
    REQUIRE(LoginChannels::get().list({10, 800}));
    LoginChannels::get().received();
    const std::vector<CharEntry> roster{hero("One", 1, 5, 100000000), hero("Two", 2, 6, 104000000),
        hero("Three", 3, 7, 200000000)};
    CharacterSelection selection(roster, 3, 3, -1, {10, 800}, 0);
    selection.update();
    selection.send_key(KeyAction::RIGHT, true, false);
    REQUIRE(selection.get_selected() == 1);
    REQUIRE(selection.switch_channel(1));
    removed.clear();

    SUBCASE("The same list keeps the looks, the selection and the screen")
    {
        selection.replace_list(roster, 3, -1, {20, 400, 0}, 1);
        CHECK(selection.get_selected() == 1);
        CHECK(selection.get_channel() == 1);
        CHECK(selection.get_channel_loads() == std::vector<int32_t>{20, 400, 0});
        CHECK_FALSE(selection.get_pending_channel());
        // Drawn before any update: the looks were kept, not rebuilt.
        CHECK(draw_bodies(selection) == 3);
        CHECK(drew_text("Two"));
        CHECK(drew_text("3"));
        CHECK(removed.empty());
    }
    SUBCASE("A changed character rebuilds from its place; the selected one is followed by id")
    {
        selection.replace_list({hero("One", 1, 5, 100000000), hero("New", 9, 1, 100000000),
            hero("Two", 2, 6, 104000000)}, 3, -1, {10, 800}, 1);
        CHECK(selection.get_selected() == 2);
        CHECK(draw_bodies(selection) == 1);
        CHECK(drew_text("Two"));
        selection.update();
        CHECK(draw_bodies(selection) == 3);
    }
    SUBCASE("A shorter list without the selected character selects the first")
    {
        selection.replace_list({hero("Three", 3, 7, 200000000)}, 3, -1, {10, 800}, 1);
        CHECK(selection.get_selected() == 0);
        CHECK(draw_bodies(selection) == 0);
        CHECK(drew_text("Three"));
        CHECK(std::count(drawn_texts.begin(), drawn_texts.end(), "Create") == 2);
        selection.update();
        CHECK(draw_bodies(selection) == 1);
    }
    SUBCASE("An empty list shows no characters and the slots the server sends")
    {
        selection.replace_list({}, 4, -1, {10, 800}, 1);
        CHECK(selection.get_selected() == 0);
        CHECK(draw_bodies(selection) == 0);
        CHECK(drew_text("No characters yet"));
        CHECK(std::count(drawn_texts.begin(), drawn_texts.end(), "Create") == 4);
        CHECK_FALSE(drew_text("Delete..."));
    }
}

TEST_CASE("A channel switch keeps the page of the selected character")
{
    EntryAssets assets;
    std::vector<CharEntry> roster;
    for (int32_t i = 1; i <= 12; ++i)
        roster.push_back(hero("Hero" + std::to_string(i), i, 1, 100000000));
    CharacterSelection selection(roster, 12, 12, -1, {0, 0}, 0);
    selection.update();
    REQUIRE(selection.get_layout().per_page < roster.size());
    for (size_t i = 0; i + 1 < roster.size(); ++i) selection.send_key(KeyAction::RIGHT, true, false);
    REQUIRE(selection.get_selected() == roster.size() - 1);
    draw_bodies(selection);
    REQUIRE(drew_text("Lv. 1 Hero12"));
    REQUIRE_FALSE(drew_text("Lv. 1 Hero1"));

    selection.replace_list(roster, 12, -1, {0, 0}, 1);
    CHECK(selection.get_selected() == roster.size() - 1);
    draw_bodies(selection);
    CHECK(drew_text("Lv. 1 Hero12"));
    CHECK_FALSE(drew_text("Lv. 1 Hero1"));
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
        on_channel.update();
        drawn_texts.clear();
        on_channel.draw(1.0f);
        CHECK(drew_text("Rank #18"));
    }
    CHECK(plain_texts.count("Rank #18") == 1);

    selection.update();
    selection.send_key(KeyAction::RIGHT, true, false);
    drawn_texts.clear();
    selection.draw(1.0f);
    CHECK(drew_text("Fresh"));
    CHECK(std::none_of(drawn_texts.begin(), drawn_texts.end(),
        [](const std::string& text) { return text.rfind("Rank", 0) == 0; }));
}

namespace
{
    using Category = CharCreateOptions::Category;
    // Button ids of UICharcreation: Create, Back, Random, Reset, the gender toggle, then two arrows per row
    // and SWATCH_STRIDE swatches per swatch row.
    constexpr uint16_t BT_CREATE = 0, BT_RANDOM = 2, BT_RESET = 3, BT_MALE = 4, BT_FEMALE = 5;
    constexpr uint16_t BT_ARROW0 = 8, BT_SWATCH0 = 24, SWATCH_STRIDE = 32;

    // The v83 explorer lists of Etc/MakeCharInfo, indexed by female.
    std::vector<int32_t> skins{0, 1, 2, 3}, hair_colors{0, 7, 3, 2};
    std::vector<int32_t> shoes{1072001, 1072005, 1072037, 1072038}, weapons{1302000, 1322005, 1312004};
    std::vector<int32_t> faces[2]{{20000, 20001, 20002}, {21000, 21001, 21002}};
    std::vector<int32_t> hairs[2]{{30000, 30020, 30030}, {31000, 31040, 31050}};
    std::vector<int32_t> tops[2]{{1040002, 1040006, 1040010}, {1041002, 1041006, 1041010, 1041011}};
    std::vector<int32_t> bottoms[2]{{1060002, 1060006}, {1061002, 1061008}};

    kitty_game_v1_CharacterCreationOptions offered(bool female)
    {
        kitty_game_v1_CharacterCreationOptions options{};
        options.gender = female;
        const auto set = [](pb_size_t& count, int32_t*& ids, std::vector<int32_t>& list) {
            count = static_cast<pb_size_t>(list.size());
            ids = list.data();
        };
        set(options.skin_colors_count, options.skin_colors, skins);
        set(options.hair_colors_count, options.hair_colors, hair_colors);
        set(options.face_ids_count, options.face_ids, faces[female]);
        set(options.hair_ids_count, options.hair_ids, hairs[female]);
        set(options.top_item_ids_count, options.top_item_ids, tops[female]);
        set(options.bottom_item_ids_count, options.bottom_item_ids, bottoms[female]);
        set(options.shoes_item_ids_count, options.shoes_item_ids, shoes);
        set(options.weapon_item_ids_count, options.weapon_item_ids, weapons);
        return options;
    }

    // The login server offers both genders' creation options.
    struct CreationAssets : EntryAssets
    {
        kitty_game_v1_CharacterCreationOptions male = offered(false), female = offered(true);
        CreationAssets() { test_support::login_creation_options[0] = &male, test_support::login_creation_options[1] = &female; }
    };

    size_t option_count(const CharacterCreation& creation, size_t row)
    {
        return creation.get_options().options(static_cast<Category>(row)).size();
    }
}

TEST_CASE("Character creation previews the look on the town's ground and changes it from the card")
{
    CreationAssets assets;
    CharacterCreation creation;
    creation.update();
    const auto& options = creation.get_options();
    for (size_t row = 0; row < CharCreateOptions::COUNT; ++row)
    {
        CAPTURE(row);
        REQUIRE(option_count(creation, row) > 0);
        CHECK(options.selected(static_cast<Category>(row)) == 0);
    }
    CHECK_FALSE(options.is_female());

    // The preview stands on the ground at 70 % of the screen, left of the card.
    const auto& layout = creation.get_layout();
    const auto screen = Constants::screen_ui();
    CHECK(std::abs(layout.ground - (screen.t() + 0.7 * screen.height())) <= 1);
    CHECK(layout.preview_x < layout.card.l());
    CHECK(layout.male.t() > layout.ground);
    CHECK(layout.name.t() > layout.male.b());

    // Item names come from String.nx.
    drawn_texts.clear();
    creation.draw(1.0f);
    CHECK(drew_text("Appearance"));
    CHECK(drew_text("Create character"));
    for (auto category : {Category::TOP, Category::BOTTOM, Category::SHOES, Category::WEAPON})
    {
        const std::string& name = ItemData::get(options.id(category)).get_name();
        CAPTURE(name);
        CHECK_FALSE(name.empty());
        CHECK(drew_text(name));
    }

    for (bool female : {false, true})
    {
        CAPTURE(female);
        CHECK(creation.tap(female ? BT_FEMALE : BT_MALE));
        CHECK(options.is_female() == female);
        CHECK(options.id(Category::FACE) / 1000 == (female ? 21 : 20));
        // Every carousel wraps at both ends.
        for (size_t row = CharCreateLayout::SWATCH_ROWS; row < CharCreateLayout::ROWS; ++row)
        {
            CAPTURE(row);
            const auto category = static_cast<Category>(row);
            const size_t count = option_count(creation, row);
            CHECK(creation.tap(BT_RESET));
            CHECK(creation.tap(BT_ARROW0 + 2 * row));
            CHECK(options.selected(category) == count - 1);
            CHECK(creation.tap(BT_ARROW0 + 2 * row + 1));
            CHECK(options.selected(category) == 0);
            for (size_t i = 0; i < count; ++i) CHECK(creation.tap(BT_ARROW0 + 2 * row + 1));
            CHECK(options.selected(category) == 0);
        }
        // Swatches pick their option; there is none past the last.
        for (size_t row = 0; row < CharCreateLayout::SWATCH_ROWS; ++row)
        {
            CAPTURE(row);
            const size_t last = option_count(creation, row) - 1;
            CHECK(creation.tap(BT_SWATCH0 + row * SWATCH_STRIDE + last));
            CHECK(options.selected(static_cast<Category>(row)) == last);
            CHECK_FALSE(creation.has_button(BT_SWATCH0 + row * SWATCH_STRIDE + last + 1));
        }
    }

    // Random stays within each list; Reset returns to the first options.
    for (int roll = 0; roll < 40; ++roll)
    {
        CHECK(creation.tap(BT_RANDOM));
        for (size_t row = 0; row < CharCreateLayout::ROWS; ++row)
            CHECK(options.selected(static_cast<Category>(row)) < option_count(creation, row));
    }
    CHECK(creation.tap(BT_RESET));
    for (size_t row = 0; row < CharCreateLayout::ROWS; ++row)
        CHECK(options.selected(static_cast<Category>(row)) == 0);
    CHECK(options.is_female());

    // Up and Down pick a row, clamped; Left and Right change it.
    for (int i = 0; i < 20; ++i) creation.send_key(KeyAction::UP, true, false);
    CHECK(creation.get_focus_row() == 0);
    for (int i = 0; i < 3; ++i) creation.send_key(KeyAction::DOWN, true, false);
    CHECK(creation.get_focus_row() == 3);
    creation.send_key(KeyAction::LEFT, true, false);
    CHECK(options.selected(Category::HAIR) == option_count(creation, Category::HAIR) - 1);
    creation.send_key(KeyAction::RIGHT, true, false);
    CHECK(options.selected(Category::HAIR) == 0);
    creation.send_key(KeyAction::RIGHT, false, false);
    CHECK(options.selected(Category::HAIR) == 0);
    for (int i = 0; i < 20; ++i) creation.send_key(KeyAction::DOWN, true, false);
    CHECK(creation.get_focus_row() == CharCreateLayout::ROWS - 1);
    for (int i = 0; i < 20; ++i) creation.send_key(KeyAction::UP, true, false);
    creation.send_key(KeyAction::RIGHT, true, false);
    CHECK(options.selected(Category::SKIN) == 1);
}

TEST_CASE("Character creation checks the name inline, then creates, and goes back on Escape")
{
    CreationAssets assets;
    CharacterSelection selection({hero("Kitty", 7, 10, 100000000)}, 1, 3, 2, {0}, 0);
    charselect_element = &selection;
    CharacterCreation creation;
    creation.update();
    REQUIRE(focused_textfield != nullptr);
    Textfield& field = *focused_textfield;
    CHECK(field.get_limit() == CharCreateOptions::MAX_NAME_LENGTH);
    CHECK(field.get_browser_input() == Textfield::BrowserInput::Text);
    sent.clear();
    disables = 0;

    // Rejected locally: nothing is sent.
    const std::pair<const char*, const char*> invalid[] = {
        {"", "Enter a name."}, {"abc", "Names need at least 4 characters."},
        {"abcdefghijklm", "Names can have at most 12 characters."}, {"ab d", "Use only letters and numbers."},
        {"abc!", "Use only letters and numbers."}};
    for (const auto& entry : invalid)
    {
        CAPTURE(entry.first);
        field.change_text(entry.first);
        creation.send_key(KeyAction::RETURN, true, false);
        CHECK(creation.get_error() == entry.second);
    }
    CHECK(sent.empty());
    drawn_texts.clear();
    creation.draw(1.0f);
    CHECK(drew_text("Use only letters and numbers."));

    // A taken name shows inline and allows another try.
    field.change_text("Kitty");
    CHECK(creation.tap(BT_CREATE));
    CHECK(sent == Calls{"check Kitty"});
    CHECK(disables == 1);
    CHECK(creation.get_error().empty());
    creation.send_naming_result(true);
    CHECK(creation.get_error() == "That name is already taken.");
    CHECK(sent.size() == 1);

    // A free name goes on to creation once; a stray answer and a second press change nothing.
    field.change_text("Kitty2");
    creation.send_key(KeyAction::RETURN, true, false);
    CHECK(sent.size() == 2);
    creation.send_naming_result(false);
    CHECK(sent == Calls{"check Kitty", "check Kitty2", "create Kitty2"});
    creation.send_naming_result(false);
    creation.send_key(KeyAction::RETURN, true, false);
    CHECK(sent.size() == 3);
    CHECK(creation.get_error().empty());

    // The server refuses: the error shows inline once.
    CHECK(creation.creation_refused());
    CHECK(creation.get_error() == "The server could not create this character.");
    CHECK_FALSE(creation.creation_refused());
    creation.send_naming_result(false);
    CHECK(sent.size() == 3);

    // Every slot used: nothing is sent.
    selection.add_character(hero("Two", 8, 1, 100000000));
    selection.add_character(hero("Three", 9, 1, 100000000));
    REQUIRE_FALSE(selection.has_free_slot());
    creation.send_key(KeyAction::RETURN, true, false);
    CHECK(creation.get_error() == "All character slots are full.");
    CHECK(sent.size() == 3);

    selection.deactivate();
    creation.send_key(0, true, true);
    CHECK_FALSE(creation.is_active());
    CHECK(selection.is_active());
    charselect_element = nullptr;
}

TEST_CASE("Character creation fits a phone's safe area and docks the name and Create above the keyboard")
{
    CreationAssets assets;
    landscape();
    CharacterCreation creation;
    creation.update();
    const auto resting = creation.get_layout();
    for (const auto& rect : {resting.card, resting.create, resting.name, resting.error, resting.male, resting.female})
        CHECK(inside(rect));
    for (uint16_t id : {BT_CREATE, BT_RANDOM, BT_RESET, BT_MALE, BT_FEMALE})
        CHECK(inside(creation.button_bounds(id)));
    CHECK(resting.card.b() < resting.create.t());
    CHECK(resting.name.r() < resting.card.l());
    CHECK_FALSE(creation.get_keyboard().shown());
    REQUIRE(focused_textfield != nullptr);
    Textfield& field = *focused_textfield;
    CHECK(field.get_bounds() == resting.name);
    CHECK(creation.button_bounds(BT_CREATE) == resting.create);

    // The keyboard leaves 128 CSS px: the screen stays and the name field and Create dock above it.
    landscape(128, true);
    creation.update_screen(Constants::viewwidth(), Constants::viewheight());
    const KeyboardBar bar = creation.get_keyboard();
    REQUIRE(bar.shown());
    CHECK(creation.get_layout().card == resting.card);
    CHECK(creation.get_layout().rows == resting.rows);
    CHECK(creation.get_layout().name == resting.name);
    CHECK(field.get_bounds() == bar.field);
    CHECK(creation.button_bounds(BT_CREATE) == bar.button);
    CHECK(inside(bar.field));
    CHECK(inside(bar.button));
    CHECK(creation.has_button(BT_ARROW0 + 2 * (CharCreateLayout::ROWS - 1)));
    creation.draw(1.0f);

    // The dimmed screen takes no presses.
    const uint16_t arrow = BT_ARROW0 + 2 * Category::FACE + 1;
    REQUIRE_FALSE(creation.button_bounds(arrow).overlaps(bar.button));
    CHECK(creation.tap(arrow));
    CHECK(creation.get_options().selected(Category::FACE) == 0);

    // Enter still checks the name; the error shows in the bar above the field.
    field.change_text("");
    creation.send_key(KeyAction::RETURN, true, false);
    CHECK(creation.get_error() == "Enter a name.");
    const auto& shown = creation.get_keyboard();
    CHECK_FALSE(shown.error.empty());
    CHECK(shown.error.b() < shown.field.t());
    CHECK(inside(shown.error));
    CHECK(shown.field == bar.field);

    // Closing the keyboard restores the screen unchanged.
    landscape();
    creation.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK_FALSE(creation.get_keyboard().shown());
    CHECK(field.get_bounds() == resting.name);
    CHECK(creation.button_bounds(BT_CREATE) == resting.create);
    CHECK(creation.get_layout().card == resting.card);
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
