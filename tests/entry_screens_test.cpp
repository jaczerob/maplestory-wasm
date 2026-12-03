#include <doctest/doctest.h>

#include "client/Configuration.h"
#include "client/Graphics/ScreenTransform.h"
#include "client/IO/Components/CharCreateLayout.h"
#include "client/IO/Components/CharCreateOptions.h"
#include "client/IO/Components/CharList.h"
#include "client/IO/Components/CharSelectLayout.h"
#include "client/IO/Components/KeyboardBar.h"
#include "client/IO/Components/MapPrefetch.h"
#include "client/IO/Components/TownBackdrop.h"
#include "nlnx/bitmap.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace
{
    using namespace jrc;
    using Rect = Rectangle<int16_t>;

    // A setting Configuration never registers.
    struct Unregistered : Configuration::StringEntry
    {
        Unregistered() : StringEntry("Unregistered", "fallback") {}
    };

    // A canvas of w x h UI pixels: UI y = 0 sits VIEWYOFFSET below its top, as in Constants::screen_ui.
    Rect screen(int16_t w, int16_t h) { return {0, w, -10, static_cast<int16_t>(h - 10)}; }

    // UI pixel canvases: 640 x 360 u at 16:9 (1280 x 720 CSS px), 4:3 (1024 x 768), 21:9 (3440 x 1440)
    // and a 568 x 320 phone.
    const Rect WIDE = screen(800, 450), IPAD = screen(800, 600), ULTRA = screen(1075, 450), PHONE = screen(710, 400);

    CharSelectLayout layout(const Rect& canvas, size_t total, size_t page = 0, size_t channels = 2,
        const Rect* usable = nullptr)
    {
        return CharSelectLayout::compute(canvas, usable ? *usable : canvas, total, page, channels,
            canvas.t() + 0.7f * canvas.height());
    }

    bool inside(const Rect& outer, const Rect& inner)
    {
        return inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() && inner.b() <= outer.b();
    }

    // Slot i of n centres at area_left + area * (2i + 1) / 2n; the area ends 8 u before the card.
    void check_slots(const CharSelectLayout& result, const Rect& usable, size_t n)
    {
        const double u = result.unit, left = usable.l() + 8 * u, area = result.card.l() - 8 * u - left;
        REQUIRE(result.slots.size() == n);
        for (size_t i = 0; i < n; ++i)
            CHECK(std::abs(result.slots[i] - (left + area * (2 * i + 1) / (2 * n))) <= 1);
    }

    void check_card(const CharSelectLayout& result, const Rect& usable)
    {
        const double u = result.unit;
        CHECK(std::abs(result.card.r() - (usable.r() - 8 * u)) <= 1);
        CHECK(std::abs(result.card.width() - 172 * u) <= 1);
        CHECK(std::abs(result.card.t() - (usable.t() + 8 * u)) <= 1);
        CHECK(std::abs(result.start.width() - 172 * u) <= 1);
        CHECK(std::abs(result.start.height() - 34 * u) <= 1);
        CHECK(std::abs(result.start.b() - (usable.b() - 8 * u)) <= 1);
        CHECK(result.start.r() == result.card.r());
        CHECK(result.card.b() < result.start.t());
        for (const Rect& row : {result.level, result.name, result.job, result.label, result.rank, result.remove})
            CHECK(inside(result.card, row));
        for (const Rect& chip : result.chips)
        {
            CHECK(inside(result.card, chip));
            CHECK(chip.b() <= result.note.t());
        }
        CHECK(result.note.b() <= result.rank.t());
        // The card hugs its rows instead of reaching down to Start.
        CHECK(std::abs(result.card.b() - (result.rank.b() + 10 * u)) <= 1);
    }
}

TEST_CASE("Character select spreads its slots left of the card at 640 x 360 u")
{
    for (size_t n : {1, 3, 5})
    {
        CAPTURE(n);
        const auto result = layout(WIDE, n);
        CHECK(result.unit == 1.25);
        check_card(result, WIDE);
        check_slots(result, WIDE, n);
        CHECK(result.page_left.empty());
        CHECK(result.page_right.empty());
    }
    // 640 x 360 u: the card spans 575..790 and the slots 10..565.
    const auto three = layout(WIDE, 3);
    // The card hugs its rows: 156 u plus one 24 u chip row.
    CHECK(three.card == Rect(575, 790, 0, 225));
    CHECK(three.slots == std::vector<int16_t>{103, 288, 473});
    CHECK(three.slots.back() < three.card.l());
    CHECK(three.per_page == 5);
}

