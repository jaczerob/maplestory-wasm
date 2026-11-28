#include <doctest/doctest.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "support/char_info_data_stub.h"
#include "support/hud_doubles.h"

// Tests mark the typed field active, call its book apply and swap the UI state.
#define private public
#include "client/Constants.h"
#include "client/Character/MonsterBook.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIMonsterBook.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/MonsterBook.h"
#include "client/Net/TypedField.h"
#undef private

using namespace jrc;
using game::TypedField;

namespace
{
    constexpr int32_t SNAIL = 2380000, BLUE_SNAIL = 2380001, SLIME = 2381000, STUMP = 2387999, MANO = 2388000;
    constexpr int32_t SNAIL_MOB = 100100;

    std::vector<int32_t> covers_sent;
    std::vector<std::pair<Text::Color, std::string>> statuses;
    std::vector<CharEffect::Id> card_effects;
    std::map<int32_t, std::string> item_names;
    uint64_t next_sequence = 1;
    // False makes the session refuse every send, as a closed socket does.
    bool connected = true;

    // Keeps the elements it is given so the window opens for real.
    class TestState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };
}

// TypedField's socket, the owner and the presenters the seam calls.
namespace jrc
{
    namespace game
    {
        TypedField& TypedField::get()
        {
            static TypedField field;
            return field;
        }

        uint64_t TypedField::send(ClientEnvelope& cmd)
        {
            REQUIRE(cmd.which_body == kitty_game_v1_ClientEnvelope_set_monster_book_cover_tag);
            covers_sent.push_back(cmd.body.set_monster_book_cover.card_id);
            return connected ? next_sequence++ : 0;
        }
    }

    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }

    Player& Stage::get_player()
    {
        alignas(Player) static unsigned char storage[sizeof(Player)];
        return *reinterpret_cast<Player*>(storage);
    }

    Monsterbook& Player::get_monsterbook()
    {
        static Monsterbook book;
        return book;
    }

    void Char::show_effect_id(CharEffect::Id id) { card_effects.push_back(id); }
    void messaging::show_status(Text::Color color, const std::string& message) { statuses.emplace_back(color, message); }

    const std::string& ItemData::get_name() const
    {
        static const std::string none;
        const auto name = item_names.find(itemid);
        return name == item_names.end() ? none : name->second;
    }
}

namespace
{
    struct Card { int32_t id; uint32_t level; };
    struct Summary { uint32_t level = 1, normal = 0, special = 0, total = 0, cover = 0, mob = 0; bool mob_known = false; };

    // Applies a book built from temporaries, so the model must keep its own copy.
    void apply(const std::vector<Card>& cards, const Summary& s = {}, bool notify = true, bool has_summary = true)
    {
        std::vector<kitty_game_v1_MonsterBookCard> list;
        for (const auto& card : cards) list.push_back({card.id, card.level});
        kitty_game_v1_OwnerMonsterBook book{};
        book.has_summary = has_summary;
        book.summary = {s.level, s.normal, s.special, s.total, s.cover, s.mob, s.mob_known};
        book.cards_count = static_cast<pb_size_t>(list.size());
        book.cards = list.data();
        TypedField::get().monster_book(book, notify);
    }

