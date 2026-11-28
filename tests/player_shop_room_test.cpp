#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests arm the field, swap in an element-keeping UI state, and drive the dialogs' fields.
#define private public
#include "client/Character/Inventory/Inventory.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/IO/UITypes/UIPlayerShop.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/PlayerShop.h"
#include "client/Util/Misc.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    // One sent envelope, with its strings copied before the caller's buffers go away.
    struct Sent
    {
        pb_size_t body = 0, command = 0;
        std::string title;
        int32_t permit = 0;
        kitty_game_v1_ListPlayerShopItem listing{};
        kitty_game_v1_BuyPlayerShopItem buy{};
        bool operation = false;
    };

    std::vector<Sent> sent;
    // Bag contents by tab and slot: item ID and count. The inventory double reads them.
    std::map<std::pair<InventoryType::Id, int16_t>, std::pair<int32_t, int32_t>> bag_slots;
    std::vector<std::pair<Text::Color, std::string>> lines;
    uint64_t next_sequence = 1;
    // False makes the session refuse sends, as a closed socket does.
    bool connected = true;

    constexpr int32_t OWNER = 7, VISITOR = 8, PERMIT = 5140000, POTION = 2000000, ORE = 4010000, SWORD = 1302000;
    constexpr int32_t MOST = std::numeric_limits<int32_t>::max();
    constexpr pb_size_t CREATE = kitty_game_v1_PlayerShopCommand_create_tag, LIST = kitty_game_v1_PlayerShopCommand_list_item_tag,
        OPEN = kitty_game_v1_PlayerShopCommand_open_tag, VISIT = kitty_game_v1_PlayerShopCommand_visit_tag,
        BUY = kitty_game_v1_PlayerShopCommand_buy_tag, LEAVE = kitty_game_v1_PlayerShopCommand_leave_tag,
        CLOSE = kitty_game_v1_PlayerShopCommand_close_tag;
    constexpr auto ACCEPTED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ACCEPTED;
    constexpr auto REJECTED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_REJECTED;
    constexpr auto NOT_ALLOWED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ALLOWED;
    constexpr auto UNAVAILABLE = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ROOM_UNAVAILABLE;
    constexpr auto STALE = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_STALE_ITEM;
    constexpr auto NO_MESO = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ENOUGH_MESO;
    constexpr auto FULL = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_INVENTORY_FULL;
    constexpr auto CONFLICT = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_OPERATION_CONFLICT;
    constexpr auto UNSPECIFIED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_UNSPECIFIED;
    constexpr auto LEFT = kitty_game_v1_PlayerShopExit_PLAYER_SHOP_EXIT_LEFT;
    constexpr auto CLOSED = kitty_game_v1_PlayerShopExit_PLAYER_SHOP_EXIT_CLOSED;
}

// The field's socket: the seam's real builders run against it.
namespace jrc::game
{
    TypedField& TypedField::get()
    {
        static TypedField field;
        return field;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        Sent copy{cmd.which_body};
        if (cmd.which_body == kitty_game_v1_ClientEnvelope_player_shop_command_tag) {
            const auto& c = cmd.body.player_shop_command;
            copy.command = c.which_command;
            if (c.which_command == CREATE) {
                copy.title = c.command.create.title;
                copy.permit = c.command.create.permit_item_id;
            }
            if (c.which_command == LIST) copy.listing = c.command.list_item;
            if (c.which_command == BUY) copy.buy = c.command.buy;
        }
        copy.operation = cmd.operation_id != nullptr;
        sent.push_back(copy);
        return connected ? next_sequence++ : 0;
    }
}

namespace jrc
{
    // With support/inventory_stub.cpp: every tab has 24 slots holding bag_slots.
    uint8_t Inventory::get_slotmax(InventoryType::Id) const { return 24; }
    int32_t Inventory::get_item_id(InventoryType::Id type, int16_t slot) const
    {
        const auto found = bag_slots.find({type, slot});
        return found == bag_slots.end() ? 0 : found->second.first;
    }
    int32_t Inventory::get_item_count(InventoryType::Id type, int16_t slot) const
    {
        const auto found = bag_slots.find({type, slot});
        return found == bag_slots.end() ? 0 : found->second.second;
    }

    void messaging::show_status(Text::Color color, const std::string& message) { lines.emplace_back(color, message); }
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return name; }
    // Util/Misc.cpp reads NX nodes; the mesos labels only need its digit grouping.
    void string_format::split_number(std::string& input)
    {
        for (size_t i = input.size(); i > 3; i -= 3) input.insert(i - 3, 1, ',');
    }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
}