TEST_CASE("Character select keeps the card size on 4:3, 21:9 and a phone")
{
    for (const Rect& canvas : {IPAD, ULTRA, PHONE})
    {
        CAPTURE(canvas.width());
        CAPTURE(canvas.height());
        for (size_t n : {1, 3, 5})
        {
            const auto result = layout(canvas, n);
            check_card(result, canvas);
            check_slots(result, canvas, n);
        }
    }
    // Extra width goes to the scene: more slots fit side by side on 21:9.
    CHECK(layout(ULTRA, 3).per_page == 8);
    CHECK(layout(PHONE, 3).unit == doctest::Approx(1.109).epsilon(0.001));
}

TEST_CASE("Character select pins the card and slots inside safe-area insets")
{
    const Rect usable(40, 760, 0, 440);
    const auto result = layout(WIDE, 3, 0, 2, &usable);
    check_card(result, usable);
    check_slots(result, usable, 3);
    CHECK(result.back.l() >= usable.l());
    CHECK(result.title.l() > result.back.r());
}

TEST_CASE("Character select pages only slots that do not fit")
{
    // Five fit at 640 x 360 u: five slots need no arrows, nine take two pages.
    CHECK(layout(WIDE, 5).page_right.empty());
    const auto first = layout(WIDE, 9);
    check_slots(first, WIDE, 5);
    CHECK_FALSE(first.page_left.empty());
    CHECK_FALSE(first.page_right.empty());
    CHECK(first.page_right.r() <= first.card.l());
    check_slots(layout(WIDE, 9, 1), WIDE, 4);
    // Out of range and empty: no slots.
    CHECK(layout(WIDE, 9, 2).slots.empty());
    CHECK(layout(WIDE, 0).slots.empty());
}

TEST_CASE("Channel chips wrap in rows of five inside the card")
{
    const auto two = layout(WIDE, 3, 0, 2);
    REQUIRE(two.chips.size() == 2);
    CHECK(two.chips[0].t() == two.chips[1].t());
    CHECK(two.chips[0].r() < two.chips[1].l());

    const auto twenty = layout(WIDE, 3, 0, 20);
    REQUIRE(twenty.chips.size() == 20);
    check_card(twenty, WIDE);
    CHECK(twenty.chips[4].t() == twenty.chips[0].t());
    CHECK(twenty.chips[5].t() > twenty.chips[0].b());
    CHECK(twenty.chips[19].b() < twenty.card.b());

    const auto none = layout(WIDE, 3, 0, 0);
    CHECK(none.chips.empty());
    check_card(none, WIDE);
}

TEST_CASE("The info card keeps its height on taller screens and fits short ones")
{
    // Taller and wider screens leave the card the same height, its extra space below it.
    const int16_t height = layout(WIDE, 3).card.height();
    CHECK(layout(IPAD, 3).card.height() == height);
    CHECK(layout(ULTRA, 3).card.height() == height);
    CHECK(layout(IPAD, 3).start.t() - layout(IPAD, 3).card.b() > 100);

    // A phone with safe-area insets: 0 to 20 channels stay inside the card and above Start, chips
    // taking more columns when four rows of five would not fit.
    const Rect usable(47, 689, 60, 379);
    for (size_t channels : {0, 1, 5, 6, 20, 40})
    {
        CAPTURE(channels);
        const auto result = layout(PHONE, 3, 0, channels, &usable);
        REQUIRE(result.chips.size() == channels);
        check_card(result, usable);
        for (const Rect& chip : result.chips)
            CHECK(chip.width() > 0);
    }
    const auto twenty = layout(PHONE, 3, 0, 20, &usable);
    CHECK(twenty.chips[5].t() == twenty.chips[0].t());
}