    Monsterbook& book() { return monster_book::book(); }
    TypedField& field() { return TypedField::get(); }
    TestState& ui_state() { return static_cast<TestState&>(*UI::get().state); }

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    struct View { double width, height; bool touch; };
    constexpr View VIEWS[] = {{640, 360, false}, {1280, 720, false}, {568, 320, true}, {844, 390, true}};

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return !rect.empty() && rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() &&
            rect.b() <= outer.b();
    }

    class ProbeBook : public UIMonsterBook
    {
    public:
        static constexpr uint16_t SET = BT_SET, CLEAR = BT_CLEAR;

        using UIMonsterBook::button_pressed;
        using UIMonsterBook::card_rect;
        using UIMonsterBook::cards;
        using UIMonsterBook::content;
        using UIMonsterBook::cover;
        using UIMonsterBook::detail;
        using UIMonsterBook::select_card;
        using UIMonsterBook::select_tab;
        using UIMonsterBook::selected_card;
        using UIMonsterBook::status;
        using UIMonsterBook::summary;
        using UIMonsterBook::tab_bounds;

        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        std::string caption(size_t chapter) const { return tab_button(chapter)->caption.get_text(); }
        int32_t level_shown(size_t index) const { return grid.slots.at(index).count; }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            test_support::reset_char_info_data();
            test_support::mob_names[SNAIL_MOB] = "Snail";
            item_names = {{SNAIL, "Snail Card"}, {BLUE_SNAIL, "Blue Snail Card"}, {SLIME, "Slime Card"},
                {STUMP, "Stump Card"}, {MANO, "Mano Card"}};
            UI::get().state = std::make_unique<TestState>();
            book().clear();
            covers_sent.clear();
            statuses.clear();
            card_effects.clear();
            next_sequence = 1;
            connected = true;
            field() = TypedField{};
            field().active_ = true;
            viewport(640, 360);
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            viewport(800, 600);
        }
    };

    // A book with cards in chapters 1, 2, 8 and Special and the Snail as the cover.
    void apply_collection(bool notify = false)
    {
        apply({{SNAIL, 3}, {BLUE_SNAIL, 1}, {SLIME, 5}, {STUMP, 2}, {MANO, 1}},
            {1, 4, 1, 5, static_cast<uint32_t>(SNAIL), SNAIL_MOB, true}, notify);
    }

    std::vector<std::pair<int32_t, int8_t>> held()
    {
        return {book().get_cards().begin(), book().get_cards().end()};
    }

    using Held = std::vector<std::pair<int32_t, int8_t>>;
}

TEST_CASE("Cards group into eight level chapters and a special chapter by their thousands digit")
{
    CHECK(monster_book::chapter(2380000) == 0);
    CHECK(monster_book::chapter(2380999) == 0);
    CHECK(monster_book::chapter(2381000) == 1);
    CHECK(monster_book::chapter(2387999) == 7);
    CHECK(monster_book::chapter(2388000) == 8);
    CHECK(monster_book::chapter(2388070) == 8);
    CHECK(monster_book::chapter(2389999) == 8);
    CHECK(monster_book::chapter_label(0) == "Chapter 1");
    CHECK(monster_book::chapter_label(7) == "Chapter 8");
    CHECK(monster_book::chapter_label(8) == "Special");

    CHECK(monster_book::is_card(2380000));
    CHECK(monster_book::is_card(2389999));
    CHECK_FALSE(monster_book::is_card(2379999));
    CHECK_FALSE(monster_book::is_card(2390000));
    CHECK_FALSE(monster_book::is_card(0));
    CHECK_FALSE(monster_book::is_card(-2380000));
}

TEST_CASE("The book model keys cards by item ID, reports levels and grows its revision on every change")
{
    Monsterbook model;
    uint64_t revision = model.get_revision();
    CHECK(model.get_cards().empty());
    CHECK(model.get_level(SNAIL) == 0);

    model.add_card(SLIME, 2);
    model.add_card(SNAIL, 1);
    CHECK(model.get_revision() > revision);
    CHECK(Held(model.get_cards().begin(), model.get_cards().end()) == Held{{SNAIL, 1}, {SLIME, 2}});
    model.add_card(SNAIL, 4);
    CHECK(model.get_level(SNAIL) == 4);

    revision = model.get_revision();
    model.set_cover(SLIME);
    model.set_summary({2, 1, 1, 2, 210100});
    CHECK(model.get_revision() > revision);
    CHECK(model.get_cover() == SLIME);
    CHECK(model.get_summary().level == 2);
    CHECK(model.get_summary().cover_mob == 210100);

    revision = model.get_revision();
    model.clear();
    CHECK(model.get_revision() > revision);
    CHECK(model.get_cards().empty());
    CHECK(model.get_cover() == 0);
    CHECK(model.get_summary().level == 0);
}

