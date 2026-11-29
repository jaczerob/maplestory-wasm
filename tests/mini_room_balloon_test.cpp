#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Tests mark the typed field active and read the pending visit.
#define private public
#include "client/Net/TypedField.h"
#undef private
#include "client/Gameplay/Stage.h"
#include "client/IO/Components/UIIcons.h"
#include "client/IO/Components/UIStyle.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/MiniGame.h"
#include "client/Net/MiniRoom.h"
#include "client/Net/PlayerShop.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;
using Kind = MapMiniRooms::Kind;

namespace
{
    constexpr int32_t OWNER = 7, OTHER = 8, AWAY = 9;
    constexpr Point<int16_t> OWNER_FEET{100, 300}, OTHER_FEET{400, 300}, VIEW{50, 20};

    std::vector<ClientEnvelope> commands;
    std::vector<std::pair<Text::Color, std::string>> statuses;
    uint64_t next_sequence = 0;
    bool send_ok = true;
    MapMiniRooms* stage_rooms = nullptr;
    // Owners whose game or shop password prompt opened (mini_game_test and player_shop_room_test cover the prompts).
    std::vector<int32_t> password_prompts, shop_prompts;
    // Where the merchants' employee animations were drawn, and how often they were updated.
    std::vector<Point<int16_t>> employee_draws;
    int employee_updates = 0;
}

namespace nl::nx
{
    node item;
}

// The seam's real builders, results and balloon handlers run against a doubled socket, status line and stage.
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
            commands.push_back(cmd);
            return send_ok ? ++next_sequence : 0;
        }
    }

    void messaging::show_status(Text::Color color, const std::string& message) { statuses.emplace_back(color, message); }
    void mini_game::prompt_password(int32_t owner_id) { password_prompts.push_back(owner_id); }
    void player_shop::prompt_password(int32_t owner_id) { shop_prompts.push_back(owner_id); }

    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }

    MapMiniRooms& Stage::get_minirooms() { return *stage_rooms; }

    Animation::Animation(nl::node) {}
    bool Animation::update()
    {
        ++employee_updates;
        return false;
    }
    void Animation::draw(const DrawArgument& args, float) const { employee_draws.push_back(args.getpos()); }
}

namespace
{
    struct Fixture
    {
        test_support::HudFixture hud;
        MapMiniRooms rooms;

        Fixture()
        {
            commands.clear();
            statuses.clear();
            next_sequence = 0;
            send_ok = true;
            stage_rooms = &rooms;
            password_prompts.clear();
            shop_prompts.clear();
            employee_draws.clear();
            employee_updates = 0;
            auto& field = TypedField::get();
            field.active_ = true;
            field.visit_ = 0;
        }
    };

    // OWNER and OTHER stand in the field; AWAY does not.
    std::optional<Point<int16_t>> feet(int32_t cid)
    {
        if (cid == OWNER) return OWNER_FEET;
        if (cid == OTHER) return OTHER_FEET;
        return std::nullopt;
    }

    MapMiniRooms::Room room(Kind kind, std::string title = "Bargains")
    {
        MapMiniRooms::Room r{kind, std::move(title)};
        r.seated = 1;
        return r;
    }

    Point<int16_t> anchor(Point<int16_t> world) { return world + VIEW - Point<int16_t>(0, MapMiniRooms::HEAD); }

    std::vector<test_support::RgbaDraw> draws_of(const std::function<void()>& draw)
    {
        const auto saved = test_support::rgba_draws;
        test_support::rgba_draws.clear();
        draw();
        auto drawn = test_support::rgba_draws;
        test_support::rgba_draws = saved;
        return drawn;
    }