TEST_CASE("Each town's ground sits at 70 % of the screen at every aspect ratio")
{
    for (const auto& town : TownBackdrop::TOWNS)
        for (const Rect& canvas : {WIDE, IPAD, ULTRA, PHONE})
        {
            CAPTURE(town.mapid);
            CAPTURE(canvas.width());
            CAPTURE(canvas.height());
            const auto placed = TownBackdrop::place(town, canvas);
            const double u = Constants::ui_zoom_for(canvas.width(), canvas.height());
            CHECK(placed.transform.scale == doctest::Approx(0.6 * u));
            CHECK(std::abs(placed.ground - (canvas.t() + 0.7 * canvas.height())) <= placed.transform.scale);
            // The camera x is the screen centre; the scene's top is the screen's top.
            CHECK(std::abs(placed.transform.apply_x(town.camera_x + placed.offset.x()) - canvas.width() / 2.0)
                <= placed.transform.scale);
            CHECK(placed.transform.apply_y(-Constants::VIEWYOFFSET) == doctest::Approx(canvas.t()));
            CHECK(placed.transform.apply_x(placed.view.x()) >= canvas.r());
            CHECK(placed.transform.apply_y(placed.view.y() - Constants::VIEWYOFFSET) >= canvas.b());
        }
    // 16:9 shows about 1,068 map pixels across, 21:9 about 1,400.
    CHECK(TownBackdrop::place(TownBackdrop::TOWNS[0], WIDE).view.x() == 1067);
    CHECK(TownBackdrop::place(TownBackdrop::TOWNS[0], ULTRA).view.x() == 1434);
}

TEST_CASE("Town picks never repeat the last town and accept any saved value")
{
    const size_t count = TownBackdrop::TOWNS.size();
    for (size_t last = 0; last < count; ++last)
    {
        std::set<size_t> picked;
        for (size_t roll = 0; roll < 40; ++roll)
        {
            const size_t town = TownBackdrop::pick(last, roll);
            CHECK(town != last);
            CHECK(town < count);
            picked.insert(town);
        }
        CHECK(picked.size() == count - 1);
    }
    // A saved value out of range (the default 255, or a removed town) allows every town.
    for (size_t last : {count, size_t{255}})
    {
        std::set<size_t> picked;
        for (size_t roll = 0; roll < 40; ++roll)
            picked.insert(TownBackdrop::pick(last, roll));
        CHECK(picked.size() == count);
        CHECK(*picked.rbegin() < count);
    }
}

TEST_CASE("Each visit saves its town and differs from the previous one")
{
    Setting<LastTown>::get().save(200);
    TownBackdrop::new_visit();
    size_t previous = TownBackdrop::visit_town();
    CHECK(previous < TownBackdrop::TOWNS.size());
    CHECK(Setting<LastTown>::get().load() == previous);
    for (int i = 0; i < 50; ++i)
    {
        // A channel switch keeps the visit's town.
        CHECK(TownBackdrop::visit_town() == previous);
        TownBackdrop::new_visit();
        const size_t town = TownBackdrop::visit_town();
        CHECK(town != previous);
        CHECK(Setting<LastTown>::get().load() == town);
        previous = town;
    }
}

TEST_CASE("A list received again keeps the looks of characters that kept their place")
{
    using Ids = std::vector<int32_t>;
    CHECK(CharList::kept({7, 8, 9}, {7, 8, 9}) == 3);
    CHECK(CharList::kept({7, 8, 9}, {7, 8}) == 2);
    CHECK(CharList::kept({7, 8}, {7, 8, 9}) == 2);
    // A change rebuilds from the first character that moved or differs.
    CHECK(CharList::kept({7, 8, 9}, {7, 5, 9}) == 1);
    CHECK(CharList::kept({7, 8, 9}, {8, 9}) == 0);
    CHECK(CharList::kept({7, 8}, Ids{}) == 0);
    CHECK(CharList::kept(Ids{}, {7}) == 0);
    CHECK(CharList::kept(Ids{}, Ids{}) == 0);
}

