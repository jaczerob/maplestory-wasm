#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "support/char_info_data_stub.h"
#include "support/hud_doubles.h"

// Tests arm the field, read its pending commands directly and swap the UI state.
#define private public
#include "client/Net/TypedField.h"
#include "client/IO/UI.h"
#undef private
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/IO/UITypes/UICharInfo.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/Guild.h"
#include "client/Net/Party.h"
#include "client/Net/PlayerInfo.h"
#include "client/Net/Trade.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;
using player_info::Profile;

namespace
{
    constexpr int32_t OWNER = 7, TARGET = 8;

    std::vector<ClientEnvelope> commands;
    uint64_t next_sequence = 0;
    bool send_ok = true;
    std::map<int32_t, std::string> item_names;
    std::vector<std::pair<Text::Color, std::string>> statuses;

    // Keeps the elements it is given so the window opens for real.
    class TestState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };
}

namespace jrc::game
{
    TypedField& TypedField::get()
    {
        static TypedField field;
        return field;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        commands.push_back(cmd);
        return send_ok ? ++next_sequence : 0;
    }
}

namespace jrc
{
    void party::invite(const std::string&) {}
    uint64_t guild::invite(const std::string&) { return 0; }
    uint64_t trade::invite(const std::string&) { return 0; }
    void messaging::compose_chat(const std::string&) {}
    void messaging::show_status(Text::Color color, const std::string& message) { statuses.emplace_back(color, message); }
    void UIStatusbar::send_chatline(const std::string&, UIChatbar::LineType) {}
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return item_names[itemid]; }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
}

namespace
{
    using Rect = Rectangle<int16_t>;

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    struct View { double width, height; bool touch; };
    constexpr View VIEWS[] = {{640, 360, false}, {1280, 720, false}, {568, 320, true}, {844, 390, true}};

    Point<int16_t> center(const Rect& rect) { return {rect.get_horizontal().center(), rect.get_vertical().center()}; }

    bool inside(const Rect& outer, const Rect& rect)
    {
        return !rect.empty() && rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() &&
            rect.b() <= outer.b();
    }

    // Half-open: rectangles sharing only an edge do not intersect.
    bool intersect(const Rect& a, const Rect& b)
    {
        return a.l() < b.r() && b.l() < a.r() && a.t() < b.b() && b.t() < a.b();
    }

    bool disjoint(const std::vector<Rect>& rects)
    {
        for (size_t i = 0; i < rects.size(); ++i)
            for (size_t j = 0; j < i; ++j)
                if (intersect(rects[i], rects[j])) return false;
        return true;
    }

    class Probe : public UICharInfo
    {
    public:
        using UICharInfo::UICharInfo;
        using UICharInfo::card_lines;
        using UICharInfo::lines;
        using UICharInfo::slots;
        using UICharInfo::status;
        using UICharInfo::fame_pending;
        using UICharInfo::selected_slot;
        using UICharInfo::character_card;
        using UICharInfo::preview_area;
        using UICharInfo::detail_pane;
        using UICharInfo::status_line;
        using UICharInfo::slot_rects;
        using UICharInfo::row_rects;
        using UICharInfo::content;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;

        Rect area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }

        void press(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void tap(uint16_t id) { press(center(area(id))); }

        std::vector<std::string> drawn() const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return test_support::drawn_text;
        }
        bool drew(const std::string& text) const
        {
            const auto texts = drawn();
            return std::find(texts.begin(), texts.end(), text) != texts.end();
        }
    };

    // The F18.2 character_info_found fixture as a profile.
    Profile full()
    {
        Profile info;
        info.character_id = TARGET;
        info.name = "Friend";
        info.level = 30;
        info.job_id = 110;
        info.fame = 3;
        info.guild = "Maplers";
        info.alliance = "Victoria";
        info.pets = {{5000000, "Kitty", 5, 120, 90}};
        info.mount = Profile::Mount{1902000, 2, 40, 10};
        info.wish_list_available = true;
        info.wish_list = {10000001, 10000002};
        info.book = Profile::Book{2, 11, 0, 11, 2380000, 100100u};
        info.medal = 1142000;
        info.medal_quests = {29001, 29003};
        info.equips = {{1040000, 5, false}, {1702000, 11, true}, {1302000, 11, false}};
        return info;
    }

    // Only the identity a CharacterInfo always carries.
    Profile bare()
    {
        Profile info;
        info.character_id = TARGET;
        info.name = "Friend";
        info.level = 1;
        return info;
    }

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            commands.clear();
            statuses.clear();
            next_sequence = 0;
            send_ok = true;
            item_names = {{1040000, "White Undershirt"}, {1702000, "Lollipop"}, {1302000, "Sword"},
                {5000000, "Brown Kitty"}, {1902000, "Hog"}, {2380000, "Snail Card"}, {1142000, "Beginner Medal"},
                {5000001, "Black Pig"}};
            test_support::reset_char_info_data();
            test_support::wish_items = {{10000001, 5000001}};
            test_support::mob_names = {{100100, "Snail"}};
            test_support::quest_names = {{29001, "Beginner Adventurer"}};
            auto& field = TypedField::get();
            field = TypedField{};
            field.active_ = true;
            field.owner_ = OWNER;
            viewport(640, 360);
        }
        ~Fixture() { viewport(800, 600); }
    };

    using Lines = std::vector<std::string>;
}

TEST_CASE("A CharacterInfo copies into a profile with every field, absent mount and book, and null strings")
{
    char name[] = "Friend", guild[] = "Maplers", alliance[] = "Victoria", pet_name[] = "Kitty";
    kitty_game_v1_CharacterInfoPet pets[] = {{0, 5000000, pet_name, 5, -3, 90}, {2, 5000004, nullptr, 1, 0, 0}};
    uint32_t wishes[] = {10000001, 10000002}, quests[] = {29001, 29003};
    kitty_game_v1_CharacterInfoItem items[] = {{1040000, 5, false}, {1702000, 11, true}};

    kitty_game_v1_CharacterInfo info{};
    info.character_id = TARGET;
    info.name = name;
    info.level = 30;
    info.job_id = 110;
    info.fame = -4;
    info.guild_name = guild;
    info.alliance_name = alliance;
    info.pets_count = 2;
    info.pets = pets;
    info.has_mount = true;
    info.mount = {1902000, 2, 40, 10};
    info.wish_list_available = true;
    info.wish_list_sns_count = 2;
    info.wish_list_sns = wishes;
    info.has_monster_book = true;
    info.monster_book = {2, 11, 1, 12, 2380000, 100100, true};
    info.medal_item_id = 1142000;
    info.medal_quest_ids_count = 2;
    info.medal_quest_ids = quests;
    info.equipped_items_count = 2;
    info.equipped_items = items;

    auto profile = player_info::profile(info);
    CHECK(profile.character_id == TARGET);
    CHECK(profile.name == "Friend");
    CHECK(profile.level == 30);
    CHECK(profile.job_id == 110);
    CHECK(profile.fame == -4);
    CHECK(profile.guild == "Maplers");
    CHECK(profile.alliance == "Victoria");
    REQUIRE(profile.pets.size() == 2);
    CHECK(profile.pets[0].item_id == 5000000);
    CHECK(profile.pets[0].name == "Kitty");
    CHECK(profile.pets[0].level == 5);
    CHECK(profile.pets[0].tameness == -3);
    CHECK(profile.pets[0].fullness == 90);
    CHECK(profile.pets[1].name.empty());
    REQUIRE(profile.mount);
    CHECK(profile.mount->item_id == 1902000);
    CHECK(profile.mount->level == 2);
    CHECK(profile.mount->exp == 40);
    CHECK(profile.mount->tiredness == 10);
    CHECK(profile.wish_list_available);
    CHECK(profile.wish_list == std::vector<uint32_t>{10000001, 10000002});
    REQUIRE(profile.book);
    CHECK(profile.book->level == 2);
    CHECK(profile.book->normal == 11);
    CHECK(profile.book->special == 1);
    CHECK(profile.book->total == 12);
    CHECK(profile.book->cover_card == 2380000);
    CHECK(profile.book->cover_mob == std::optional<uint32_t>(100100));
    CHECK(profile.medal == 1142000);
    CHECK(profile.medal_quests == std::vector<uint32_t>{29001, 29003});
    REQUIRE(profile.equips.size() == 2);
    CHECK(profile.equips[0].item_id == 1040000);
    CHECK(profile.equips[0].slot == 5);
    CHECK_FALSE(profile.equips[0].cash);
    CHECK(profile.equips[1].cash);

    // The copy owns its data: the decoded buffers can go.
    name[0] = 'X';
    pet_name[0] = 'X';
    wishes[0] = 0;
    CHECK(profile.name == "Friend");
    CHECK(profile.pets[0].name == "Kitty");
    CHECK(profile.wish_list[0] == 10000001);

    info.monster_book.cover_mob_id_available = false;
    CHECK_FALSE(player_info::profile(info).book->cover_mob);

    kitty_game_v1_CharacterInfo empty{};
    empty.character_id = TARGET;
    profile = player_info::profile(empty);
    CHECK(profile.name.empty());
    CHECK(profile.guild.empty());
    CHECK(profile.alliance.empty());
    CHECK(profile.pets.empty());
    CHECK_FALSE(profile.mount);
    CHECK_FALSE(profile.wish_list_available);
    CHECK(profile.wish_list.empty());
    CHECK_FALSE(profile.book);
    CHECK(profile.medal == 0);
    CHECK(profile.medal_quests.empty());
    CHECK(profile.equips.empty());
}