    bool same(const std::vector<test_support::RgbaDraw>& a, const std::vector<test_support::RgbaDraw>& b)
    {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
            return x.id == y.id && x.bounds == y.bounds && x.color.r() == y.color.r() && x.color.g() == y.color.g() &&
                   x.color.b() == y.color.b() && x.color.a() == y.color.a();
        });
    }

    std::vector<std::string> drawn_rooms(const MapMiniRooms& rooms)
    {
        test_support::HudFixture::reset();
        rooms.draw(VIEW, feet);
        return test_support::drawn_text;
    }

    kitty_game_v1_PlayerShopBalloon shop_balloon(kitty_game_v1_PlayerShopKind kind, uint32_t visitors = 1)
    {
        kitty_game_v1_PlayerShopBalloon b{};
        b.kind = kind;
        b.title = const_cast<char*>("Bargains");
        b.owner_name = const_cast<char*>("Player");
        b.permit_item_id = kind == kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT ? 5030000 : 5140000;
        b.visitors = visitors;
        return b;
    }

    kitty_game_v1_MiniGameBalloon game_balloon(kitty_game_v1_MiniGameKind kind)
    {
        kitty_game_v1_MiniGameBalloon b{};
        b.kind = kind;
        b.title = const_cast<char*>("Omok room");
        b.occupants = 1;
        return b;
    }

    kitty_game_v1_PlayerShopBalloonChanged shop_change(int32_t owner, const kitty_game_v1_PlayerShopBalloon* balloon)
    {
        kitty_game_v1_PlayerShopBalloonChanged c{};
        c.owner_id = owner;
        if (balloon) {
            c.has_balloon = true;
            c.balloon = *balloon;
        }
        return c;
    }

    kitty_game_v1_MiniGameBalloonChanged game_change(int32_t owner, const kitty_game_v1_MiniGameBalloon* balloon)
    {
        kitty_game_v1_MiniGameBalloonChanged c{};
        c.owner_id = owner;
        if (balloon) {
            c.has_balloon = true;
            c.balloon = *balloon;
        }
        return c;
    }

    const auto SHOP = kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_PLAYER_SHOP;
    const auto MERCHANT = kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT;
    const auto OMOK = kitty_game_v1_MiniGameKind_MINI_GAME_KIND_OMOK;
    const auto CARDS = kitty_game_v1_MiniGameKind_MINI_GAME_KIND_MATCH_CARDS;
}

TEST_CASE_FIXTURE(Fixture, "A balloon is a dark card above its anchor with the title over the detail")
{
    const MiniRoomBalloon balloon("Bargains", "Shop 1/3", false);
    constexpr Point<int16_t> at{300, 200};
    // Text doubles are 6 px a character and 12 px a line: 48 + 2 * 5 wide, 12 + 2 + 12 + 2 * 5 high.
    const Rectangle<int16_t> area{271, 329, 164, 200};
    CHECK(balloon.bounds(at) == area);
    const auto drawn = draws_of([&] { balloon.draw(at); });
    CHECK(same(drawn, draws_of([&] { UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, UIStyle::HUD_STRONG); })));
    CHECK(test_support::drawn_text == std::vector<std::string>{"Bargains", "Shop 1/3"});
    CHECK(test_support::text_positions == std::vector<Point<int16_t>>{{276, 169}, {300, 183}});
}

TEST_CASE_FIXTURE(Fixture, "A locked balloon draws the lock before its title and widens for it")
{
    const MiniRoomBalloon balloon("Omok room", "Omok 1/2", true);
    constexpr Point<int16_t> at{300, 200};
    // Heading 54 + 10 + 3 = 67 is wider than the 48 px detail.
    const Rectangle<int16_t> area{262, 339, 164, 200}, lock{267, 277, 170, 180};
    CHECK(balloon.bounds(at) == area);
    const auto expected = draws_of([&] {
        UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, UIStyle::HUD_STRONG);
        UIIcons::draw_glyph_in(UIIcons::Glyph::LOCK, lock, UIStyle::SELECTED);
    });
    CHECK(same(draws_of([&] { balloon.draw(at); }), expected));
    CHECK(test_support::text_positions.front() == Point<int16_t>(280, 169));

    const MiniRoomBalloon open("Omok room", "Omok 1/2", false);
    CHECK(open.bounds(at).width() == 54 + 2 * MiniRoomBalloon::PADDING);
    const auto plain = draws_of([&] { open.draw(at); });
    CHECK(same(plain, draws_of([&] { UIStyle::draw_rounded(open.bounds(at), UIStyle::CARD_RADIUS, UIStyle::HUD_STRONG); })));
}