TEST_CASE("A list received again keeps the selected character")
{
    using Ids = std::vector<int32_t>;
    // The same list keeps the selection, and a moved character is followed to its new place.
    CHECK(CharList::reselect({7, 8, 9}, 1, {7, 8, 9}) == 1);
    CHECK(CharList::reselect({7, 8, 9}, 2, {9, 7, 8}) == 0);
    CHECK(CharList::reselect({7, 8, 9}, 0, {8, 9, 7}) == 2);
    // A selected character that is gone keeps its index while in range, else the first is selected.
    CHECK(CharList::reselect({7, 8, 9}, 1, {7, 5, 9}) == 1);
    CHECK(CharList::reselect({7, 8, 9}, 2, {7, 8}) == 0);
    CHECK(CharList::reselect({7, 8, 9}, 0, Ids{}) == 0);
    // Without a previous list (a new screen), the saved index applies while in range.
    CHECK(CharList::reselect(Ids{}, 1, {7, 8}) == 1);
    CHECK(CharList::reselect(Ids{}, 2, {7, 8}) == 0);
    CHECK(CharList::reselect(Ids{}, 255, {7, 8}) == 0);
    CHECK(CharList::reselect(Ids{}, 0, Ids{}) == 0);
    // An out-of-range selection (none) on the old list does not match any character.
    CHECK(CharList::reselect({7, 8}, 2, {7, 8, 9}) == 2);
    CHECK(CharList::reselect({7, 8}, 5, {7, 8, 9}) == 0);
}

TEST_CASE("Draw transforms map scene coordinates and cull with the inverse")
{
    const ScreenTransform identity;
    CHECK(identity.inverse(WIDE) == WIDE);
    const ScreenTransform half{0.5f, 10, -5};
    CHECK(half.apply_x(20) == 20);
    CHECK(half.apply_y(-10) == -10);
    const Rect scene = half.inverse({0, 100, -10, 90});
    CHECK(scene == Rect(-20, 180, -10, 190));
    // Rounded outward: a fractional edge still covers the screen.
    const ScreenTransform third{3.0f, 1, 0};
    const Rect covered = third.inverse({0, 10, 0, 10});
    CHECK(third.apply_x(covered.l()) <= 0);
    CHECK(third.apply_x(covered.r()) >= 10);
}

TEST_CASE("Prefetch ranges map to the LazyFS chunks that hold them")
{
    constexpr uint64_t CHUNK = MapPrefetch::CHUNK_SIZE;
    const nl::bitmap art(nullptr, 5000, 10, 20);
    CHECK(MapPrefetch::range(art) == MapPrefetch::Range{5004, 800});

    CHECK(MapPrefetch::chunks({}).empty());
    CHECK(MapPrefetch::chunks({{100, 0}}).empty());
    CHECK(MapPrefetch::chunks({{0, 1}}) == std::vector<uint32_t>{0});
    CHECK(MapPrefetch::chunks({{CHUNK - 1, 1}}) == std::vector<uint32_t>{0});
    CHECK(MapPrefetch::chunks({{CHUNK - 1, 2}}) == std::vector<uint32_t>{0, 1});
    CHECK(MapPrefetch::chunks({{CHUNK, CHUNK}}) == std::vector<uint32_t>{1});
    CHECK(MapPrefetch::chunks({{CHUNK / 2, 2 * CHUNK}}) == std::vector<uint32_t>{0, 1, 2});
    // Shared tiles and objects request each chunk once, in order.
    CHECK(MapPrefetch::chunks({{5 * CHUNK, 10}, {CHUNK, 10}, {5 * CHUNK + 1, 10}}) == std::vector<uint32_t>{1, 5});
    CHECK(MapPrefetch::chunks({{0, 10}}, 4) == std::vector<uint32_t>{0, 1, 2});

    MapPrefetch idle;
    idle.update();
    CHECK(idle.get_map() == -1);
    CHECK(idle.get_percent() == -1);
    CHECK_FALSE(idle.walked());
}