namespace
{
    // Keeps emplaced elements like the game state, so the dialogs and the window open for real.
    class KeepState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };

    struct RoomSpec
    {
        bool open = false;
        std::vector<kitty_game_v1_PlayerShopListing> listings;
        std::vector<kitty_game_v1_PlayerShopVisitor> visitors;
        kitty_game_v1_PlayerShopKind kind = kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_PLAYER_SHOP;
        const char* owner_name = "Bob";
    };

    kitty_game_v1_PlayerShopRoom wire(RoomSpec& spec)
    {
        return {spec.kind, OWNER, const_cast<char*>(spec.owner_name), const_cast<char*>("Bargains"), spec.open,
            static_cast<pb_size_t>(spec.listings.size()), spec.listings.data(), static_cast<pb_size_t>(spec.visitors.size()),
            spec.visitors.data()};
    }

    // Presents a room built from temporaries as TypedField does, for own_id.
    void present(const Inventory& inventory, RoomSpec spec, int32_t own_id)
    {
        kitty_game_v1_PlayerShopChanged change{};
        change.has_room = true;
        change.room = wire(spec);
        player_shop::changed(change, inventory, own_id);
    }

    void exited(const Inventory& inventory, kitty_game_v1_PlayerShopExit exit)
    {
        kitty_game_v1_PlayerShopChanged change{};
        change.exited = exit;
        player_shop::changed(change, inventory, OWNER);
    }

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
        return !rect.empty() && rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() && rect.b() <= outer.b();
    }

    class ProbeShop : public UIPlayerShop
    {
    public:
        static constexpr uint16_t LIST_BUTTON = BT_LIST, OPEN_BUTTON = BT_OPEN, BUY_BUTTON = BT_BUY, EXIT_BUTTON = BT_EXIT;

        using UIPlayerShop::bag_pane;
        using UIPlayerShop::listing_list;
        using UIPlayerShop::pending_request;
        using UIPlayerShop::room;
        using UIPlayerShop::select_tab;
        using UIPlayerShop::status;

        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }
        bool shows(uint16_t id) const { return buttons.at(id)->is_visible(); }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }
        void pick(size_t slot) { tap(center(bag_pane().grid().slot_bounds(slot))); }
        void pick_row(size_t row) { tap(center(listing_list().row_bounds(row))); }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    ProbeShop* window() { return static_cast<ProbeShop*>(UI::get().get_element<UIPlayerShop>().get()); }

    // The active quantity dialog, or null.
    UIEnterNumber* number_dialog()
    {
        auto dialog = UI::get().get_element<UIEnterNumber>();
        return dialog && dialog->is_active() ? dialog.get() : nullptr;
    }

    // The title dialog's buttons are protected.
    class ProbeText : public UIEnterText
    {
    public:
        using UIEnterText::button_pressed;
    };

    ProbeText* title_dialog() { return static_cast<ProbeText*>(UI::get().get_element<UIEnterText>().get()); }

    void answer(UIEnterNumber& dialog, const std::string& value)
    {
        dialog.numfield.change_text(value);
        dialog.send_key(KeyAction::RETURN, true, false);
    }

    struct Fixture
    {
        test_support::HudFixture hud;
        Inventory inventory;

        Fixture()
        {
            UI::get().state = std::make_unique<KeepState>();
            sent.clear();
            lines.clear();
            next_sequence = 1;
            connected = true;
            TypedField::get().active_ = true;
            TypedField::get().shop_.clear();
            viewport(1280, 720);
            inventory.meso = 5000;
            bag_slots = {{{InventoryType::USE, 1}, {POTION, 30}}, {{InventoryType::USE, 4}, {POTION + 1, 1}},
                {{InventoryType::ETC, 2}, {ORE, 100}}, {{InventoryType::EQUIP, 3}, {SWORD, 1}}};
        }
        ~Fixture() { UI::get().state = std::make_unique<UIStateNull>(); }

        ProbeShop& shown(RoomSpec spec, int32_t own_id, size_t tab)
        {
            present(inventory, std::move(spec), own_id);
            auto* shop = window();
            REQUIRE(shop);
            shop->update_screen(Constants::viewwidth(), Constants::viewheight());
            shop->select_tab(tab);
            shop->update();
            return *shop;
        }
        // The owner's shop on the Use tab.
        ProbeShop& owned(RoomSpec spec = {}) { return shown(std::move(spec), OWNER, 1); }
        // An open shop with three listings and two visitors, seen by VISITOR.
        ProbeShop& visiting()
        {
            RoomSpec spec{true, {{POTION, 10, 3, 1000}, {SWORD, 1, 1, 50000}, {ORE, 1, 0, 10}},
                {{0, VISITOR, const_cast<char*>("Ann")}, {1, 9, const_cast<char*>("Cid")}}};
            return shown(std::move(spec), VISITOR, 1);
        }
    };

    // Exactly one player shop command was sent; returns it.
    const Sent& only(pb_size_t command)
    {
        REQUIRE(sent.size() == 1);
        CHECK(sent[0].body == kitty_game_v1_ClientEnvelope_player_shop_command_tag);
        CHECK(sent[0].command == command);
        CHECK_FALSE(sent[0].operation);
        return sent[0];
    }

    using Lines = std::vector<std::pair<Text::Color, std::string>>;
}