TEST_CASE("The detail line names the kind, the seats taken and a round in progress")
{
    auto r = room(MapMiniRooms::PLAYER_SHOP);
    CHECK(MapMiniRooms::detail(r) == "Shop 1/3");
    r.kind = MapMiniRooms::HIRED_MERCHANT;
    r.seated = 0;
    CHECK(MapMiniRooms::detail(r) == "Merchant 0/3");
    r.seated = 3;
    CHECK(MapMiniRooms::detail(r) == "Merchant 3/3");
    r.kind = MapMiniRooms::OMOK;
    r.seated = 2;
    r.started = true;
    CHECK(MapMiniRooms::detail(r) == "Omok 2/2 playing");
    r.kind = MapMiniRooms::MATCH_CARDS;
    r.seated = 1;
    r.started = false;
    CHECK(MapMiniRooms::detail(r) == "Match Cards 1/2");
    CHECK(MapMiniRooms::seats(MapMiniRooms::PLAYER_SHOP) == 3);
    CHECK(MapMiniRooms::seats(MapMiniRooms::OMOK) == 2);
    CHECK_FALSE(MapMiniRooms::game(MapMiniRooms::HIRED_MERCHANT));
    CHECK(MapMiniRooms::game(MapMiniRooms::MATCH_CARDS));
}

TEST_CASE_FIXTURE(Fixture, "An empty layer draws and finds nothing")
{
    CHECK(drawn_rooms(rooms).empty());
    CHECK(test_support::rgba_draws.empty());
    CHECK_FALSE(rooms.find(anchor(OWNER_FEET) - Point<int16_t>(0, 5), VIEW, feet));
    CHECK(rooms.get(OWNER, false) == nullptr);
}

TEST_CASE_FIXTURE(Fixture, "A balloon follows its owner and is clickable over its whole area only")
{
    rooms.set(OWNER, room(MapMiniRooms::PLAYER_SHOP));
    CHECK(drawn_rooms(rooms) == std::vector<std::string>{"Bargains", "Shop 1/3"});
    const auto area = MiniRoomBalloon("Bargains", "Shop 1/3", false).bounds(anchor(OWNER_FEET));
    for (const auto& inside : {area.getlt(), area.getrb(), Point<int16_t>(area.l(), area.b()),
             Point<int16_t>(area.get_horizontal().center(), area.get_vertical().center())}) {
        const auto hit = rooms.find(inside, VIEW, feet);
        REQUIRE(hit);
        CHECK(hit->owner == OWNER);
        CHECK(hit->kind == MapMiniRooms::PLAYER_SHOP);
    }
    for (const auto& outside : {area.getlt() - Point<int16_t>(1, 0), area.getlt() - Point<int16_t>(0, 1),
             area.getrb() + Point<int16_t>(1, 0), area.getrb() + Point<int16_t>(0, 1)})
        CHECK_FALSE(rooms.find(outside, VIEW, feet));
    // The owner's feet and the old spot do not hold the balloon.
    CHECK_FALSE(rooms.find(OWNER_FEET + VIEW, VIEW, feet));
}

TEST_CASE_FIXTURE(Fixture, "An absent owner's balloon is kept but neither drawn nor clickable")
{
    rooms.set(AWAY, room(MapMiniRooms::OMOK));
    CHECK(rooms.get(AWAY, true) != nullptr);
    CHECK(drawn_rooms(rooms).empty());
    for (int16_t x = 0; x < 800; x += 4)
        for (int16_t y = 0; y < 600; y += 4) REQUIRE_FALSE(rooms.find({x, y}, VIEW, feet));
}

TEST_CASE_FIXTURE(Fixture, "A hired merchant stays at its position whether or not its owner is here")
{
    for (const int32_t owner : {OWNER, AWAY}) {
        CAPTURE(owner);
        MapMiniRooms layer;
        auto merchant = room(MapMiniRooms::HIRED_MERCHANT, "Robot");
        merchant.position = Point<int16_t>(-120, 35);
        layer.set(owner, merchant);
        CHECK(drawn_rooms(layer) == std::vector<std::string>{"Robot", "Merchant 1/3"});
        const auto hit = layer.find(anchor({-120, 35}) - Point<int16_t>(0, 3), VIEW, feet);
        REQUIRE(hit);
        CHECK(hit->owner == owner);
        CHECK(hit->kind == MapMiniRooms::HIRED_MERCHANT);
        CHECK_FALSE(layer.find(anchor(OWNER_FEET) - Point<int16_t>(0, 3), VIEW, feet));
    }
}