TEST_CASE("Settings survive a save and load round trip without passwords")
{
    auto& config = Configuration::get();
    Setting<SaveLogin>::get().save(true);
    Setting<DefaultAccount>::get().save("hero");
    Setting<DefaultChannel>::get().save(3);
    Setting<LastTown>::get().save(2);
    Setting<PosINV>::get().save({12, -4});
    const std::string text = config.serialize();

    Setting<SaveLogin>::get().save(false);
    Setting<DefaultAccount>::get().save("other");
    Setting<DefaultChannel>::get().save(0);
    Setting<LastTown>::get().save(255);
    Setting<PosINV>::get().save({0, 0});
    config.parse(text);
    CHECK(Setting<SaveLogin>::get().load());
    CHECK(Setting<DefaultAccount>::get().load() == "hero");
    CHECK(Setting<DefaultChannel>::get().load() == 3);
    CHECK(Setting<LastTown>::get().load() == 2);
    CHECK(Setting<PosINV>::get().load() == Point<int16_t>(12, -4));
    CHECK(config.serialize() == text);

    // Malformed, unknown and empty entries leave values alone.
    config.parse("garbage\n= 7\nChannel =\nUnknown = 9\nLastTown = 4\nAccount = \n");
    CHECK(Setting<DefaultChannel>::get().load() == 3);
    CHECK(Setting<LastTown>::get().load() == 4);
    CHECK(Setting<DefaultAccount>::get().load() == "hero");
    config.parse("");
    CHECK(config.serialize().find("LastTown = 4\n") != std::string::npos);

    // An unregistered setting falls back to its default without an empty line or a crash.
    CHECK(Setting<Unregistered>::get().load() == "fallback");
    CHECK(("\n" + config.serialize()).find("\n = ") == std::string::npos);
    config.parse("Unregistered = 9\n = 1\n");
    CHECK(Setting<Unregistered>::get().load() == "fallback");

    // No setting stores a password.
    std::string lower = text;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
    CHECK(lower.find("pass") == std::string::npos);
    CHECK(lower.find("pic") == std::string::npos);
}

namespace
{
    CharCreateLayout creation(const Rect& canvas, const Rect* usable = nullptr)
    {
        return CharCreateLayout::compute(canvas, usable ? *usable : canvas, canvas.t() + 0.7f * canvas.height());
    }

    // The card 250 u wide pinned 8 u from the right and top, Create 250 x 34 u under it, rows inside the card,
    // and the preview's block centred left of the card inside usable.
    void check_creation(const CharCreateLayout& result, const Rect& usable)
    {
        const double u = result.unit;
        CHECK(std::abs(result.card.r() - (usable.r() - 8 * u)) <= 1);
        CHECK(std::abs(result.card.t() - (usable.t() + 8 * u)) <= 1);
        CHECK(std::abs(result.card.width() - 250 * u) <= 1);
        CHECK(std::abs(result.create.width() - 250 * u) <= 1);
        CHECK(std::abs(result.create.height() - 34 * u) <= 1);
        CHECK(std::abs(result.create.b() - (usable.b() - 8 * u)) <= 1);
        CHECK(result.create.r() == result.card.r());
        CHECK(result.card.b() < result.create.t());
        CHECK(inside(result.card, result.heading));
        CHECK(inside(result.heading, result.random));
        CHECK(inside(result.heading, result.reset));
        CHECK(result.random.r() < result.reset.l());
        for (size_t row = 0; row < CharCreateLayout::ROWS; ++row)
        {
            CAPTURE(row);
            const Rect& bounds = result.rows[row];
            CHECK(inside(result.card, bounds));
            CHECK(bounds.t() >= result.heading.b());
            if (row + 1 < CharCreateLayout::ROWS) CHECK(bounds.b() < result.rows[row + 1].t());
            if (row < CharCreateLayout::SWATCH_ROWS)
                for (size_t i = 0; i < 8; ++i)
                    CHECK(inside(bounds, result.swatch(row, i)));
            else
            {
                CHECK(inside(bounds, result.arrow(row, false)));
                CHECK(inside(bounds, result.arrow(row, true)));
                CHECK(result.arrow(row, false).r() < result.arrow(row, true).l());
                CHECK(result.item(row).r() < result.arrow(row, false).l());
                CHECK(result.item(row).width() > 100 * u);
            }
        }

        const double left = usable.l() + 8 * u, right = result.card.l() - 8 * u;
        CHECK(std::abs(result.preview_x - (left + right) / 2) <= 1);
        CHECK(std::abs((result.shadow.l() + result.shadow.r()) / 2.0 - result.preview_x) <= 1);
        CHECK(std::abs((result.male.r() + result.female.l()) / 2.0 - result.preview_x) <= 1);
        CHECK(result.male.r() < result.female.l());
        CHECK(std::abs((result.name.l() + result.name.r()) / 2.0 - result.preview_x) <= 1);
        CHECK(result.name.t() > result.male.b());
        CHECK(result.error.t() >= result.name.b());
        for (const Rect& rect : {result.male, result.female, result.name, result.error})
        {
            CHECK(inside(usable, rect));
            CHECK(rect.r() < result.card.l());
        }
        CHECK(inside(usable, result.back));
        CHECK(result.title.l() > result.back.r());
    }