TEST_CASE("Store permits are 514xxxx items only")
{
    for (const int32_t id : {5140000, 5140006, 5149999}) CHECK(player_shop::permit(id));
    for (const int32_t id : {5139999, 5150000, 5030000, 2000000, 0, -5140000}) CHECK_FALSE(player_shop::permit(id));
}

TEST_CASE("Create sends a 1-40 byte printable title with a permit, other titles and items send nothing")
{
    Fixture fixture;
    CHECK(player_shop::create("Bargains", PERMIT) == 1);
    CHECK(only(CREATE).title == "Bargains");
    CHECK(sent[0].permit == PERMIT);
    CHECK(TypedField::get().shop_.at(1) == CREATE);
    sent.clear();
    CHECK(player_shop::create(std::string(40, 'a'), 5149999));
    CHECK(only(CREATE).title == std::string(40, 'a'));
    sent.clear();
    CHECK(player_shop::create("a", PERMIT));
    only(CREATE);
    sent.clear();
    for (const auto& title : {std::string(), std::string(41, 'a'), std::string("Bar\ngains"), std::string("\x7f"),
         std::string("Caf\xc3\xa9")})
    {
        CAPTURE(title);
        CHECK(player_shop::create(title, PERMIT) == 0);
    }
    CHECK(player_shop::create("Bargains", 5030000) == 0);
    CHECK(player_shop::create("Bargains", 0) == 0);
    CHECK(sent.empty());
}

TEST_CASE("List, open, buy, leave and close build their bodies, out-of-range arguments send nothing")
{
    Fixture fixture;
    const std::tuple<InventoryType::Id, kitty_game_v1_InventoryKind> kinds[] = {
        {InventoryType::EQUIP, kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPMENT},
        {InventoryType::USE, kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE},
        {InventoryType::SETUP, kitty_game_v1_InventoryKind_INVENTORY_KIND_SETUP},
        {InventoryType::ETC, kitty_game_v1_InventoryKind_INVENTORY_KIND_ETC},
        {InventoryType::CASH, kitty_game_v1_InventoryKind_INVENTORY_KIND_CASH}};
    for (const auto& [tab, kind] : kinds)
    {
        CAPTURE(static_cast<int>(tab));
        sent.clear();
        CHECK(player_shop::list_item(tab, 3, POTION, 2, 5, 100));
        const auto& listing = only(LIST).listing;
        CHECK(listing.has_source);
        CHECK(listing.source.inventory_kind == kind);
        CHECK(listing.source.slot == 3);
        CHECK(listing.item_id == POTION);
        CHECK(listing.bundles == 2);
        CHECK(listing.per_bundle == 5);
        CHECK(listing.price == 100);
    }
    sent.clear();
    CHECK(player_shop::list_item(InventoryType::USE, std::numeric_limits<int16_t>::max(), POTION, 32767, 32767, MOST));
    CHECK(only(LIST).listing.bundles == 32767);
    CHECK(sent[0].listing.price == MOST);
    sent.clear();
    CHECK(player_shop::list_item(InventoryType::EQUIPPED, 1, SWORD, 1, 1, 1) == 0);
    CHECK(player_shop::list_item(InventoryType::NONE, 1, SWORD, 1, 1, 1) == 0);
    CHECK(player_shop::list_item(InventoryType::USE, 0, POTION, 1, 1, 1) == 0);
    CHECK(player_shop::list_item(InventoryType::USE, -1, POTION, 1, 1, 1) == 0);
    CHECK(player_shop::list_item(InventoryType::USE, 1, 0, 1, 1, 1) == 0);
    for (const int32_t count : {0, -1, 32768})
    {
        CAPTURE(count);
        CHECK(player_shop::list_item(InventoryType::USE, 1, POTION, count, 1, 1) == 0);
        CHECK(player_shop::list_item(InventoryType::USE, 1, POTION, 1, count, 1) == 0);
    }
    CHECK(player_shop::list_item(InventoryType::USE, 1, POTION, 1, 1, 0) == 0);
    CHECK(player_shop::list_item(InventoryType::USE, 1, POTION, 1, 1, -5) == 0);
    CHECK(sent.empty());

    for (const auto& [index, bundles] : {std::pair<uint32_t, int32_t>{0, 1}, {15, 32767}})
    {
        sent.clear();
        CHECK(player_shop::buy(index, POTION, bundles));
        const auto& buy = only(BUY).buy;
        CHECK(buy.index == index);
        CHECK(buy.item_id == POTION);
        CHECK(buy.bundles == bundles);
    }
    sent.clear();
    CHECK(player_shop::buy(16, POTION, 1) == 0);
    CHECK(player_shop::buy(0, 0, 1) == 0);
    CHECK(player_shop::buy(0, POTION, 0) == 0);
    CHECK(player_shop::buy(0, POTION, 32768) == 0);
    CHECK(sent.empty());

    for (const auto& [send, command] : {std::pair<uint64_t (*)(), pb_size_t>{player_shop::open, OPEN},
         {player_shop::leave, LEAVE}, {player_shop::close, CLOSE}})
    {
        sent.clear();
        CHECK(send());
        only(command);
    }
}