TEST_CASE("The title names the character, the card shows level and job, guild, alliance and fame, leaving out empty ones")
{
    Fixture fixture;
    Probe window(full(), false);
    CHECK(window.target() == TARGET);
    CHECK(window.card_lines() == Lines{"Lv. 30 Fighter", "Guild Maplers", "Alliance Victoria", "Fame 3"});
    for (const auto& text : window.card_lines()) CHECK(window.drew(text));
    CHECK(window.drew("Friend"));

    auto info = bare();
    info.alliance = "Victoria";
    info.fame = -2;
    CHECK(Probe(info, false).card_lines() == Lines{"Lv. 1 Beginner", "Alliance Victoria", "Fame -2"});
    info.alliance.clear();
    info.guild = "Maplers";
    CHECK(Probe(info, false).card_lines() == Lines{"Lv. 1 Beginner", "Guild Maplers", "Fame -2"});

    // An unknown job leaves just the level; a nameless profile is titled Character.
    info = bare();
    info.job_id = 12345;
    info.name.clear();
    Probe unnamed(info, false);
    CHECK(unnamed.card_lines() == Lines{"Lv. 1", "Fame 0"});
    CHECK(unnamed.drew("Character"));
}

TEST_CASE("Others get enabled - and + fame buttons around the fame, the owner's own window has none")
{
    Fixture fixture;
    Probe other(full(), false);
    for (const auto id : {UICharInfo::BT_FAME_UP, UICharInfo::BT_FAME_DOWN})
    {
        CHECK(other.shown(id));
        CHECK(other.enabled(id));
    }
    CHECK(other.area(UICharInfo::BT_FAME_DOWN).r() < other.area(UICharInfo::BT_FAME_UP).l());

    auto info = full();
    info.character_id = OWNER;
    Probe self(info, true);
    for (const auto id : {UICharInfo::BT_FAME_UP, UICharInfo::BT_FAME_DOWN})
    {
        CHECK_FALSE(self.shown(id));
        self.tap(id);
    }
    CHECK(self.drew("Fame 3"));
    CHECK(commands.empty());
    CHECK(self.status().empty());
}