    // MakeCharInfo-like lists: female tops have one more option and females have no hair colours.
    CharCreateOptions sample_options()
    {
        using C = CharCreateOptions;
        CharCreateOptions options;
        const std::pair<C::Category, std::vector<int32_t>> male[] = {{C::SKIN, {0, 1, 2, 3}},
            {C::HAIR_COLOR, {0, 7, 3, 2}}, {C::FACE, {20000, 20001, 20002}}, {C::HAIR, {30030, 30020, 30000}},
            {C::TOP, {1040002, 1040006, 1040010}}, {C::BOTTOM, {1060002, 1060006}},
            {C::SHOES, {1072001, 1072005, 1072037, 1072038}}, {C::WEAPON, {1302000, 1322005, 1312004}}};
        for (const auto& [category, ids] : male)
            for (int32_t id : ids)
            {
                options.add(false, category, id);
                if (category != C::HAIR_COLOR)
                    options.add(true, category, category == C::FACE ? id + 1000 : id);
            }
        options.add(true, C::TOP, 1041011);
        return options;
    }
}

TEST_CASE("Character creation lays out its card and preview at 640 x 360 u")
{
    const auto result = creation(WIDE);
    CHECK(result.unit == 1.25);
    check_creation(result, WIDE);
    // The card hugs its rows: 9 + 14 + 2 x (5 + 16) + 6 x (5 + 18) + 9 = 212 u.
    CHECK(result.card == Rect(478, 790, 0, 265));
    CHECK(result.create == Rect(478, 790, 388, 430));
    // The preview stands on the ground at 70 %, centred between 8 u and the card's 8 u margin.
    CHECK(result.ground == 305);
    CHECK(result.preview_x == 239);
    CHECK(result.shadow == Rect(204, 274, 300, 310));
    CHECK(result.male.t() == 313);
    CHECK(std::abs(result.name.width() - 150 * 1.25) <= 1);
}

TEST_CASE("Character creation keeps the card on 4:3, 21:9, a phone and inside safe-area insets")
{
    for (const Rect& canvas : {IPAD, ULTRA, PHONE, screen(640, 360), screen(1434, 600)})
    {
        CAPTURE(canvas.width());
        CAPTURE(canvas.height());
        const auto result = creation(canvas);
        check_creation(result, canvas);
        // The card keeps its height; extra width goes to the scene.
        CHECK(std::abs(result.card.height() - 212 * result.unit) <= 2);
    }
    CHECK(creation(ULTRA).preview_x > creation(WIDE).preview_x);

    // A notched phone: 47 px insets left and right and a 21 px home indicator.
    const Rect usable(47, 663, -10, 369);
    const auto inset = creation(PHONE, &usable);
    check_creation(inset, usable);
}

namespace
{
    // The keyboard bar on a w x h CSS px phone whose keyboard leaves visible CSS px, with 47 px side insets.
    KeyboardBar keyboard_bar(double w, double h, double visible, double button, bool error, Rect& usable)
    {
        Constants::set_viewport_metrics(w, h, 1);
        Constants::set_usable_ui(47, 0, w - 47, visible, true, false, true);
        usable = Constants::usable_ui();
        const auto screen = Constants::screen_ui();
        return KeyboardBar::compute(screen, usable, Constants::ui_zoom_for(screen.width(), screen.height()), button,
            error);
    }
}