TEST_CASE("An inactive field or a closed socket sends nothing and leaves no pending command")
{
    Fixture fixture;
    TypedField::get().active_ = false;
    CHECK(player_shop::open() == 0);
    CHECK(player_shop::create("Bargains", PERMIT) == 0);
    CHECK(sent.empty());

    TypedField::get().active_ = true;
    connected = false;
    CHECK(player_shop::leave() == 0);
    CHECK(sent.size() == 1);
    CHECK(TypedField::get().shop_.empty());
}

TEST_CASE("Results answer only pending commands, refusals print red status lines with the command's text")
{
    Fixture fixture;
    const auto open = player_shop::open();
    TypedField::get().shop_result(open + 100, REJECTED);
    TypedField::get().shop_result(open, ACCEPTED);
    TypedField::get().shop_result(open, REJECTED);
    CHECK(lines.empty());
    CHECK(TypedField::get().shop_.empty());

    const std::tuple<pb_size_t, kitty_game_v1_PlayerShopCommandStatus, const char*> refusals[] = {
        {CREATE, REJECTED, "You cannot set up a shop right now."},
        {CREATE, NOT_ALLOWED, "You cannot set up a shop here."},
        {CREATE, UNAVAILABLE, "You cannot set up a shop here."},
        {LIST, REJECTED, "That item cannot be listed."},
        {LIST, STALE, "That item has moved. Pick it again."},
        {OPEN, REJECTED, "The shop cannot be opened."},
        {OPEN, UNSPECIFIED, "The shop cannot be opened."},
        {BUY, REJECTED, "That item cannot be bought."},
        {BUY, STALE, "That listing changed. Pick it again."},
        {BUY, NO_MESO, "You do not have enough mesos."},
        {BUY, FULL, "Make room in your inventory first."},
        {BUY, UNAVAILABLE, "That shop has closed."},
        {BUY, CONFLICT, "That item cannot be bought."},
        {LEAVE, REJECTED, "You cannot leave the shop right now."},
        {CLOSE, REJECTED, "The shop could not be closed."},
        {VISIT, UNAVAILABLE, "That shop has closed."}};
    for (const auto& [command, status, text] : refusals)
    {
        CAPTURE(text);
        lines.clear();
        TypedField::get().shop_[42] = command;
        TypedField::get().shop_result(42, status);
        CHECK(lines == Lines{{Text::RED, text}});
        CHECK(TypedField::get().shop_.empty());
    }
}

TEST_CASE("Exit texts tell the owner from a visitor and leaving from a closed shop")
{
    CHECK(player_shop::exit_text(true, LEFT) == "You closed your shop.");
    CHECK(player_shop::exit_text(true, CLOSED) == "Your shop sold out and closed.");
    CHECK(player_shop::exit_text(false, LEFT) == "You left the shop.");
    CHECK(player_shop::exit_text(false, CLOSED) == "The shop has closed.");
}

TEST_CASE("The wire room copies names, listings and visitors; absent strings are empty")
{
    kitty_game_v1_PlayerShopListing listings[] = {{POTION, 10, 3, 1000}, {SWORD, 1, 0, 50}};
    kitty_game_v1_PlayerShopVisitor visitors[] = {{2, VISITOR, const_cast<char*>("Ann")}, {0, 9, nullptr}};
    const kitty_game_v1_PlayerShopRoom wire{kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_PLAYER_SHOP, OWNER, nullptr,
        const_cast<char*>("Bargains"), true, 2, listings, 2, visitors};
    const auto room = player_shop::room(wire);
    CHECK(room.owner_id == OWNER);
    CHECK(room.owner_name.empty());
    CHECK(room.title == "Bargains");
    CHECK(room.open);
    REQUIRE(room.listings.size() == 2);
    CHECK(room.listings[0].item_id == POTION);
    CHECK(room.listings[0].per_bundle == 10);
    CHECK(room.listings[0].bundles == 3);
    CHECK(room.listings[0].price == 1000);
    CHECK(room.listings[1].bundles == 0);
    REQUIRE(room.visitors.size() == 2);
    CHECK(room.visitors[0].id == VISITOR);
    CHECK(room.visitors[0].name == "Ann");
    CHECK(room.visitors[1].name.empty());

    const kitty_game_v1_PlayerShopRoom empty{};
    CHECK(player_shop::room(empty).title.empty());
    CHECK(player_shop::room(empty).listings.empty());
}