TEST_CASE("Fame sends GiveFame once, disables both buttons, and an accepted result shows the new fame")
{
    Fixture fixture;
    for (const bool raise : {true, false})
    {
        CAPTURE(raise);
        commands.clear();
        TypedField::get().fame_ = 0;
        Probe window(full(), false);
        window.tap(raise ? UICharInfo::BT_FAME_UP : UICharInfo::BT_FAME_DOWN);
        REQUIRE(commands.size() == 1);
        CHECK(commands[0].which_body == kitty_game_v1_ClientEnvelope_give_fame_tag);
        CHECK(commands[0].body.give_fame.character_id == TARGET);
        CHECK(commands[0].body.give_fame.raise == raise);
        CHECK(window.fame_pending());
        CHECK(window.status() == "Giving fame...");
        CHECK_FALSE(window.enabled(UICharInfo::BT_FAME_UP));
        CHECK_FALSE(window.enabled(UICharInfo::BT_FAME_DOWN));
        window.tap(UICharInfo::BT_FAME_UP);
        window.tap(UICharInfo::BT_FAME_DOWN);
        CHECK(commands.size() == 1);

        window.fame_answered("You raised their fame to 4.", true, raise ? 4 : 2);
        CHECK_FALSE(window.fame_pending());
        CHECK(window.enabled(UICharInfo::BT_FAME_UP));
        CHECK(window.status() == "You raised their fame to 4.");
        CHECK(window.card_lines().back() == (raise ? "Fame 4" : "Fame 2"));
        CHECK(window.drew(raise ? "Fame 4" : "Fame 2"));
    }
}

TEST_CASE("A refused fame keeps the old fame, an unasked result is ignored and an unsent command can retry")
{
    Fixture fixture;
    Probe window(full(), false);
    window.fame_answered("You raised their fame to 9.", true, 9);
    CHECK(window.status().empty());
    CHECK(window.card_lines().back() == "Fame 3");

    window.tap(UICharInfo::BT_FAME_UP);
    window.fame_answered("You can give fame once a day.", false, 0);
    CHECK(window.status() == "You can give fame once a day.");
    CHECK(window.card_lines().back() == "Fame 3");
    CHECK(window.enabled(UICharInfo::BT_FAME_DOWN));

    TypedField::get().fame_ = 0;
    send_ok = false;
    window.tap(UICharInfo::BT_FAME_DOWN);
    CHECK_FALSE(window.fame_pending());
    CHECK(window.status() == "Fame could not be sent.");
    CHECK(window.enabled(UICharInfo::BT_FAME_DOWN));
    send_ok = true;
    window.tap(UICharInfo::BT_FAME_DOWN);
    CHECK(window.fame_pending());
    CHECK(commands.size() == 3);
}

TEST_CASE("Before load_art slots carry item IDs only, after it their names and the wish list items")
{
    Fixture fixture;
    Probe window(full(), false);
    CHECK(window.slots(UICharInfo::EQUIPMENT).size() == 3);
    CHECK(window.slots(UICharInfo::EQUIPMENT)[0].item_id == 1040000);
    CHECK(window.slots(UICharInfo::EQUIPMENT)[0].name.empty());
    CHECK(window.slots(UICharInfo::WISH_LIST)[0].item_id == 0);

    window.update();
    CHECK(window.slots(UICharInfo::EQUIPMENT)[0].name == "White Undershirt");
    CHECK(window.slots(UICharInfo::PETS).size() == 1);
    CHECK(window.slots(UICharInfo::MOUNT).size() == 1);
    CHECK(window.slots(UICharInfo::BOOK)[0].name == "Snail Card");
    CHECK(window.slots(UICharInfo::MEDAL)[0].name == "Beginner Medal");
    const auto& wishes = window.slots(UICharInfo::WISH_LIST);
    REQUIRE(wishes.size() == 2);
    CHECK(wishes[0].item_id == 5000001);
    CHECK(wishes[0].name == "Black Pig");
    CHECK(wishes[1].item_id == 0);
    CHECK_FALSE(wishes[1].icon.is_valid());
}

TEST_CASE("Each tab lists the profile's data")
{
    Fixture fixture;
    Probe window(full(), false);
    window.update();
    CHECK(window.lines(UICharInfo::EQUIPMENT) == Lines{"3 items"});
    CHECK(window.lines(UICharInfo::PETS) == Lines{"Kitty  Lv. 5  Closeness 120  Fullness 90"});
    CHECK(window.lines(UICharInfo::MOUNT) == Lines{"Hog", "Lv. 2  EXP 40  Tiredness 10"});
    CHECK(window.lines(UICharInfo::WISH_LIST) == Lines{"2 items"});
    CHECK(window.lines(UICharInfo::BOOK) == Lines{"Book level 2", "Normal cards 11", "Special cards 0",
        "Total cards 11", "Cover Snail"});
    CHECK(window.lines(UICharInfo::MEDAL) == Lines{"Beginner Medal", "Medal quests", "Beginner Adventurer",
        "Quest 29003"});
    CHECK(window.lines(99) == window.lines(UICharInfo::MEDAL));

    for (size_t tab = 0; tab < UICharInfo::NUM_TABS; ++tab)
    {
        CAPTURE(tab);
        window.select_tab(tab);
        CHECK(window.selected_tab() == tab);
        CHECK(window.slot_rects().size() == window.slots(tab).size());
        for (const auto& line : window.lines(tab)) CHECK(window.drew(line));
    }
}