TEST_CASE_FIXTURE(Fixture, "A hired merchant draws its employee at its position with the owner's name tag")
{
    auto merchant = room(MapMiniRooms::HIRED_MERCHANT, "Robot");
    merchant.position = Point<int16_t>(-120, 35);
    merchant.permit = 5030000;
    merchant.owner_name = "Player";
    rooms.set(AWAY, merchant);
    rooms.set(OWNER, room(MapMiniRooms::PLAYER_SHOP));
    rooms.set(OTHER, room(MapMiniRooms::OMOK));
    const Point<int16_t> feet_on_screen = Point<int16_t>(-120, 35) + VIEW;
    const auto drawn = drawn_rooms(rooms);
    CHECK(employee_draws == std::vector<Point<int16_t>>{feet_on_screen});
    CHECK(std::count(drawn.begin(), drawn.end(), "Player") == 1);
    const auto tag = std::find(drawn.begin(), drawn.end(), "Player") - drawn.begin();
    CHECK(test_support::text_positions[tag] == feet_on_screen);
    // The name tag is not a click target; the balloon above it is.
    CHECK_FALSE(rooms.find(feet_on_screen + Point<int16_t>(0, 4), VIEW, feet));

    // Only merchants animate; a nameless merchant draws no tag, one without a position draws nothing.
    rooms.update();
    CHECK(employee_updates == 1);
    merchant.owner_name.clear();
    rooms.set(AWAY, merchant);
    employee_draws.clear();
    CHECK(drawn_rooms(rooms).size() == 6);
    CHECK(employee_draws.size() == 1);
    merchant.position.reset();
    rooms.set(AWAY, merchant);
    employee_draws.clear();
    CHECK(drawn_rooms(rooms).size() == 4);
    CHECK(employee_draws.empty());
    rooms.clear();
    rooms.update();
    CHECK(employee_updates == 1);
}

TEST_CASE_FIXTURE(Fixture, "A new balloon for the same owner and family replaces the old one")
{
    rooms.set(OWNER, room(MapMiniRooms::OMOK, "Omok room"));
    auto full = room(MapMiniRooms::OMOK, "Omok room");
    full.seated = 2;
    full.started = true;
    rooms.set(OWNER, full);
    CHECK(drawn_rooms(rooms) == std::vector<std::string>{"Omok room", "Omok 2/2 playing"});
    // A Match Cards room replaces the Omok one: an owner holds one game.
    rooms.set(OWNER, room(MapMiniRooms::MATCH_CARDS, "Cards"));
    CHECK(drawn_rooms(rooms) == std::vector<std::string>{"Cards", "Match Cards 1/2"});
    CHECK(rooms.get(OWNER, true)->kind == MapMiniRooms::MATCH_CARDS);
}

TEST_CASE_FIXTURE(Fixture, "Shop and game balloons of one owner are removed independently, and clear removes all")
{
    auto merchant = room(MapMiniRooms::HIRED_MERCHANT, "Robot");
    merchant.position = Point<int16_t>(-120, 35);
    rooms.set(OWNER, merchant);
    rooms.set(OWNER, room(MapMiniRooms::OMOK, "Omok room"));
    rooms.set(OTHER, room(MapMiniRooms::PLAYER_SHOP));
    CHECK(drawn_rooms(rooms).size() == 6);

    rooms.remove(OWNER, true);
    CHECK(rooms.get(OWNER, true) == nullptr);
    CHECK(rooms.get(OWNER, false) != nullptr);
    CHECK(rooms.get(OTHER, false) != nullptr);
    // Removing what is not shown changes nothing.
    rooms.remove(OWNER, true);
    rooms.remove(AWAY, false);
    rooms.remove(OTHER, true);
    CHECK(drawn_rooms(rooms).size() == 4);

    rooms.remove(OWNER, false);
    CHECK(drawn_rooms(rooms) == std::vector<std::string>{"Bargains", "Shop 1/3"});
    rooms.clear();
    CHECK(drawn_rooms(rooms).empty());
    CHECK(rooms.get(OTHER, false) == nullptr);
}