TEST_CASE("A snapshot copies the cards, summary and cover without notices and replaces the previous book")
{
    Fixture fixture;
    apply({{STUMP, 9}, {BLUE_SNAIL, 1}}, {}, false);
    apply_collection(false);
    CHECK(held() == Held{{SNAIL, 3}, {BLUE_SNAIL, 1}, {SLIME, 5}, {STUMP, 2}, {MANO, 1}});
    CHECK(book().get_cover() == SNAIL);
    const auto& summary = book().get_summary();
    CHECK(summary.level == 1);
    CHECK(summary.normal == 4);
    CHECK(summary.special == 1);
    CHECK(summary.total == 5);
    CHECK(summary.cover_mob == SNAIL_MOB);
    CHECK(statuses.empty());
    CHECK(card_effects.empty());

    // An unresolved cover monster stays zero; a book with no summary reads as level zero.
    apply({{SNAIL, 1}}, {2, 1, 0, 1, static_cast<uint32_t>(SNAIL), SNAIL_MOB, false}, false);
    CHECK(book().get_summary().cover_mob == 0);
    apply({}, {}, false, false);
    CHECK(book().get_cards().empty());
    CHECK(book().get_summary().level == 0);
    CHECK(book().get_cover() == 0);
}

TEST_CASE("Entries outside the wire bounds are skipped")
{
    Fixture fixture;
    apply({{SNAIL, 0}, {BLUE_SNAIL, 6}, {2379999, 1}, {2390000, 1}, {SLIME, 1}, {STUMP, 5}}, {}, true);
    CHECK(held() == Held{{SLIME, 1}, {STUMP, 5}});
    CHECK(statuses.size() == 2);
}

TEST_CASE("A book change prints each new or raised card and plays the card effect once")
{
    Fixture fixture;
    apply({{SNAIL, 1}}, {}, false);

    apply({{SNAIL, 2}, {SLIME, 1}});
    using Status = std::vector<std::pair<Text::Color, std::string>>;
    CHECK(statuses == Status{{Text::WHITE, "Monster Book: Snail Card (2/5)"}, {Text::WHITE, "Monster Book: Slime Card (1/5)"}});
    CHECK(card_effects == std::vector<CharEffect::Id>{CharEffect::MONSTER_CARD});

    // The same book, a cover change and a lower level print nothing.
    statuses.clear();
    card_effects.clear();
    apply({{SNAIL, 2}, {SLIME, 1}});
    apply({{SNAIL, 2}, {SLIME, 1}}, {1, 2, 0, 2, static_cast<uint32_t>(SLIME)});
    apply({{SNAIL, 1}, {SLIME, 1}});
    CHECK(statuses.empty());
    CHECK(card_effects.empty());

    // A card without an item name still reads; a removed card is not a gain.
    item_names.erase(STUMP);
    apply({{STUMP, 1}});
    CHECK(statuses == Status{{Text::WHITE, "Monster Book: Card 2387999 (1/5)"}});
    CHECK(card_effects.size() == 1);
    CHECK(held() == Held{{STUMP, 1}});
}

TEST_CASE("The cover command sends an owned card or zero, one at a time, and returns its sequence")
{
    Fixture fixture;
    apply_collection();

    CHECK(monster_book::set_cover(SLIME) == 1);
    CHECK(covers_sent == std::vector<int32_t>{SLIME});
    // Pending: nothing else is sent until the reply.
    CHECK(monster_book::set_cover(STUMP) == 0);
    CHECK(monster_book::set_cover(0) == 0);
    CHECK(covers_sent.size() == 1);

    field().monster_book_cover_result(1, true);
    CHECK(monster_book::set_cover(0) == 2);
    CHECK(covers_sent == std::vector<int32_t>{SLIME, 0});
}

TEST_CASE("Cover commands outside the book or the field send nothing")
{
    Fixture fixture;
    // No cover to clear.
    apply({{SNAIL, 1}}, {}, false);
    CHECK(monster_book::set_cover(0) == 0);

    apply_collection();
    CHECK(monster_book::set_cover(SNAIL) == 0);   // already the cover
    CHECK(monster_book::set_cover(2380002) == 0); // not collected
    CHECK(monster_book::set_cover(1302000) == 0); // not a card
    CHECK(monster_book::set_cover(-SNAIL) == 0);
    CHECK(covers_sent.empty());

    field().active_ = false;
    CHECK(monster_book::set_cover(SLIME) == 0);
    CHECK(covers_sent.empty());

    // A closed socket sends nothing and leaves no command pending.
    field().active_ = true;
    connected = false;
    CHECK(monster_book::set_cover(SLIME) == 0);
    connected = true;
    CHECK(monster_book::set_cover(SLIME) != 0);
}