TEST_CASE("Each tab says when its data is absent")
{
    Fixture fixture;
    Probe window(bare(), false);
    window.update();
    CHECK(window.lines(UICharInfo::EQUIPMENT) == Lines{"No visible equipment."});
    CHECK(window.lines(UICharInfo::PETS) == Lines{"No pets are out."});
    CHECK(window.lines(UICharInfo::MOUNT) == Lines{"No mount."});
    CHECK(window.lines(UICharInfo::WISH_LIST) == Lines{"The wish list is unavailable."});
    CHECK(window.lines(UICharInfo::BOOK) == Lines{"No monster book."});
    CHECK(window.lines(UICharInfo::MEDAL) == Lines{"No medal equipped.", "No completed medal quests."});
    for (size_t tab = 0; tab < UICharInfo::NUM_TABS; ++tab)
    {
        CAPTURE(tab);
        CHECK(window.slots(tab).empty());
        window.select_tab(tab);
        CHECK(window.slot_rects().empty());
        CHECK(window.drew(window.lines(tab).front()));
    }

    auto info = bare();
    info.wish_list_available = true;
    info.book = Profile::Book{1, 0, 0, 0, 0, std::nullopt};
    Probe empty(info, false);
    empty.update();
    CHECK(empty.lines(UICharInfo::WISH_LIST) == Lines{"The wish list is empty."});
    CHECK(empty.lines(UICharInfo::BOOK).back() == "No cover");
    CHECK(empty.slots(UICharInfo::BOOK).empty());
}

TEST_CASE("Unnamed items, pets and an unresolved cover monster fall back to the item")
{
    Fixture fixture;
    item_names.clear();
    auto info = full();
    info.pets[0].name.clear();
    info.book->cover_mob.reset();
    Probe window(info, false);
    window.update();
    CHECK(window.lines(UICharInfo::PETS) == Lines{"Item 5000000  Lv. 5  Closeness 120  Fullness 90"});
    CHECK(window.lines(UICharInfo::MOUNT).front() == "Item 1902000");
    CHECK(window.lines(UICharInfo::BOOK).back() == "Cover Item 2380000");
    CHECK(window.lines(UICharInfo::MEDAL).front() == "Item 1142000");

    item_names = {{2380000, "Snail Card"}, {5000000, "Brown Kitty"}};
    Probe named(info, false);
    named.update();
    CHECK(named.lines(UICharInfo::BOOK).back() == "Cover Snail Card");
    CHECK(named.lines(UICharInfo::PETS).front().rfind("Brown Kitty", 0) == 0);
}

TEST_CASE("Selecting an Equipment or Wish List slot names its item, other tabs and a tab change select nothing")
{
    Fixture fixture;
    Probe window(full(), false);
    window.update();
    REQUIRE(window.slot_rects().size() == 3);
    window.press(center(window.slot_rects()[1]));
    CHECK(window.selected_slot() == 1);
    CHECK(window.lines(UICharInfo::EQUIPMENT) == Lines{"3 items", "Lollipop (Cash)"});
    CHECK(window.drew("Lollipop (Cash)"));
    window.press(center(window.slot_rects()[0]));
    CHECK(window.lines(UICharInfo::EQUIPMENT) == Lines{"3 items", "White Undershirt"});
    // A press beside every slot keeps the selection.
    window.press({window.detail_pane().r(), window.detail_pane().b()});
    CHECK(window.selected_slot() == 0);

    window.select_tab(UICharInfo::WISH_LIST);
    CHECK(window.selected_slot() == -1);
    window.press(center(window.slot_rects()[1]));
    CHECK(window.lines(UICharInfo::WISH_LIST) == Lines{"2 items", "Unknown item"});
    window.press(center(window.slot_rects()[0]));
    CHECK(window.lines(UICharInfo::WISH_LIST) == Lines{"2 items", "Black Pig"});

    for (const auto tab : {UICharInfo::PETS, UICharInfo::MOUNT, UICharInfo::BOOK, UICharInfo::MEDAL})
    {
        CAPTURE(static_cast<int>(tab));
        window.select_tab(tab);
        REQUIRE(window.slot_rects().size() == 1);
        window.press(center(window.slot_rects()[0]));
        CHECK(window.selected_slot() == -1);
    }
    CHECK(commands.empty());
}