TEST_CASE("The keyboard bar docks a field and its button at usable's bottom on every phone")
{
    for (const auto& size : {std::pair{568.0, 320.0}, std::pair{667.0, 375.0}, std::pair{844.0, 390.0},
        std::pair{932.0, 430.0}})
        for (bool error : {false, true})
            for (double button : {80.0, 120.0})
            {
                CAPTURE(size.first);
                CAPTURE(error);
                CAPTURE(button);
                // The keyboard covers 60 % of the height.
                Rect usable;
                const auto bar = keyboard_bar(size.first, size.second, 0.4 * size.second, button, error, usable);
                const auto screen = Constants::screen_ui();
                const double u = Constants::ui_zoom_for(screen.width(), screen.height());
                REQUIRE(bar.shown());
                CHECK(bar.bar.b() == usable.b());
                CHECK(bar.bar.l() == screen.l());
                CHECK(bar.bar.r() == screen.r());
                CHECK(bar.bar.t() > usable.t());
                for (const Rect& rect : {bar.field, bar.button})
                {
                    CHECK(inside(usable, rect));
                    CHECK(inside(bar.bar, rect));
                    CHECK(std::abs(rect.height() - 24 * u) <= 1);
                }
                CHECK(std::abs(bar.button.width() - button * u) <= 1);
                CHECK(bar.field.r() < bar.button.l());
                CHECK(bar.field.t() == bar.button.t());
                CHECK(std::abs(bar.field.b() - (usable.b() - 6 * u)) <= 1);
                // The content keeps to 400 u, centred in usable.
                CHECK(bar.button.r() - bar.field.l() <= std::lround(400 * u) + 1);
                CHECK(std::abs((bar.field.l() + bar.button.r()) - (usable.l() + usable.r())) <= 2);
                CHECK(bar.error.empty() != error);
                if (error)
                {
                    CHECK(inside(bar.bar, bar.error));
                    CHECK(bar.error.b() < bar.field.t());
                    CHECK(bar.error.l() == bar.field.l());
                }
                CHECK(std::abs(bar.bar.height() - (error ? 49 : 36) * u) <= 1);
            }
}

TEST_CASE("The keyboard bar keeps its field row above the keyboard on a very short or narrow area")
{
    // 10 CSS px above the keyboard: the field row still ends 6 u above it and the bar grows upwards.
    Rect usable;
    const auto tiny = keyboard_bar(568, 320, 10, 120, true, usable);
    const double u = tiny.field.height() / 24.0;
    CHECK(std::abs(tiny.field.b() - (usable.b() - 6 * u)) <= 1);
    CHECK(tiny.bar.b() == usable.b());
    CHECK(tiny.bar.t() < usable.t());
    CHECK(tiny.error.b() < tiny.field.t());

    // Narrower than the 400 u content: the content fills usable less 6 u each side.
    const Rect screen(0, 300, -10, 390), narrow(20, 280, 0, 200);
    const auto bar = KeyboardBar::compute(screen, narrow, 1.0, 80, false);
    CHECK(bar.field.l() == 26);
    CHECK(bar.button.r() == 274);
    CHECK(bar.field.r() == 274 - 80 - 6);
    CHECK(bar.bar == Rect(0, 300, 164, 200));
    CHECK_FALSE(KeyboardBar{}.shown());
}

TEST_CASE("Creation options cycle and wrap at both ends of every list for each gender")
{
    auto options = sample_options();
    for (bool female : {false, true})
    {
        CAPTURE(female);
        options.set_female(female);
        options.reset();
        for (size_t c = 0; c < CharCreateOptions::COUNT; ++c)
        {
            const auto category = static_cast<CharCreateOptions::Category>(c);
            CAPTURE(c);
            const size_t size = options.options(category).size();
            if (size == 0)
            {
                // No options: cycling stays put and the id is 0.
                options.cycle(category, 1);
                options.cycle(category, -1);
                CHECK(options.selected(category) == 0);
                CHECK(options.id(category) == 0);
                continue;
            }
            options.cycle(category, -1);
            CHECK(options.selected(category) == size - 1);
            CHECK(options.id(category) == options.options(category).back());
            options.cycle(category, 1);
            CHECK(options.selected(category) == 0);
            CHECK(options.id(category) == options.options(category).front());
            options.cycle(category, static_cast<int>(size));
            CHECK(options.selected(category) == 0);
            options.cycle(category, -static_cast<int>(3 * size + 1));
            CHECK(options.selected(category) == size - 1);
            options.cycle(category, 0);
            CHECK(options.selected(category) == size - 1);
        }
    }
    CHECK(options.options(CharCreateOptions::HAIR_COLOR).empty());
    CHECK(options.options(CharCreateOptions::TOP).size() == 4);
}