TEST_CASE("Cover results print once, red for a refusal, and reach the open window; other replies are ignored")
{
    Fixture fixture;
    apply_collection();
    using Status = std::vector<std::pair<Text::Color, std::string>>;

    // No window: only the status line.
    REQUIRE(monster_book::set_cover(SLIME) == 1);
    field().monster_book_cover_result(9, true);
    field().monster_book_cover_result(0, true);
    CHECK(statuses.empty());
    field().monster_book_cover_result(1, true);
    field().monster_book_cover_result(1, false);
    CHECK(statuses == Status{{Text::WHITE, "Cover set to Slime Card."}});

    UI::get().emplace<UIMonsterBook>();
    auto element = UI::get().get_element<UIMonsterBook>();
    REQUIRE(element);
    auto* window = static_cast<ProbeBook*>(&*element);
    statuses.clear();
    REQUIRE(monster_book::set_cover(0) == 2);
    field().monster_book_cover_result(2, true);
    CHECK(statuses == Status{{Text::WHITE, "Cover cleared."}});
    CHECK(window->status() == "Cover cleared.");

    // A refusal, or a protocol error answering the command, keeps the cover.
    statuses.clear();
    REQUIRE(monster_book::set_cover(STUMP) == 3);
    field().monster_book_cover_result(3, false);
    CHECK(statuses == Status{{Text::RED, monster_book::COVER_REFUSED}});
    CHECK(window->status() == monster_book::COVER_REFUSED);
    CHECK(window->drew(monster_book::COVER_REFUSED));
    CHECK(book().get_cover() == SNAIL);
}

TEST_CASE("Without a book the window says it is unavailable and offers no cover action")
{
    Fixture fixture;
    ProbeBook panel;
    panel.update();
    CHECK(panel.summary() == "The monster book is unavailable.");
    CHECK(panel.cover() == "No cover");
    CHECK(panel.cards().empty());
    CHECK(panel.detail().empty());
    CHECK(panel.drew("No cards in this chapter yet."));
    CHECK_FALSE(panel.enabled(ProbeBook::SET));
    CHECK_FALSE(panel.enabled(ProbeBook::CLEAR));
    for (size_t chapter = 0; chapter < monster_book::CHAPTERS; ++chapter) CHECK(panel.caption(chapter).empty());

    panel.button_pressed(ProbeBook::SET);
    panel.button_pressed(ProbeBook::CLEAR);
    CHECK(covers_sent.empty());
}

TEST_CASE("The window shows the summary, the cover monster, chapter counts and the chapter's cards with levels")
{
    Fixture fixture;
    apply_collection();
    ProbeBook panel;
    panel.update();
    CHECK(panel.summary() == "Book level 1 - 5 cards (4 normal, 1 special)");
    CHECK(panel.cover() == "Cover: Snail");
    CHECK(panel.drew("Book level 1 - 5 cards (4 normal, 1 special)"));
    CHECK(panel.caption(0) == "2 cards");
    CHECK(panel.caption(1) == "1 card");
    CHECK(panel.caption(7) == "1 card");
    CHECK(panel.caption(8) == "1 card");
    CHECK(panel.caption(4).empty());

    CHECK(panel.cards() == std::vector<int32_t>{SNAIL, BLUE_SNAIL});
    CHECK(panel.level_shown(0) == 3);
    CHECK(panel.level_shown(1) == 1);
    CHECK(panel.detail() == "Select a card.");
    CHECK_FALSE(panel.drew("No cards in this chapter yet."));

    panel.select_tab(8);
    CHECK(panel.cards() == std::vector<int32_t>{MANO});
    panel.select_tab(4);
    CHECK(panel.cards().empty());
    CHECK(panel.detail().empty());
    CHECK(panel.drew("No cards in this chapter yet."));

    // Without the cover's monster the card's name stands in.
    apply({{SNAIL, 3}}, {1, 1, 0, 1, static_cast<uint32_t>(SNAIL)}, false);
    panel.update();
    CHECK(panel.cover() == "Cover: Snail Card");
}