TEST_CASE("The card, detail pane, slots, rows and status line fit at desktop and phone sizes without overlapping")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        CAPTURE(view.touch);
        viewport(view.width, view.height, view.touch);
        Probe window(full(), false, std::optional<CharLook>(CharLook()));
        window.update();
        const auto content = window.content(), card = window.character_card(), detail = window.detail_pane();
        CHECK(inside(content, card));
        CHECK(inside(content, detail));
        CHECK(inside(content, window.status_line()));
        // The card takes the whole height; the status line sits under the detail pane.
        CHECK(card.r() < detail.l());
        CHECK(card.t() == content.t());
        CHECK(card.b() == content.b());
        CHECK(window.status_line().t() > detail.b());
        CHECK(window.status_line().l() == detail.l());
        CHECK(inside(card, window.preview_area()));
        CHECK(window.preview_area().height() >= Constants::ui_pixels(40));
        for (const auto id : {UICharInfo::BT_FAME_UP, UICharInfo::BT_FAME_DOWN})
        {
            CHECK(inside(card, window.area(id)));
            CHECK(window.area(id).height() >= Constants::ui_pixels(view.touch ? 44 : 36));
            CHECK(window.area(id).t() > window.preview_area().b());
        }
        CHECK_FALSE(intersect(window.area(UICharInfo::BT_FAME_UP), window.area(UICharInfo::BT_FAME_DOWN)));

        for (size_t tab = 0; tab < UICharInfo::NUM_TABS; ++tab)
        {
            CAPTURE(tab);
            window.select_tab(tab);
            auto all = window.slot_rects();
            for (const auto& slot : window.slot_rects())
            {
                CHECK(inside(detail, slot));
                CHECK(slot.width() >= Constants::ui_pixels(28));
            }
            for (const auto& row : window.row_rects()) CHECK(inside(detail, row));
            all.insert(all.end(), window.row_rects().begin(), window.row_rects().end());
            CHECK(disjoint(all));
            CHECK(window.row_rects().size() == window.lines(tab).size());
        }

        test_support::look_draws.clear();
        window.drawn();
        REQUIRE(test_support::look_draws.size() == 1);
        CHECK(window.preview_area().contains(test_support::look_draws[0]));
    }
}

TEST_CASE("Many slots shrink to fit and many lines end in a count of the rest, at every size")
{
    Fixture fixture;
    auto info = full();
    // Every v83 equipment slot and its cash layer: 24 items.
    info.equips.assign(24, {1040000, 5, false});
    info.medal_quests.clear();
    for (uint32_t quest = 29001; quest < 29041; ++quest) info.medal_quests.push_back(quest);
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        Probe window(info, false);
        window.update();
        const auto detail = window.detail_pane();
        CHECK(window.slot_rects().size() == 24);
        for (const auto& slot : window.slot_rects()) CHECK(inside(detail, slot));
        CHECK(disjoint(window.slot_rects()));
        CHECK_FALSE(window.row_rects().empty());

        window.select_tab(UICharInfo::MEDAL);
        const auto& rows = window.row_rects();
        REQUIRE(rows.size() >= 2);
        CHECK(rows.size() < window.lines(UICharInfo::MEDAL).size());
        for (const auto& row : rows) CHECK(inside(detail, row));
        const auto hidden = window.lines(UICharInfo::MEDAL).size() - rows.size() + 1;
        CHECK(window.drew("+" + std::to_string(hidden) + " more"));
        CHECK(window.drew("Beginner Medal"));
        CHECK_FALSE(window.drew("Quest 29040"));
    }
}