TEST_CASE("Set up asks for a title up to 40 bytes and creates the shop with the permit; empty or cancelled sends nothing")
{
    Fixture fixture;
    player_shop::start(PERMIT);
    auto* title = title_dialog();
    REQUIRE(title);
    CHECK(title->is_active());
    CHECK(title->message_text == "Name your shop.");
    CHECK(title->entry.get_limit() == player_shop::MAX_TITLE);
    CHECK(title->entry.get_state() == Textfield::FOCUSED);
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(sent.empty());
    CHECK(title->is_active());

    title->entry.change_text("Bargains");
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(only(CREATE).title == "Bargains");
    CHECK(sent[0].permit == PERMIT);
    CHECK_FALSE(title->is_active());
    // A second answer from the closed dialog sends nothing.
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(sent.size() == 1);

    sent.clear();
    player_shop::start(PERMIT);
    title = title_dialog();
    title->entry.change_text("Bargains");
    title->send_key(0, true, true);
    CHECK_FALSE(title->is_active());
    player_shop::start(PERMIT);
    title = title_dialog();
    title->entry.change_text("Bargains");
    title->button_pressed(1);
    CHECK_FALSE(title->is_active());
    CHECK(sent.empty());

    // The whole box focuses the field; OK sends like Enter.
    player_shop::start(PERMIT);
    title = title_dialog();
    title->entry.set_state(Textfield::NORMAL);
    title->send_cursor(true, {static_cast<int16_t>(title->box.l() + 1), center(title->box).y()});
    CHECK(title->entry.get_state() == Textfield::FOCUSED);
    title->entry.change_text("Deals");
    title->button_pressed(0);
    CHECK(only(CREATE).title == "Deals");

    // An unsendable title prints a red line.
    sent.clear();
    connected = false;
    player_shop::start(PERMIT);
    title = title_dialog();
    title->entry.change_text("Bargains");
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(lines == Lines{{Text::RED, "The shop could not be set up."}});
}

TEST_CASE("The owner's room opens on create, refreshes in place, ignores merchants, and hides on exit with its text")
{
    Fixture fixture;
    present(fixture.inventory, {false, {}, {}, kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT}, OWNER);
    CHECK_FALSE(window());
    exited(fixture.inventory, LEFT);
    CHECK(lines.empty());

    auto& shop = fixture.owned();
    CHECK(shop.is_active());
    CHECK(shop.is_owner());
    CHECK(shop.room().title == "Bargains");
    CHECK(shop.status() == "List items from your bag, then open.");
    for (const auto text : {"Bargains", "Your shop - Setting up", "No visitors", "No items listed yet", "Bag", "5,000 mesos",
         "List items from your bag, then open.", "Close shop", "Open", "List"})
    {
        CAPTURE(text);
        CHECK(shop.drew(text));
    }
    CHECK(shop.shows(ProbeShop::LIST_BUTTON));
    CHECK(shop.shows(ProbeShop::OPEN_BUTTON));
    CHECK(shop.enabled(ProbeShop::OPEN_BUTTON));
    CHECK_FALSE(shop.shows(ProbeShop::BUY_BUTTON));
    CHECK_FALSE(shop.enabled(ProbeShop::LIST_BUTTON));

    // A later room for the same shop keeps the window and shows the listing and the visitor.
    fixture.owned({false, {{POTION, 5, 6, 1000}}, {{0, VISITOR, const_cast<char*>("Ann")}}});
    CHECK(window() == &shop);
    CHECK(shop.status() == "Open the shop when you are ready.");
    for (const auto text : {"Visitors: Ann", "1,000 mesos", "6 left", "5"})
    {
        CAPTURE(text);
        CHECK(shop.drew(text));
    }
    CHECK_FALSE(shop.drew("No items listed yet"));

    fixture.owned({true, {{POTION, 5, 6, 1000}}});
    CHECK(shop.status() == "Your shop is open.");
    CHECK(shop.drew("Your shop - Open"));
    CHECK_FALSE(shop.shows(ProbeShop::OPEN_BUTTON));
    shop.pick(0);
    CHECK_FALSE(shop.enabled(ProbeShop::LIST_BUTTON));

    exited(fixture.inventory, CLOSED);
    CHECK_FALSE(shop.is_active());
    CHECK(lines == Lines{{Text::WHITE, "Your shop sold out and closed."}});
    CHECK(sent.empty());

    // A room after the window closed opens a fresh one; a closed window still names the owner's exit.
    fixture.owned();
    REQUIRE(window());
    window()->hide();
    lines.clear();
    exited(fixture.inventory, LEFT);
    CHECK(lines == Lines{{Text::WHITE, "You closed your shop."}});
}