TEST_CASE("Selecting a card names it; Set Cover sends it and waits; the reply re-enables the actions")
{
    Fixture fixture;
    apply_collection();
    ProbeBook panel;
    panel.update();

    // The cover itself cannot be set again; Clear Cover is offered.
    panel.tap(center(panel.card_rect(0)));
    CHECK(panel.selected_card() == SNAIL);
    CHECK(panel.detail() == "Snail Card - Level 3 of 5 - Cover");
    CHECK_FALSE(panel.enabled(ProbeBook::SET));
    CHECK(panel.enabled(ProbeBook::CLEAR));
    panel.button_pressed(ProbeBook::SET);
    CHECK(covers_sent.empty());

    panel.tap(center(panel.card_rect(1)));
    CHECK(panel.selected_card() == BLUE_SNAIL);
    CHECK(panel.detail() == "Blue Snail Card - Level 1 of 5");
    REQUIRE(panel.enabled(ProbeBook::SET));
    panel.press(ProbeBook::SET);
    CHECK(covers_sent == std::vector<int32_t>{BLUE_SNAIL});
    CHECK(panel.status() == "Changing the cover...");
    CHECK_FALSE(panel.enabled(ProbeBook::SET));
    CHECK_FALSE(panel.enabled(ProbeBook::CLEAR));
    panel.press(ProbeBook::CLEAR);
    CHECK(covers_sent.size() == 1);

    // The reply, then the new book, which keeps the selection.
    field().monster_book_cover_result(1, true);
    panel.result("Cover set to Blue Snail Card.", false);
    apply({{SNAIL, 3}, {BLUE_SNAIL, 1}}, {1, 2, 0, 2, static_cast<uint32_t>(BLUE_SNAIL)}, true);
    panel.update();
    CHECK(panel.status() == "Cover set to Blue Snail Card.");
    CHECK(panel.selected_card() == BLUE_SNAIL);
    CHECK(panel.detail() == "Blue Snail Card - Level 1 of 5 - Cover");
    CHECK_FALSE(panel.enabled(ProbeBook::SET));
    CHECK(panel.enabled(ProbeBook::CLEAR));

    panel.press(ProbeBook::CLEAR);
    CHECK(covers_sent == std::vector<int32_t>{BLUE_SNAIL, 0});
}

TEST_CASE("An unsent cover command reads as refused; a lost card drops the selection; tabs clear it")
{
    Fixture fixture;
    apply_collection();
    ProbeBook panel;
    panel.update();
    panel.select_card(1);

    connected = false;
    panel.press(ProbeBook::SET);
    CHECK(panel.status() == monster_book::COVER_UNSENT);
    CHECK(panel.drew(monster_book::COVER_UNSENT));
    CHECK(panel.enabled(ProbeBook::SET));

    // The selected card left the book.
    apply({{SNAIL, 3}}, {1, 1, 0, 1, static_cast<uint32_t>(SNAIL)}, false);
    panel.update();
    CHECK(panel.cards() == std::vector<int32_t>{SNAIL});
    CHECK(panel.selected_card() == 0);
    CHECK_FALSE(panel.enabled(ProbeBook::SET));

    panel.select_card(0);
    panel.select_tab(1);
    CHECK(panel.selected_card() == 0);
    panel.select_tab(0);
    CHECK(panel.selected_card() == 0);

    // Taps outside the cards select nothing.
    panel.tap({static_cast<int16_t>(panel.card_rect(0).r() + 2), center(panel.card_rect(0)).y()});
    CHECK(panel.selected_card() == 0);
}

TEST_CASE("Cards, lines and the cover buttons fit the content as 44 px targets at desktop and phone sizes")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        std::vector<Card> many;
        for (int32_t i = 0; i < 300; ++i) many.push_back({SNAIL + i, 1});
        apply(many, {8, 300, 0, 300}, false);
        ProbeBook panel;
        panel.update();
        const auto content = panel.content();
        const int16_t target = Constants::ui_pixels(44);

        const auto set = panel.area(ProbeBook::SET), clear = panel.area(ProbeBook::CLEAR);
        for (const auto& button : {set, clear})
        {
            CHECK(inside(content, button));
            CHECK(button.height() >= target);
            CHECK(button.width() >= target);
        }
        CHECK(clear.r() < set.l());
        CHECK(inside(content, panel.card_rect(0)));
        CHECK(panel.card_rect(0).b() < set.t());
        CHECK(panel.tab_bounds(0).height() >= Constants::ui_pixels(40));

        // The grid scrolls the rest into view.
        CHECK(panel.card_rect(299).empty());
        for (int i = 0; i < 300 && panel.card_rect(299).empty(); ++i) panel.send_scroll(-1);
        CHECK(inside(content, panel.card_rect(299)));
        CHECK(panel.card_rect(299).b() < set.t());
    }
}