TEST_CASE("Without a look the preview stays empty, the window still lays out, and Escape and Close dismiss it")
{
    Fixture fixture;
    Probe window(full(), false);
    window.update();
    window.drawn();
    CHECK(test_support::look_draws.empty());
    CHECK_FALSE(window.preview_area().empty());

    window.send_key(0, false, true);
    CHECK(window.is_active());
    window.send_key(0, true, true);
    CHECK_FALSE(window.is_active());
    CHECK(commands.empty());
}

TEST_CASE("The field requests the owner's own info, a found result clears the pending request")
{
    Fixture fixture;
    auto& field = TypedField::get();
    REQUIRE(player_info::request_self());
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].which_body == kitty_game_v1_ClientEnvelope_request_character_info_tag);
    CHECK(commands[0].body.request_character_info.character_id == OWNER);
    CHECK(field.info_ == 1);

    kitty_game_v1_CharacterInfoResult result{};
    result.outcome = kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_FOUND;
    result.character_id = OWNER;
    result.has_info = true;
    result.info.character_id = OWNER;
    field.character_info(result);
    CHECK(field.info_ == 0);

    for (const auto outcome : {kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_ABSENT,
             kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_UNAVAILABLE,
             kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_FOUND})
    {
        CAPTURE(static_cast<int>(outcome));
        REQUIRE(player_info::request(TARGET));
        kitty_game_v1_CharacterInfoResult refusal{};
        refusal.outcome = outcome;
        refusal.character_id = TARGET;
        // FOUND without a profile reads as unavailable.
        field.character_info(refusal);
        CHECK(field.info_ == 0);
    }

    field.active_ = false;
    CHECK_FALSE(player_info::request_self());
    field.active_ = true;
    field.owner_ = 0;
    CHECK_FALSE(player_info::request_self());
    CHECK(commands.size() == 4);
}

TEST_CASE("Mount growth replaces a shown mount's level, EXP and tiredness; a window without a mount stays unchanged")
{
    Fixture fixture;
    Probe window(full(), false);
    window.update();
    window.select_tab(UICharInfo::MOUNT);
    window.mount_changed(3, 5, 0);
    CHECK(window.lines(UICharInfo::MOUNT) == Lines{"Hog", "Lv. 3  EXP 5  Tiredness 0"});
    window.mount_changed(30, 0, 99);
    CHECK(window.lines(UICharInfo::MOUNT) == Lines{"Hog", "Lv. 30  EXP 0  Tiredness 99"});

    Probe none(bare(), false);
    none.mount_changed(3, 5, 0);
    CHECK(none.lines(UICharInfo::MOUNT) == Lines{"No mount."});
    CHECK(commands.empty());
}

TEST_CASE("ActorMountStats reach the info window showing that actor, and only the owner's level up is announced")
{
    Fixture fixture;
    auto& field = TypedField::get();
    auto stats = [](int32_t actor, int32_t level, bool leveled) {
        kitty_game_v1_ActorMountStats s{};
        s.actor_id = actor;
        s.level = level;
        s.exp = 6;
        s.tiredness = 12;
        s.leveled_up = leveled;
        return s;
    };
    field.mount_stats(stats(TARGET, 4, true)); // No window: nothing to update.
    CHECK(statuses.empty());

    UI::get().state = std::make_unique<TestState>();
    UI::get().emplace<Probe>(full(), false);
    auto window = UI::get().get_element<UICharInfo>();
    REQUIRE(window);
    auto& probe = static_cast<Probe&>(*window);
    probe.update();
    field.mount_stats(stats(OWNER, 9, false)); // Another actor's growth leaves this window alone.
    CHECK(probe.lines(UICharInfo::MOUNT) == Lines{"Hog", "Lv. 2  EXP 40  Tiredness 10"});
    field.mount_stats(stats(TARGET, 4, true));
    CHECK(probe.lines(UICharInfo::MOUNT) == Lines{"Hog", "Lv. 4  EXP 6  Tiredness 12"});
    CHECK(statuses.empty());

    field.mount_stats(stats(OWNER, 5, true));
    const std::vector<std::pair<Text::Color, std::string>> expected{{Text::WHITE, "Your mount grew to level 5."}};
    CHECK(statuses == expected);
    UI::get().state = std::make_unique<UIStateNull>();
}