TEST_CASE("List asks per bundle, bundles and price in turn, then sends the listing once and waits")
{
    Fixture fixture;
    auto& shop = fixture.owned();
    shop.pick(0);
    REQUIRE(shop.enabled(ProbeShop::LIST_BUTTON));
    shop.press(ProbeShop::LIST_BUTTON);
    auto* per = number_dialog();
    REQUIRE(per);
    CHECK(per->message_text == "How many items go in each bundle?");
    CHECK(per->min == 1);
    CHECK(per->max == 30);
    CHECK(per->item_id == POTION);
    answer(*per, "31");
    CHECK(number_dialog() == per);
    answer(*per, "5");
    CHECK_FALSE(number_dialog());
    CHECK(sent.empty());

    // The next dialog opens on the window's update, after the answered one returned.
    shop.update();
    auto* bundles = number_dialog();
    REQUIRE(bundles);
    CHECK(bundles->message_text == "How many bundles would you like to list?");
    CHECK(bundles->max == 6);
    CHECK(bundles->quantity.value() == 6);
    answer(*bundles, "4");
    shop.update();
    auto* price = number_dialog();
    REQUIRE(price);
    CHECK(price->message_text == "What is the price of each bundle?");
    CHECK(price->max == MOST);
    answer(*price, "1000");
    const auto& listing = only(LIST).listing;
    CHECK(listing.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE);
    CHECK(listing.source.slot == 1);
    CHECK(listing.item_id == POTION);
    CHECK(listing.per_bundle == 5);
    CHECK(listing.bundles == 4);
    CHECK(listing.price == 1000);
    shop.update();
    CHECK_FALSE(number_dialog());
    CHECK(shop.status() == "Sending...");
    CHECK_FALSE(shop.enabled(ProbeShop::LIST_BUTTON));
    CHECK_FALSE(shop.enabled(ProbeShop::OPEN_BUTTON));

    // A late answer while waiting sends nothing.
    sent.clear();
    shop.listing_value(5);
    CHECK(sent.empty());

    TypedField::get().shop_result(shop.pending_request(), STALE);
    CHECK(shop.status() == "That item has moved. Pick it again.");
    CHECK(shop.drew("That item has moved. Pick it again."));
    CHECK(lines == Lines{{Text::RED, "That item has moved. Pick it again."}});
    CHECK(shop.pending_request() == 0);

    shop.press(ProbeShop::LIST_BUTTON);
    answer(*number_dialog(), "30");
    shop.update();
    // One bundle of thirty skips the bundles step.
    REQUIRE(number_dialog());
    CHECK(number_dialog()->message_text == "What is the price of each bundle?");
    answer(*number_dialog(), "7");
    CHECK(only(LIST).listing.per_bundle == 30);
    CHECK(sent[0].listing.bundles == 1);
    TypedField::get().shop_result(shop.pending_request(), ACCEPTED);
    CHECK(shop.status() == "List items from your bag, then open.");
}

TEST_CASE("Equipment and single items ask only the price; a cancelled step or a closed window lists nothing")
{
    Fixture fixture;
    auto& shop = fixture.owned();
    shop.select_tab(0);
    shop.update();
    shop.pick(0);
    shop.press(ProbeShop::LIST_BUTTON);
    REQUIRE(number_dialog());
    CHECK(number_dialog()->message_text == "What is the price of each bundle?");
    answer(*number_dialog(), "50000");
    const auto& sword = only(LIST).listing;
    CHECK(sword.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPMENT);
    CHECK(sword.source.slot == 3);
    CHECK(sword.bundles == 1);
    CHECK(sword.per_bundle == 1);
    TypedField::get().shop_result(shop.pending_request(), ACCEPTED);

    sent.clear();
    shop.select_tab(1);
    shop.update();
    shop.pick(1);
    shop.press(ProbeShop::LIST_BUTTON);
    CHECK(number_dialog()->message_text == "What is the price of each bundle?");
    answer(*number_dialog(), "10");
    CHECK(only(LIST).listing.item_id == POTION + 1);
    TypedField::get().shop_result(shop.pending_request(), ACCEPTED);

    sent.clear();
    shop.pick(0);
    shop.press(ProbeShop::LIST_BUTTON);
    number_dialog()->send_key(0, true, true);
    shop.update();
    CHECK_FALSE(number_dialog());
    shop.listing_value(3);
    shop.update();
    CHECK(sent.empty());

    shop.press(ProbeShop::LIST_BUTTON);
    answer(*number_dialog(), "2");
    shop.hide();
    shop.update();
    CHECK_FALSE(number_dialog());
    shop.listing_value(3);
    CHECK(sent.empty());
}