TEST_CASE("Switching gender keeps each selection, wrapped into the other lists")
{
    auto options = sample_options();
    options.cycle(CharCreateOptions::TOP, 2);
    options.cycle(CharCreateOptions::SKIN, 3);
    options.set_female(true);
    CHECK(options.is_female());
    CHECK(options.selected(CharCreateOptions::TOP) == 2);
    CHECK(options.selected(CharCreateOptions::SKIN) == 3);
    CHECK(options.id(CharCreateOptions::FACE) == 21000);
    options.cycle(CharCreateOptions::TOP, 1);
    CHECK(options.id(CharCreateOptions::TOP) == 1041011);
    // Index 3 has no male top: it wraps to the first.
    options.set_female(false);
    CHECK(options.selected(CharCreateOptions::TOP) == 0);
    CHECK(options.id(CharCreateOptions::FACE) == 20000);
}

TEST_CASE("Random picks valid options and Reset returns to the first")
{
    auto options = sample_options();
    for (bool female : {false, true})
    {
        options.set_female(female);
        // Rolls at, past and below the end of each list stay inside it.
        for (size_t roll : {size_t{0}, size_t{1}, size_t{3}, size_t{4}, size_t{1000}})
        {
            CAPTURE(roll);
            options.randomize([roll](size_t) { return roll; });
            for (size_t c = 0; c < CharCreateOptions::COUNT; ++c)
            {
                const auto category = static_cast<CharCreateOptions::Category>(c);
                const auto& ids = options.options(category);
                if (ids.empty()) CHECK(options.selected(category) == 0);
                else CHECK(options.selected(category) == std::min(roll, ids.size() - 1));
            }
        }
        // Each roll sees its list's size; empty lists are not rolled.
        std::vector<size_t> sizes;
        options.randomize([&sizes](size_t size) { sizes.push_back(size); return size - 1; });
        CHECK(sizes.size() == (female ? 7u : 8u));
        options.reset();
        for (size_t c = 0; c < CharCreateOptions::COUNT; ++c)
            CHECK(options.selected(static_cast<CharCreateOptions::Category>(c)) == 0);
        CHECK(options.is_female() == female);
    }
}

TEST_CASE("MakeCharInfo list numbers map to the card's categories")
{
    using C = CharCreateOptions;
    const C::Category expected[] = {C::FACE, C::HAIR, C::HAIR_COLOR, C::SKIN, C::TOP, C::BOTTOM, C::SHOES, C::WEAPON};
    for (int number = 0; number < 8; ++number)
        CHECK(C::from_info(number) == expected[number]);
    for (int number : {-1, 8, 99})
        CHECK(C::from_info(number) == C::COUNT);
    // Unknown lists are dropped.
    CharCreateOptions options;
    options.add(false, C::COUNT, 5);
    for (size_t c = 0; c < C::COUNT; ++c)
        CHECK(options.options(static_cast<C::Category>(c)).empty());
}

TEST_CASE("Character names need 4 to 12 letters or digits")
{
    using E = CharCreateOptions::NameError;
    const std::pair<std::string, E> cases[] = {
        {"", E::EMPTY}, {"a", E::SHORT}, {"abc", E::SHORT}, {"abcd", E::NONE}, {"Kitty123", E::NONE},
        {"abcdefghijkl", E::NONE}, {"abcdefghijklm", E::LONG}, {std::string(40, 'x'), E::LONG},
        {"ab cd", E::CHARACTERS}, {" abcd", E::CHARACTERS}, {"abc!", E::CHARACTERS}, {"abc_d", E::CHARACTERS},
        {"ab\tcd", E::CHARACTERS}, {"caf\xC3\xA9s", E::CHARACTERS}, {"1234", E::NONE}};
    for (const auto& entry : cases)
    {
        CAPTURE(entry.first);
        CHECK(CharCreateOptions::check_name(entry.first) == entry.second);
    }
}