TEST_CASE("Wire shop balloons become player shop and merchant rooms")
{
    const auto shop = mini_room::room(shop_balloon(SHOP, 3));
    REQUIRE(shop);
    CHECK(shop->kind == MapMiniRooms::PLAYER_SHOP);
    CHECK(shop->title == "Bargains");
    CHECK(shop->seated == 3);
    CHECK_FALSE(shop->locked);
    CHECK_FALSE(shop->position);

    auto with_position = shop_balloon(SHOP);
    with_position.has_position = true; // A player shop follows its owner; a stray position is ignored.
    CHECK_FALSE(mini_room::room(with_position)->position);

    auto robot = shop_balloon(MERCHANT, 0);
    robot.has_position = true;
    robot.position.x = -120;
    robot.position.y = 35;
    const auto merchant = mini_room::room(robot);
    REQUIRE(merchant);
    CHECK(merchant->kind == MapMiniRooms::HIRED_MERCHANT);
    CHECK(*merchant->position == Point<int16_t>(-120, 35));
    CHECK(merchant->seated == 0);
    CHECK(merchant->permit == 5030000);
    CHECK(merchant->owner_name == "Player");
    CHECK(shop->owner_name.empty()); // A player shop's owner draws its own name.
    robot.owner_name = nullptr;
    CHECK(mini_room::room(robot)->owner_name.empty());

    CHECK_FALSE(mini_room::room(shop_balloon(MERCHANT)));
    CHECK_FALSE(mini_room::room(shop_balloon(kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_UNSPECIFIED)));
    CHECK_FALSE(mini_room::room(shop_balloon(static_cast<kitty_game_v1_PlayerShopKind>(9))));
    auto untitled = shop_balloon(SHOP);
    untitled.title = nullptr;
    CHECK(mini_room::room(untitled)->title.empty());

    auto secret = shop_balloon(SHOP);
    secret.password_protected = true;
    CHECK(mini_room::room(secret)->locked);
}

TEST_CASE("Wire game balloons become Omok and Match Cards rooms")
{
    auto locked = game_balloon(OMOK);
    locked.password_protected = true;
    locked.occupants = 2;
    locked.started = true;
    locked.piece = 3;
    const auto omok = mini_room::room(locked);
    REQUIRE(omok);
    CHECK(omok->kind == MapMiniRooms::OMOK);
    CHECK(omok->title == "Omok room");
    CHECK(omok->locked);
    CHECK(omok->started);
    CHECK(omok->seated == 2);
    CHECK_FALSE(omok->position);

    const auto cards = mini_room::room(game_balloon(CARDS));
    REQUIRE(cards);
    CHECK(cards->kind == MapMiniRooms::MATCH_CARDS);
    CHECK_FALSE(cards->locked);
    CHECK_FALSE(cards->started);
    CHECK(cards->seated == 1);

    CHECK_FALSE(mini_room::room(game_balloon(kitty_game_v1_MiniGameKind_MINI_GAME_KIND_UNSPECIFIED)));
    CHECK_FALSE(mini_room::room(game_balloon(static_cast<kitty_game_v1_MiniGameKind>(7))));
}

TEST_CASE_FIXTURE(Fixture, "Balloon events show, update and remove an owner's balloon in the stage layer")
{
    auto& field = TypedField::get();
    const auto open = shop_balloon(SHOP, 0);
    field.shop_balloon(shop_change(OWNER, &open));
    REQUIRE(rooms.get(OWNER, false));
    CHECK(drawn_rooms(rooms) == std::vector<std::string>{"Bargains", "Shop 0/3"});

    const auto visited = shop_balloon(SHOP, 2);
    field.shop_balloon(shop_change(OWNER, &visited));
    CHECK(drawn_rooms(rooms) == std::vector<std::string>{"Bargains", "Shop 2/3"});

    auto omok = game_balloon(OMOK);
    field.game_balloon(game_change(OTHER, &omok));
    omok.occupants = 2;
    omok.started = true;
    field.game_balloon(game_change(OTHER, &omok));
    CHECK(rooms.get(OTHER, true)->started);
    CHECK(drawn_rooms(rooms).size() == 4);

    // Removal names the family: a shop removal leaves the owner's game, and the reverse.
    field.shop_balloon(shop_change(OTHER, nullptr));
    CHECK(rooms.get(OTHER, true));
    field.game_balloon(game_change(OWNER, nullptr));
    CHECK(rooms.get(OWNER, false));

    field.shop_balloon(shop_change(OWNER, nullptr));
    field.game_balloon(game_change(OTHER, nullptr));
    CHECK(drawn_rooms(rooms).empty());
    CHECK(rooms.get(OWNER, false) == nullptr);
    CHECK(rooms.get(OTHER, true) == nullptr);
}