TEST_CASE("Sixteen listings disable List; Open sends once, refusals show; the desktop double-click lists")
{
    Fixture fixture;
    RoomSpec full;
    full.listings.assign(player_shop::MAX_LISTINGS, {ORE, 1, 1, 10});
    auto& shop = fixture.owned(full);
    shop.pick(0);
    CHECK_FALSE(shop.enabled(ProbeShop::LIST_BUTTON));
    shop.press(ProbeShop::LIST_BUTTON);
    CHECK_FALSE(number_dialog());

    shop.press(ProbeShop::OPEN_BUTTON);
    only(OPEN);
    CHECK_FALSE(shop.enabled(ProbeShop::OPEN_BUTTON));
    shop.press(ProbeShop::OPEN_BUTTON);
    CHECK(sent.size() == 1);
    TypedField::get().shop_result(shop.pending_request(), REJECTED);
    CHECK(shop.status() == "The shop cannot be opened.");
    CHECK(shop.enabled(ProbeShop::OPEN_BUTTON));

    shop.hide();
    auto& room = fixture.owned();
    room.pick(0);
    CHECK_FALSE(number_dialog());
    room.pick(0);
    REQUIRE(number_dialog());
    number_dialog()->deactivate();

    viewport(568, 320, true);
    auto& touch = fixture.owned();
    touch.pick(0);
    touch.pick(0);
    CHECK_FALSE(number_dialog());
}

TEST_CASE("Close shop and Escape close the owner's shop and hide; an unsendable close still hides with a red line")
{
    Fixture fixture;
    fixture.owned().press(ProbeShop::EXIT_BUTTON);
    only(CLOSE);
    CHECK_FALSE(window()->is_active());

    sent.clear();
    auto& escaped = fixture.owned();
    escaped.send_key(0, true, true);
    only(CLOSE);
    CHECK_FALSE(escaped.is_active());

    sent.clear();
    auto& offline = fixture.owned();
    connected = false;
    offline.press(ProbeShop::EXIT_BUTTON);
    CHECK_FALSE(offline.is_active());
    CHECK(lines == Lines{{Text::RED, "The shop could not be closed."}});

    // Hiding drops the pending command, so a late reply is ignored.
    connected = true;
    lines.clear();
    auto& closing = fixture.owned();
    closing.press(ProbeShop::OPEN_BUTTON);
    const auto request = closing.pending_request();
    closing.hide();
    CHECK(closing.pending_request() == 0);
    TypedField::get().shop_result(request, ACCEPTED);
    CHECK(lines.empty());
}

TEST_CASE("A visitor sees the owner, visitors and listings, buys bundles or one item, and refusals show")
{
    Fixture fixture;
    auto& shop = fixture.visiting();
    CHECK_FALSE(shop.is_owner());
    CHECK(shop.status() == "Pick an item to buy.");
    for (const auto text : {"Bob's shop", "Visitors: Ann, Cid", "1,000 mesos", "50,000 mesos", "3 left", "1 left", "Sold out",
         "10", "Leave", "Buy"})
    {
        CAPTURE(text);
        CHECK(shop.drew(text));
    }
    CHECK_FALSE(shop.shows(ProbeShop::LIST_BUTTON));
    CHECK_FALSE(shop.shows(ProbeShop::OPEN_BUTTON));
    CHECK(shop.shows(ProbeShop::BUY_BUTTON));
    CHECK_FALSE(shop.enabled(ProbeShop::BUY_BUTTON));

    // Several bundles left: a quantity dialog up to the bundles left.
    shop.pick_row(0);
    REQUIRE(shop.enabled(ProbeShop::BUY_BUTTON));
    shop.press(ProbeShop::BUY_BUTTON);
    auto* amount = number_dialog();
    REQUIRE(amount);
    CHECK(amount->message_text == "How many bundles would you like to buy? Each costs 1,000 mesos.");
    CHECK(amount->max == 3);
    CHECK(amount->item_id == POTION);
    answer(*amount, "4");
    CHECK(sent.empty());
    answer(*amount, "2");
    const auto& buy = only(BUY).buy;
    CHECK(buy.index == 0);
    CHECK(buy.item_id == POTION);
    CHECK(buy.bundles == 2);
    CHECK(shop.status() == "Sending...");
    CHECK_FALSE(shop.enabled(ProbeShop::BUY_BUTTON));
    sent.clear();
    shop.buy(0, POTION, 1);
    CHECK(sent.empty());
    TypedField::get().shop_result(shop.pending_request(), NO_MESO);
    CHECK(shop.status() == "You do not have enough mesos.");
    CHECK(lines == Lines{{Text::RED, "You do not have enough mesos."}});

    // One bundle left: a confirmation; Cancel sends nothing.
    shop.pick_row(1);
    shop.press(ProbeShop::BUY_BUTTON);
    auto confirm = UI::get().get_element<UIYesNo>();
    REQUIRE(confirm);
    CHECK(confirm->is_active());
    CHECK(confirm->message_text == "Buy this for 50,000 mesos?");
    confirm->send_key(0, true, true);
    CHECK(sent.empty());
    shop.press(ProbeShop::BUY_BUTTON);
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    CHECK(only(BUY).buy.index == 1);
    CHECK(sent[0].buy.item_id == SWORD);
    CHECK(sent[0].buy.bundles == 1);
    TypedField::get().shop_result(shop.pending_request(), ACCEPTED);
    CHECK(shop.status() == "Pick an item to buy.");

    // Sold out: Buy stays disabled.
    sent.clear();
    shop.pick_row(2);
    CHECK_FALSE(shop.enabled(ProbeShop::BUY_BUTTON));
    shop.press(ProbeShop::BUY_BUTTON);
    CHECK_FALSE(number_dialog());
    CHECK(sent.empty());
}

TEST_CASE("A visitor's desktop double-click buys, touch needs Buy; a late answer after leaving sends nothing")
{
    Fixture fixture;
    auto& shop = fixture.visiting();
    shop.pick_row(0);
    CHECK_FALSE(number_dialog());
    shop.pick_row(0);
    REQUIRE(number_dialog());
    number_dialog()->deactivate();

    shop.press(ProbeShop::EXIT_BUTTON);
    only(LEAVE);
    CHECK_FALSE(shop.is_active());
    sent.clear();
    shop.buy(0, POTION, 1);
    CHECK(sent.empty());

    viewport(844, 390, true);
    auto& touch = fixture.visiting();
    touch.pick_row(0);
    touch.pick_row(0);
    CHECK_FALSE(number_dialog());
}

TEST_CASE("Leave and Escape give up the visitor's seat; the shop closing hides the window with its text")
{
    Fixture fixture;
    fixture.visiting().send_key(0, true, true);
    only(LEAVE);
    CHECK_FALSE(window()->is_active());
    exited(fixture.inventory, LEFT);
    CHECK(lines == Lines{{Text::WHITE, "You left the shop."}});

    sent.clear();
    lines.clear();
    auto& shop = fixture.visiting();
    exited(fixture.inventory, CLOSED);
    CHECK_FALSE(shop.is_active());
    CHECK(sent.empty());
    CHECK(lines == Lines{{Text::WHITE, "The shop has closed."}});

    auto& offline = fixture.visiting();
    lines.clear();
    connected = false;
    offline.press(ProbeShop::EXIT_BUTTON);
    CHECK_FALSE(offline.is_active());
    CHECK(lines == Lines{{Text::RED, "You cannot leave the shop right now."}});
}

TEST_CASE("Listings, Bag and buttons fit the card at desktop and phone sizes without overlap")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        for (const bool owner : {true, false})
        {
            CAPTURE(owner);
            auto& shop = owner ? fixture.owned({false, {{POTION, 5, 6, 1000}}}) : fixture.visiting();
            const auto bounds = shop.get_bounds();
            const auto bag = shop.bag_pane().area();
            CHECK(inside(bounds, bag));
            const auto action = owner ? ProbeShop::OPEN_BUTTON : ProbeShop::BUY_BUTTON;
            for (const auto id : {action, ProbeShop::EXIT_BUTTON})
            {
                CAPTURE(id);
                CHECK(inside(bounds, shop.area(id)));
                CHECK(shop.area(id).r() <= bag.l());
                CHECK(shop.area(id).height() >= Constants::ui_pixels(44));
            }
            CHECK_FALSE(shop.area(action).overlaps(shop.area(ProbeShop::EXIT_BUTTON)));
            const auto row = shop.listing_list().row_bounds(0);
            CHECK(inside(bounds, row));
            CHECK(row.r() <= bag.l());
            CHECK(row.b() <= shop.area(ProbeShop::EXIT_BUTTON).t());
            CHECK(inside(bag, shop.bag_pane().grid().slot_bounds(0)));
            if (owner)
            {
                CHECK(inside(bag, shop.area(ProbeShop::LIST_BUTTON)));
                CHECK_FALSE(shop.bag_pane().grid().slot_bounds(0).overlaps(shop.area(ProbeShop::LIST_BUTTON)));
            }
            shop.hide();
        }
    }
}