TEST_CASE_FIXTURE(Fixture, "A balloon the client cannot show removes the owner's old one")
{
    auto& field = TypedField::get();
    const auto open = shop_balloon(SHOP);
    field.shop_balloon(shop_change(OWNER, &open));
    const auto lost = shop_balloon(MERCHANT); // No position.
    field.shop_balloon(shop_change(OWNER, &lost));
    CHECK(rooms.get(OWNER, false) == nullptr);

    const auto omok = game_balloon(OMOK);
    field.game_balloon(game_change(OWNER, &omok));
    const auto unknown = game_balloon(kitty_game_v1_MiniGameKind_MINI_GAME_KIND_UNSPECIFIED);
    field.game_balloon(game_change(OWNER, &unknown));
    CHECK(rooms.get(OWNER, true) == nullptr);
    CHECK(commands.empty());
}

TEST_CASE_FIXTURE(Fixture, "Clicking each balloon kind sends its visit command without an operation ID")
{
    auto& field = TypedField::get();
    const std::tuple<Kind, int32_t, pb_size_t> cases[] = {
        {MapMiniRooms::PLAYER_SHOP, OWNER, kitty_game_v1_ClientEnvelope_player_shop_command_tag},
        {MapMiniRooms::HIRED_MERCHANT, AWAY, kitty_game_v1_ClientEnvelope_merchant_command_tag},
        {MapMiniRooms::OMOK, OTHER, kitty_game_v1_ClientEnvelope_mini_game_command_tag},
        {MapMiniRooms::MATCH_CARDS, OTHER, kitty_game_v1_ClientEnvelope_mini_game_command_tag},
    };
    for (const auto& [kind, owner, body] : cases) {
        CAPTURE(kind);
        commands.clear();
        field.visit_ = 0;
        REQUIRE(mini_room::visit({kind, owner}));
        REQUIRE(commands.size() == 1);
        const auto& cmd = commands.back();
        CHECK(cmd.which_body == body);
        CHECK(cmd.operation_id == nullptr);
        CHECK(field.visit_ == next_sequence);
        if (body == kitty_game_v1_ClientEnvelope_player_shop_command_tag) {
            CHECK(cmd.body.player_shop_command.which_command == kitty_game_v1_PlayerShopCommand_visit_tag);
            CHECK(cmd.body.player_shop_command.command.visit.owner_id == owner);
        } else if (body == kitty_game_v1_ClientEnvelope_merchant_command_tag) {
            CHECK(cmd.body.merchant_command.which_command == kitty_game_v1_MerchantCommand_visit_tag);
            CHECK(cmd.body.merchant_command.command.visit.owner_id == owner);
        } else {
            CHECK(cmd.body.mini_game_command.which_command == kitty_game_v1_MiniGameCommand_visit_tag);
            CHECK(cmd.body.mini_game_command.command.visit.owner_id == owner);
            CHECK(cmd.body.mini_game_command.command.visit.password == nullptr);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "A balloon found under the cursor sends that balloon's visit")
{
    auto merchant = room(MapMiniRooms::HIRED_MERCHANT, "Robot");
    merchant.position = Point<int16_t>(-120, 35);
    rooms.set(AWAY, merchant);
    rooms.set(OTHER, room(MapMiniRooms::MATCH_CARDS, "Cards"));
    const auto hit = rooms.find(anchor(OTHER_FEET) - Point<int16_t>(0, 4), VIEW, feet);
    REQUIRE(hit);
    REQUIRE(mini_room::visit(*hit));
    CHECK(commands.back().which_body == kitty_game_v1_ClientEnvelope_mini_game_command_tag);
    CHECK(commands.back().body.mini_game_command.command.visit.owner_id == OTHER);
}

TEST_CASE_FIXTURE(Fixture, "Nothing is sent for a bad owner, an inactive field, or while a visit is pending")
{
    auto& field = TypedField::get();
    CHECK_FALSE(mini_room::visit({MapMiniRooms::PLAYER_SHOP, 0}));
    CHECK_FALSE(mini_room::visit({MapMiniRooms::OMOK, -7}));
    field.active_ = false;
    CHECK_FALSE(mini_room::visit({MapMiniRooms::PLAYER_SHOP, OWNER}));
    CHECK(commands.empty());

    field.active_ = true;
    REQUIRE(mini_room::visit({MapMiniRooms::PLAYER_SHOP, OWNER}));
    for (const Kind kind : {MapMiniRooms::PLAYER_SHOP, MapMiniRooms::HIRED_MERCHANT, MapMiniRooms::OMOK, MapMiniRooms::MATCH_CARDS})
        CHECK_FALSE(mini_room::visit({kind, OTHER}));
    CHECK(commands.size() == 1);

    // The answer frees the next click.
    field.visit_result(1, {});
    CHECK(mini_room::visit({MapMiniRooms::OMOK, OTHER}));
    CHECK(commands.size() == 2);
}

TEST_CASE_FIXTURE(Fixture, "A locked game or player shop balloon asks for its password instead of visiting")
{
    auto& field = TypedField::get();
    for (const Kind kind : {MapMiniRooms::OMOK, MapMiniRooms::MATCH_CARDS}) {
        CAPTURE(kind);
        password_prompts.clear();
        CHECK(mini_room::visit({kind, OTHER, true}));
        CHECK(password_prompts == std::vector<int32_t>{OTHER});
        CHECK(commands.empty());
        CHECK(field.visit_ == 0);
    }

    // The click target carries the balloon's lock.
    auto locked = room(MapMiniRooms::OMOK, "Locked");
    locked.locked = true;
    rooms.set(OTHER, locked);
    const auto hit = rooms.find(anchor(OTHER_FEET) - Point<int16_t>(0, 4), VIEW, feet);
    REQUIRE(hit);
    CHECK(hit->locked);
    rooms.set(OTHER, room(MapMiniRooms::OMOK, "Open"));
    CHECK_FALSE(rooms.find(anchor(OTHER_FEET) - Point<int16_t>(0, 4), VIEW, feet)->locked);

    // No prompt for a bad owner, an inactive field or while a visit is pending.
    password_prompts.clear();
    CHECK_FALSE(mini_room::visit({MapMiniRooms::OMOK, 0, true}));
    field.active_ = false;
    CHECK_FALSE(mini_room::visit({MapMiniRooms::OMOK, OTHER, true}));
    field.active_ = true;
    CHECK(mini_room::visit({MapMiniRooms::PLAYER_SHOP, OTHER, true}));
    CHECK(shop_prompts == std::vector<int32_t>{OTHER});
    CHECK(commands.empty());
    // A merchant has no password, whatever its balloon says.
    REQUIRE(mini_room::visit({MapMiniRooms::HIRED_MERCHANT, OWNER, true}));
    CHECK(commands.size() == 1);
    CHECK_FALSE(mini_room::visit({MapMiniRooms::OMOK, OTHER, true}));
    CHECK_FALSE(mini_room::visit({MapMiniRooms::PLAYER_SHOP, OTHER, true}));
    CHECK(password_prompts.empty());
    CHECK(shop_prompts.size() == 1);
}

TEST_CASE_FIXTURE(Fixture, "A shop visit carries its password within the wire limit; merchants take none")
{
    auto& field = TypedField::get();
    REQUIRE(field.visit_shop(OTHER, false, std::string(player_shop::MAX_PASSWORD, 'p')));
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].body.player_shop_command.command.visit.owner_id == OTHER);
    CHECK(commands[0].body.player_shop_command.command.visit.password != nullptr);
    field.visit_ = 0;
    CHECK_FALSE(field.visit_shop(OTHER, false, std::string(player_shop::MAX_PASSWORD + 1, 'p')));
    CHECK_FALSE(field.visit_shop(OTHER, true, "p"));
    CHECK(commands.size() == 1);
    REQUIRE(field.visit_shop(OTHER, false));
    CHECK(commands[1].body.player_shop_command.command.visit.password == nullptr);
    TypedField::get().visit_result(field.visit_, mini_room::refusal_text(kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_WRONG_PASSWORD));
    CHECK(statuses == std::vector<std::pair<Text::Color, std::string>>{{Text::RED, "The password is incorrect."}});
}

TEST_CASE_FIXTURE(Fixture, "A failed send leaves no visit pending")
{
    send_ok = false;
    CHECK_FALSE(mini_room::visit({MapMiniRooms::OMOK, OTHER}));
    CHECK(TypedField::get().visit_ == 0);
    send_ok = true;
    CHECK(mini_room::visit({MapMiniRooms::OMOK, OTHER}));
}

TEST_CASE_FIXTURE(Fixture, "An accepted visit shows nothing; a refusal is a red status line")
{
    auto& field = TypedField::get();
    REQUIRE(mini_room::visit({MapMiniRooms::PLAYER_SHOP, OWNER}));
    field.visit_result(1, mini_room::refusal_text(kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ACCEPTED));
    CHECK(statuses.empty());
    CHECK(field.visit_ == 0);

    REQUIRE(mini_room::visit({MapMiniRooms::OMOK, OTHER}));
    field.visit_result(2, mini_room::refusal_text(kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_WRONG_PASSWORD));
    REQUIRE(statuses.size() == 1);
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string("The password is incorrect.")));

    REQUIRE(mini_room::visit({MapMiniRooms::OMOK, OTHER}));
    field.visit_result(3, mini_room::REFUSED);
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string(mini_room::REFUSED)));
    CHECK(field.visit_ == 0);
}

TEST_CASE_FIXTURE(Fixture, "Results of other requests leave the pending visit alone")
{
    auto& field = TypedField::get();
    REQUIRE(mini_room::visit({MapMiniRooms::PLAYER_SHOP, OWNER}));
    for (const uint64_t other : {uint64_t{0}, uint64_t{2}, uint64_t{99}})
        field.visit_result(other, "refused");
    CHECK(statuses.empty());
    CHECK(field.visit_ == 1);
    // With nothing pending, even a zero request is ignored.
    field.visit_result(1, {});
    field.visit_result(0, "refused");
    field.visit_result(1, "refused");
    CHECK(statuses.empty());
}

TEST_CASE("Every shop refusal has player-facing text")
{
    using S = kitty_game_v1_PlayerShopCommandStatus;
    CHECK(mini_room::refusal_text(kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ACCEPTED).empty());
    CHECK(mini_room::refusal_text(kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ROOM_UNAVAILABLE) ==
          "That shop is full or has closed.");
    for (const S status : {kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_UNSPECIFIED,
             kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_REJECTED,
             kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ALLOWED,
             kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_STALE_ITEM,
             kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ENOUGH_MESO,
             kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_INVENTORY_FULL,
             kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_OPERATION_CONFLICT, static_cast<S>(42)})
        CHECK(mini_room::refusal_text(status) == "You cannot visit that shop right now.");
}

TEST_CASE("Every game refusal has player-facing text")
{
    using S = kitty_game_v1_MiniGameCommandStatus;
    CHECK(mini_room::refusal_text(kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ACCEPTED).empty());
    const std::pair<S, const char*> texts[] = {
        {kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ROOM_UNAVAILABLE, "That room is full or has closed."},
        {kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_WRONG_PASSWORD, "The password is incorrect."},
        {kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_DEAD, "You cannot join a game while dead."},
        {kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_NOT_ALLOWED, "You cannot join a game here."},
        {kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_REJECTED, "You cannot join that game right now."},
        {kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_UNSPECIFIED, "You cannot join that game right now."},
        {static_cast<S>(42), "You cannot join that game right now."},
    };
    for (const auto& [status, text] : texts) {
        CAPTURE(status);
        CHECK(mini_room::refusal_text(status) == text);
    }
}
