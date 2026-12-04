#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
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

#include "support/char_info_data_stub.h"
#include "support/hud_doubles.h"

// Tests arm the field, swap in an element-keeping UI state, and drive the dialogs' fields.
#define private public
#include "client/Character/Inventory/Inventory.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/IO/UITypes/UIMerchantCollection.h"
#include "client/IO/UITypes/UIPlayerShop.h"
#include "client/Net/Messaging.h"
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
        std::string title, password;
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
    // False makes the operation ID source fail.
    bool random_ok = true;
    // Shop chat lines sent, shop visits with their passwords, and chat log lines printed.
    std::vector<std::pair<kitty_game_v1_ChatChannel, std::string>> said;
    std::vector<std::pair<int32_t, std::string>> visits;
    std::vector<std::string> chat_log;

    constexpr int32_t OWNER = 7, VISITOR = 8, PERMIT = 5140000, MERCHANT_PERMIT = 5030000, POTION = 2000000, ORE = 4010000,
        SWORD = 1302000;
    constexpr int32_t MOST = std::numeric_limits<int32_t>::max();
    constexpr pb_size_t CREATE = kitty_game_v1_PlayerShopCommand_create_tag, LIST = kitty_game_v1_PlayerShopCommand_list_item_tag,
        OPEN = kitty_game_v1_PlayerShopCommand_open_tag, VISIT = kitty_game_v1_PlayerShopCommand_visit_tag,
        BUY = kitty_game_v1_PlayerShopCommand_buy_tag, LEAVE = kitty_game_v1_PlayerShopCommand_leave_tag,
        CLOSE = kitty_game_v1_PlayerShopCommand_close_tag, CLAIM = kitty_game_v1_MerchantCommand_claim_tag,
        MANAGE = kitty_game_v1_MerchantCommand_manage_tag, VISITORS = kitty_game_v1_MerchantCommand_view_visitors_tag,
        PERMIT_CHECK = kitty_game_v1_MerchantCommand_check_permit_tag;
    constexpr pb_size_t SHOP_BODY = kitty_game_v1_ClientEnvelope_player_shop_command_tag,
        MERCHANT_BODY = kitty_game_v1_ClientEnvelope_merchant_command_tag;
    constexpr auto ACCEPTED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ACCEPTED;
    constexpr auto REJECTED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_REJECTED;
    constexpr auto NOT_ALLOWED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ALLOWED;
    constexpr auto UNAVAILABLE = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ROOM_UNAVAILABLE;
    constexpr auto STALE = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_STALE_ITEM;
    constexpr auto NO_MESO = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ENOUGH_MESO;
    constexpr auto FULL = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_INVENTORY_FULL;
    constexpr auto CONFLICT = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_OPERATION_CONFLICT;
    constexpr auto UNSPECIFIED = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_UNSPECIFIED;
    constexpr auto WRONG_PASSWORD = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_WRONG_PASSWORD;
    constexpr auto PENDING = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_MERCHANT_PENDING;
    constexpr auto OTHER_CHANNEL = kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_OTHER_CHANNEL;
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

    template <typename Command>
    void copy_command(Sent& copy, const Command& c)
    {
        copy.command = c.which_command;
        if (c.which_command == CREATE) {
            copy.title = c.command.create.title;
            copy.permit = c.command.create.permit_item_id;
            copy.password = c.command.create.password ? c.command.create.password : "";
        }
        if (c.which_command == LIST) copy.listing = c.command.list_item;
        if (c.which_command == BUY) copy.buy = c.command.buy;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        Sent copy{cmd.which_body};
        if (cmd.which_body == SHOP_BODY) copy_command(copy, cmd.body.player_shop_command);
        if (cmd.which_body == MERCHANT_BODY) copy_command(copy, cmd.body.merchant_command);
        copy.operation = cmd.operation_id != nullptr && cmd.operation_id->size == 16;
        sent.push_back(copy);
        return connected ? next_sequence++ : 0;
    }

    void TypedField::say(const std::string& text, kitty_game_v1_ChatChannel channel) { said.emplace_back(channel, text); }

    bool TypedField::visit_shop(int32_t owner_id, bool, const std::string& password)
    {
        visits.emplace_back(owner_id, password);
        return connected;
    }

    bool random_operation_id(uint8_t* bytes)
    {
        std::fill(bytes, bytes + 16, uint8_t{7});
        return random_ok;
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
    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType) { chat_log.push_back(line); }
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
        UIElement* get(UIElement::Type type) override
        {
            // The status bar is an inert stand-in whose chat lines the test records.
            alignas(UIStatusbar) static unsigned char statusbar[sizeof(UIStatusbar)];
            return type == UIElement::STATUSBAR ? reinterpret_cast<UIStatusbar*>(statusbar) : elements[type].get();
        }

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
        static constexpr uint16_t LIST_BUTTON = BT_LIST, OPEN_BUTTON = BT_OPEN, BUY_BUTTON = BT_BUY, EXIT_BUTTON = BT_EXIT,
            CHAT_BUTTON = BT_CHAT, VISITORS_BUTTON = BT_VISITORS, CLOSE_BUTTON = BT_CLOSE, SALES_BUTTON = BT_SALES;

        using UIPlayerShop::bag_pane;
        using UIPlayerShop::listing_list;
        using UIPlayerShop::pending_request;
        using UIPlayerShop::portrait_band;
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
            said.clear();
            visits.clear();
            chat_log.clear();
            next_sequence = 1;
            connected = true;
            random_ok = true;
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
        CHECK(sent[0].body == SHOP_BODY);
        CHECK(sent[0].command == command);
        CHECK_FALSE(sent[0].operation);
        return sent[0];
    }

    // Exactly one merchant command was sent, with an operation ID when durable; returns it.
    const Sent& only_merchant(pb_size_t command, bool durable)
    {
        REQUIRE(sent.size() == 1);
        CHECK(sent[0].body == MERCHANT_BODY);
        CHECK(sent[0].command == command);
        CHECK(sent[0].operation == durable);
        return sent[0];
    }

    using Lines = std::vector<std::pair<Text::Color, std::string>>;
}

TEST_CASE("Store permits are 514xxxx and merchant permits 503xxxx items only")
{
    for (const int32_t id : {5140000, 5140006, 5149999, 5030000, 5030012, 5039999}) CHECK(player_shop::permit(id));
    for (const int32_t id : {5139999, 5150000, 5029999, 5040000, 2000000, 0, -5140000, -5030000})
        CHECK_FALSE(player_shop::permit(id));
    for (const int32_t id : {5030000, 5030012, 5039999}) CHECK(player_shop::merchant_permit(id));
    for (const int32_t id : {5140000, 5029999, 5040000, 0, -5030000}) CHECK_FALSE(player_shop::merchant_permit(id));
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
    CHECK(player_shop::create("Bargains", 5150000) == 0);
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

    for (const auto& [send, command] : {std::pair<uint64_t (*)(bool), pb_size_t>{player_shop::open, OPEN},
         {player_shop::leave, LEAVE}, {player_shop::close, CLOSE}})
    {
        sent.clear();
        CHECK(send(false));
        only(command);
    }
}

TEST_CASE("Merchant commands: create, open, buy, close and claim carry an operation ID; list, visit and leave do not")
{
    Fixture fixture;
    CHECK(player_shop::create("Robot", MERCHANT_PERMIT) == 1);
    CHECK(only_merchant(CREATE, true).title == "Robot");
    CHECK(sent[0].permit == MERCHANT_PERMIT);
    CHECK(TypedField::get().shop_.at(1) == CREATE);

    sent.clear();
    CHECK(player_shop::list_item(InventoryType::ETC, 2, ORE, 2, 5, 40, true));
    const auto& listing = only_merchant(LIST, false).listing;
    CHECK(listing.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_ETC);
    CHECK(listing.item_id == ORE);
    CHECK(listing.bundles == 2);
    CHECK(listing.per_bundle == 5);
    CHECK(listing.price == 40);

    sent.clear();
    CHECK(player_shop::buy(15, ORE, 32767, true));
    CHECK(only_merchant(BUY, true).buy.index == 15);
    CHECK(sent[0].buy.bundles == 32767);

    for (const auto& [send, command, durable] : {std::tuple<uint64_t (*)(bool), pb_size_t, bool>{player_shop::open, OPEN, true},
         {player_shop::leave, LEAVE, false}, {player_shop::close, CLOSE, true}})
    {
        sent.clear();
        CHECK(send(true));
        only_merchant(command, durable);
    }
    sent.clear();
    CHECK(player_shop::claim());
    only_merchant(CLAIM, true);

    // Bounds still apply to merchants.
    sent.clear();
    CHECK(player_shop::list_item(InventoryType::ETC, 0, ORE, 1, 1, 1, true) == 0);
    CHECK(player_shop::list_item(InventoryType::ETC, 2, ORE, 1, 1, 0, true) == 0);
    CHECK(player_shop::buy(16, ORE, 1, true) == 0);
    CHECK(player_shop::buy(0, ORE, 0, true) == 0);
    CHECK(player_shop::create(std::string(41, 'a'), MERCHANT_PERMIT) == 0);
    CHECK(sent.empty());
}

TEST_CASE("A merchant command without an operation ID source, an active field or a socket leaves nothing pending")
{
    Fixture fixture;
    random_ok = false;
    CHECK(player_shop::open(true) == 0);
    CHECK(player_shop::claim() == 0);
    CHECK(player_shop::create("Robot", MERCHANT_PERMIT) == 0);
    CHECK(sent.empty());
    // Commands without an operation ID do not need one.
    CHECK(player_shop::leave(true));
    only_merchant(LEAVE, false);

    sent.clear();
    random_ok = true;
    TypedField::get().active_ = false;
    CHECK(player_shop::claim() == 0);
    CHECK(player_shop::leave(true) == 0);
    CHECK(sent.empty());

    TypedField::get().active_ = true;
    TypedField::get().shop_.clear();
    connected = false;
    CHECK(player_shop::close(true) == 0);
    CHECK(sent.size() == 1);
    CHECK(TypedField::get().shop_.empty());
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
        {CLOSE, UNAVAILABLE, "That shop has closed."},
        {VISIT, UNAVAILABLE, "That shop has closed."},
        {CLAIM, REJECTED, "Fredrick could not hand over your items. Make room in your inventory."},
        {CLAIM, CONFLICT, "Fredrick could not hand over your items. Make room in your inventory."},
        {CLAIM, FULL, "Make room in your inventory first."}};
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
    // Merchants: an owner leaving after Open leaves it running.
    CHECK(player_shop::exit_text(true, LEFT, true, true) == "Your merchant is open.");
    CHECK(player_shop::exit_text(true, LEFT, true, false) == "You closed your merchant.");
    CHECK(player_shop::exit_text(true, CLOSED, true, true) == "Your merchant sold out and closed.");
    CHECK(player_shop::exit_text(false, LEFT, true, true) == "You left the merchant.");
    CHECK(player_shop::exit_text(false, CLOSED, true) == "The merchant has closed.");
    // opened means nothing for a player shop.
    CHECK(player_shop::exit_text(true, LEFT, false, true) == "You closed your shop.");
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

    CHECK_FALSE(room.merchant);
    auto robot = wire;
    robot.kind = kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT;
    CHECK(player_shop::room(robot).merchant);

    const kitty_game_v1_PlayerShopRoom empty{};
    CHECK(player_shop::room(empty).title.empty());
    CHECK(player_shop::room(empty).listings.empty());
    CHECK_FALSE(player_shop::room(empty).merchant);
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

TEST_CASE("The owner's room opens on create, refreshes in place, ignores unknown kinds, and hides on exit with its text")
{
    Fixture fixture;
    present(fixture.inventory, {false, {}, {}, kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_UNSPECIFIED}, OWNER);
    present(fixture.inventory, {false, {}, {}, static_cast<kitty_game_v1_PlayerShopKind>(9)}, OWNER);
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

namespace
{
    constexpr auto HIRED = kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT;

    RoomSpec merchant(bool open = false, std::vector<kitty_game_v1_PlayerShopListing> listings = {})
    {
        RoomSpec spec{open, std::move(listings)};
        spec.kind = HIRED;
        return spec;
    }

    class ProbeCollection : public UIMerchantCollection
    {
    public:
        static constexpr uint16_t COLLECT_BUTTON = BT_COLLECT;

        using UIMerchantCollection::item_list;
        using UIMerchantCollection::pending_request;
        using UIMerchantCollection::status;

        Rectangle<int16_t> area() const { return buttons.at(BT_COLLECT)->bounds(position); }
        bool enabled() const { return buttons.at(BT_COLLECT)->get_state() != Button::DISABLED; }

        void collect()
        {
            ++test_support::cursor_press_id;
            send_cursor(true, center(area()));
            send_cursor(false, center(area()));
        }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    // Opens Fredrick's window from an escrow of meso and stacks (item ID, quantity).
    ProbeCollection& fredrick(int32_t meso, std::vector<std::pair<int32_t, int32_t>> stacks)
    {
        std::vector<kitty_game_v1_InventoryEntry> entries;
        for (const auto& [id, quantity] : stacks)
        {
            kitty_game_v1_InventoryEntry entry{};
            entry.slot = static_cast<int32_t>(entries.size() + 1);
            entry.item_id = id;
            entry.quantity = quantity;
            entries.push_back(entry);
        }
        const kitty_game_v1_MerchantCollectionOpened opened{meso, static_cast<pb_size_t>(entries.size()), entries.data()};
        player_shop::collection_opened(opened);
        auto* window = static_cast<ProbeCollection*>(UI::get().get_element<UIMerchantCollection>().get());
        REQUIRE(window);
        window->update_screen(Constants::viewwidth(), Constants::viewheight());
        window->update();
        return *window;
    }

    const std::string CLAIM_REFUSED = "Fredrick could not hand over your items. Make room in your inventory.";
    const std::string COLLECTED = "You collected your merchant's items and mesos.";
}

TEST_CASE("A merchant permit asks for the merchant's name and creates it with an operation ID")
{
    Fixture fixture;
    player_shop::start(MERCHANT_PERMIT);
    only_merchant(PERMIT_CHECK, false);
    TypedField::get().shop_result(1, ACCEPTED);
    sent.clear();
    auto* title = title_dialog();
    REQUIRE(title);
    CHECK(title->message_text == "Name your merchant.");
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(sent.empty());
    title->entry.change_text("Robot");
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(only_merchant(CREATE, true).title == "Robot");
    CHECK(sent[0].permit == MERCHANT_PERMIT);

    sent.clear();
    random_ok = false;
    player_shop::start(MERCHANT_PERMIT);
    TypedField::get().shop_result(next_sequence - 1, ACCEPTED);
    sent.clear();
    title = title_dialog();
    title->entry.change_text("Robot");
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(sent.empty());
    CHECK(lines == Lines{{Text::RED, "The merchant could not be set up."}});
}

TEST_CASE("A merchant owner lists without an operation ID, opens with one, and the merchant then runs alone")
{
    Fixture fixture;
    auto& shop = fixture.owned(merchant());
    CHECK(shop.room().merchant);
    for (const auto text : {"Your merchant - Setting up", "Cancel", "Open", "List", "List items from your bag, then open."})
    {
        CAPTURE(text);
        CHECK(shop.drew(text));
    }
    CHECK_FALSE(shop.drew("Close shop"));

    shop.pick(0);
    shop.press(ProbeShop::LIST_BUTTON);
    answer(*number_dialog(), "5");
    shop.update();
    answer(*number_dialog(), "2");
    shop.update();
    answer(*number_dialog(), "100");
    const auto& listing = only_merchant(LIST, false).listing;
    CHECK(listing.item_id == POTION);
    CHECK(listing.per_bundle == 5);
    CHECK(listing.bundles == 2);
    CHECK(listing.price == 100);
    TypedField::get().shop_result(shop.pending_request(), ACCEPTED);

    fixture.owned(merchant(false, {{POTION, 5, 2, 100}}));
    CHECK(shop.status() == "Open the merchant when you are ready.");
    sent.clear();
    shop.press(ProbeShop::OPEN_BUTTON);
    only_merchant(OPEN, true);
    CHECK(shop.status() == "Sending...");
    // The owner's exit arrives before the reply: the window hides and names the open merchant.
    exited(fixture.inventory, LEFT);
    CHECK_FALSE(shop.is_active());
    CHECK(lines == Lines{{Text::WHITE, "Your merchant is open."}});
    TypedField::get().shop_result(next_sequence - 1, ACCEPTED);
    CHECK(lines.size() == 1);

    // The reply may come first; the exit still names the open merchant.
    sent.clear();
    lines.clear();
    auto& again = fixture.owned(merchant(false, {{POTION, 5, 2, 100}}));
    again.press(ProbeShop::OPEN_BUTTON);
    TypedField::get().shop_result(again.pending_request(), ACCEPTED);
    exited(fixture.inventory, LEFT);
    CHECK(lines == Lines{{Text::WHITE, "Your merchant is open."}});
}

TEST_CASE("A refused open keeps the merchant in setup; Cancel and Escape close it with an operation ID")
{
    Fixture fixture;
    auto& shop = fixture.owned(merchant(false, {{POTION, 5, 2, 100}}));
    shop.press(ProbeShop::OPEN_BUTTON);
    TypedField::get().shop_result(shop.pending_request(), REJECTED);
    CHECK(shop.is_active());
    CHECK(shop.status() == "The shop cannot be opened.");
    CHECK(lines == Lines{{Text::RED, "The shop cannot be opened."}});

    sent.clear();
    lines.clear();
    shop.press(ProbeShop::EXIT_BUTTON);
    only_merchant(CLOSE, true);
    CHECK_FALSE(shop.is_active());
    // The refused open no longer counts: the exit is the cancelled setup.
    exited(fixture.inventory, LEFT);
    CHECK(lines == Lines{{Text::WHITE, "You closed your merchant."}});

    sent.clear();
    auto& escaped = fixture.owned(merchant());
    escaped.send_key(0, true, true);
    only_merchant(CLOSE, true);
    CHECK_FALSE(escaped.is_active());

    sent.clear();
    lines.clear();
    random_ok = false;
    auto& offline = fixture.owned(merchant());
    offline.press(ProbeShop::EXIT_BUTTON);
    CHECK(sent.empty());
    CHECK_FALSE(offline.is_active());
    CHECK(lines == Lines{{Text::RED, "The merchant could not be closed."}});
}

TEST_CASE("A merchant visitor buys with an operation ID, leaves without one, and sees refusals and the close")
{
    Fixture fixture;
    RoomSpec spec = merchant(true, {{POTION, 10, 3, 1000}, {SWORD, 1, 1, 50000}});
    spec.visitors = {{0, VISITOR, const_cast<char*>("Ann")}};
    auto& shop = fixture.shown(spec, VISITOR, 1);
    CHECK_FALSE(shop.is_owner());
    for (const auto text : {"Bob's merchant", "Visitors: Ann", "Leave", "Buy", "Pick an item to buy."})
    {
        CAPTURE(text);
        CHECK(shop.drew(text));
    }
    shop.pick_row(0);
    shop.press(ProbeShop::BUY_BUTTON);
    answer(*number_dialog(), "2");
    const auto& buy = only_merchant(BUY, true).buy;
    CHECK(buy.index == 0);
    CHECK(buy.item_id == POTION);
    CHECK(buy.bundles == 2);
    TypedField::get().shop_result(shop.pending_request(), STALE);
    CHECK(shop.status() == "That listing changed. Pick it again.");
    CHECK(lines == Lines{{Text::RED, "That listing changed. Pick it again."}});

    sent.clear();
    shop.pick_row(1);
    shop.press(ProbeShop::BUY_BUTTON);
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    CHECK(only_merchant(BUY, true).buy.item_id == SWORD);
    TypedField::get().shop_result(shop.pending_request(), NO_MESO);
    CHECK(shop.status() == "You do not have enough mesos.");

    sent.clear();
    lines.clear();
    shop.press(ProbeShop::EXIT_BUTTON);
    only_merchant(LEAVE, false);
    exited(fixture.inventory, LEFT);
    CHECK(lines == Lines{{Text::WHITE, "You left the merchant."}});

    lines.clear();
    auto& closing = fixture.shown(spec, VISITOR, 1);
    exited(fixture.inventory, CLOSED);
    CHECK_FALSE(closing.is_active());
    CHECK(lines == Lines{{Text::WHITE, "The merchant has closed."}});

    lines.clear();
    connected = false;
    fixture.shown(spec, VISITOR, 1).send_key(0, true, true);
    CHECK(lines == Lines{{Text::RED, "You cannot leave the merchant right now."}});
}

TEST_CASE("Clicking the owner's open merchant re-enters it; a remote or missing merchant and an unsendable click show")
{
    Fixture fixture;
    player_shop::reenter_merchant();
    only_merchant(MANAGE, false);
    kitty_game_v1_PlayerShopCommandResult remote{OTHER_CHANNEL, 0, nullptr, 2};
    TypedField::get().shop_result(1, OTHER_CHANNEL, &remote);
    CHECK(lines == Lines{{Text::RED, "Your merchant is open on channel 2."}});

    lines.clear();
    player_shop::reenter_merchant();
    TypedField::get().shop_result(2, UNAVAILABLE);
    CHECK(lines == Lines{{Text::RED, "That shop has closed."}});

    lines.clear();
    connected = false;
    player_shop::reenter_merchant();
    CHECK(lines == Lines{{Text::RED, "You cannot enter your merchant right now."}});
}

TEST_CASE("Manage, visitors and the permit check are merchant commands without an operation ID")
{
    Fixture fixture;
    for (const auto& [send, command] : std::vector<std::pair<uint64_t (*)(), pb_size_t>>{
             {player_shop::manage, MANAGE}, {player_shop::view_visitors, VISITORS}, {player_shop::check_permit, PERMIT_CHECK}})
    {
        CAPTURE(command);
        sent.clear();
        random_ok = false;
        CHECK(send() != 0);
        only_merchant(command, false);
        CHECK(TypedField::get().shop_.count(next_sequence - 1));
    }
    sent.clear();
    TypedField::get().active_ = false;
    CHECK(player_shop::manage() == 0);
    CHECK(sent.empty());
}

TEST_CASE("A merchant permit waits for the permit check: a pending merchant or Fredrick's items stop the setup")
{
    Fixture fixture;
    player_shop::start(MERCHANT_PERMIT);
    only_merchant(PERMIT_CHECK, false);
    CHECK_FALSE(title_dialog());
    TypedField::get().shop_result(1, PENDING);
    CHECK(lines == Lines{{Text::RED, "Close your open merchant and collect your items from Fredrick first."}});
    CHECK_FALSE(title_dialog());

    // A late or repeated acceptance asks nothing once the check was answered.
    lines.clear();
    player_shop::permit_checked(true);
    CHECK_FALSE(title_dialog());

    // An error reply refuses like REJECTED.
    sent.clear();
    player_shop::start(MERCHANT_PERMIT);
    TypedField::get().shop_result(2, REJECTED);
    CHECK(lines == Lines{{Text::RED, "The merchant could not be set up."}});
    CHECK_FALSE(title_dialog());

    lines.clear();
    connected = false;
    player_shop::start(MERCHANT_PERMIT);
    CHECK(lines == Lines{{Text::RED, "The merchant could not be set up."}});
    CHECK_FALSE(title_dialog());
}

TEST_CASE("A player shop may take an optional password; merchants and long passwords send nothing")
{
    Fixture fixture;
    CHECK(player_shop::create("Secret", PERMIT, std::string(player_shop::MAX_PASSWORD, 'p')) != 0);
    CHECK(only(CREATE).password == std::string(player_shop::MAX_PASSWORD, 'p'));
    sent.clear();
    CHECK(player_shop::create("Open", PERMIT) != 0);
    CHECK(only(CREATE).password.empty());
    sent.clear();
    CHECK(player_shop::create("Secret", PERMIT, std::string(player_shop::MAX_PASSWORD + 1, 'p')) == 0);
    CHECK(player_shop::create("Robot", MERCHANT_PERMIT, "p") == 0);
    CHECK(sent.empty());

    player_shop::start(PERMIT);
    auto* title = title_dialog();
    REQUIRE(title);
    REQUIRE(title->secret);
    title->entry.change_text("Secret");
    title->secret->input.change_text("sesame");
    title->send_key(KeyAction::RETURN, true, false);
    CHECK(only(CREATE).password == "sesame");
}

TEST_CASE("A locked shop asks for its password and visits with it")
{
    Fixture fixture;
    player_shop::prompt_password(OWNER);
    auto* prompt = title_dialog();
    REQUIRE(prompt);
    CHECK(prompt->message_text == "This shop is locked. Enter its password to visit.");
    prompt->entry.change_text("sesame");
    prompt->send_key(KeyAction::RETURN, true, false);
    CHECK(visits == std::vector<std::pair<int32_t, std::string>>{{OWNER, "sesame"}});

    connected = false;
    player_shop::prompt_password(OWNER);
    title_dialog()->entry.change_text("sesame");
    title_dialog()->send_key(KeyAction::RETURN, true, false);
    CHECK(lines == Lines{{Text::RED, "You cannot enter that room right now."}});
    CHECK(player_shop::refusal_text(VISIT, WRONG_PASSWORD) == "The password is incorrect.");
}

TEST_CASE("Shop chat sends lines on the player shop channel and prints received ones; empty or long lines send nothing")
{
    Fixture fixture;
    player_shop::say("hello");
    player_shop::say("");
    player_shop::say(std::string(player_shop::MAX_CHAT + 1, 'a'));
    CHECK(said == std::vector<std::pair<kitty_game_v1_ChatChannel, std::string>>{
        {kitty_game_v1_ChatChannel_CHAT_CHANNEL_PLAYER_SHOP, "hello"}});
    player_shop::chat_line("Ann", "how much?");
    CHECK(chat_log == std::vector<std::string>{"[Shop] Ann: how much?"});

    auto& shop = fixture.visiting();
    REQUIRE(shop.shows(ProbeShop::CHAT_BUTTON));
    shop.press(ProbeShop::CHAT_BUTTON);
    auto* dialog = title_dialog();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Say something to everyone in the shop.");
    dialog->entry.change_text("deal");
    dialog->send_key(KeyAction::RETURN, true, false);
    CHECK(said.back() == std::make_pair(kitty_game_v1_ChatChannel_CHAT_CHANNEL_PLAYER_SHOP, std::string("deal")));
    CHECK(shop.is_active());
}

TEST_CASE("The owner back inside its open merchant reads the missed chat, views visitors, closes it or steps out")
{
    Fixture fixture;
    kitty_game_v1_PlayerShopMessage log[2]{{1, const_cast<char*>("Ann"), const_cast<char*>("anyone here?")},
        {0, const_cast<char*>("Bob"), const_cast<char*>("back soon")}};
    auto spec = merchant(true, {{POTION, 5, 2, 100}});
    present(fixture.inventory, spec, OWNER);
    auto* first = window();
    REQUIRE(first);
    first->hide();
    chat_log.clear();
    kitty_game_v1_PlayerShopChanged change{};
    change.has_room = true;
    change.room = wire(spec);
    change.room.messages_count = 2;
    change.room.messages = log;
    player_shop::changed(change, fixture.inventory, OWNER);
    CHECK(chat_log == std::vector<std::string>{"[Shop] Ann: anyone here?", "[Shop] Bob: back soon"});
    auto& shop = *window();
    shop.update_screen(Constants::viewwidth(), Constants::viewheight());
    shop.update();
    CHECK(shop.is_tending());
    CHECK(shop.shows(ProbeShop::VISITORS_BUTTON));
    CHECK(shop.shows(ProbeShop::CLOSE_BUTTON));
    CHECK_FALSE(shop.shows(ProbeShop::LIST_BUTTON));
    CHECK_FALSE(shop.shows(ProbeShop::OPEN_BUTTON));
    // A refresh does not print the log again.
    player_shop::changed(change, fixture.inventory, OWNER);
    CHECK(chat_log.size() == 2);

    sent.clear();
    shop.press(ProbeShop::VISITORS_BUTTON);
    only_merchant(VISITORS, false);
    CHECK_FALSE(shop.enabled(ProbeShop::CLOSE_BUTTON));
    kitty_game_v1_MerchantVisit seen[2]{{const_cast<char*>("Cid"), 30000}, {const_cast<char*>("Ann"), 180000}};
    kitty_game_v1_PlayerShopCommandResult history{ACCEPTED, 2, seen, 0};
    TypedField::get().shop_result(shop.pending_request(), ACCEPTED, &history);
    auto notice = UI::get().get_element<UIOk>();
    REQUIRE(notice);
    CHECK(notice->message_text == "Recent visitors:\nCid (under a minute)\nAnn (3 min)");
    CHECK(shop.enabled(ProbeShop::CLOSE_BUTTON));
    CHECK(player_shop::visitors_text({ACCEPTED, 0, nullptr, 0}) == "No one has visited your merchant yet.");

    sent.clear();
    shop.press(ProbeShop::CLOSE_BUTTON);
    only_merchant(CLOSE, true);
    TypedField::get().shop_result(shop.pending_request(), ACCEPTED);
    lines.clear();
    exited(fixture.inventory, CLOSED);
    CHECK(lines == Lines{{Text::WHITE, "You closed your merchant."}});
    CHECK_FALSE(shop.is_active());

    sent.clear();
    lines.clear();
    auto& again = fixture.owned(merchant(true, {}));
    REQUIRE(again.is_tending());
    again.send_key(0, true, true);
    only_merchant(LEAVE, false);
    CHECK_FALSE(again.is_active());
    exited(fixture.inventory, LEFT);
    CHECK(lines == Lines{{Text::WHITE, "You stepped out of your merchant. It stays open."}});
}

TEST_CASE("The tending owner's buttons fit desktop and phone sizes")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        auto& shop = fixture.owned(merchant(true, {{POTION, 5, 2, 100}}));
        const auto bounds = shop.get_bounds();
        const uint16_t ids[] = {ProbeShop::VISITORS_BUTTON, ProbeShop::CLOSE_BUTTON, ProbeShop::EXIT_BUTTON};
        for (const auto id : ids)
        {
            CAPTURE(id);
            CHECK(inside(bounds, shop.area(id)));
            CHECK(shop.area(id).height() >= Constants::ui_pixels(44));
            CHECK(shop.area(id).r() <= shop.bag_pane().area().l());
        }
        CHECK_FALSE(shop.area(ids[0]).overlaps(shop.area(ids[1])));
        CHECK_FALSE(shop.area(ids[1]).overlaps(shop.area(ids[2])));
        CHECK(inside(shop.bag_pane().area(), shop.area(ProbeShop::CHAT_BUTTON)));
        shop.hide();
    }
}

TEST_CASE("The wire collection copies the mesos and stacks")
{
    kitty_game_v1_InventoryEntry entries[2]{};
    entries[0].item_id = ORE;
    entries[0].quantity = 7;
    entries[1].item_id = SWORD;
    entries[1].quantity = 1;
    const auto copy = player_shop::collection({250, 2, entries});
    CHECK(copy.meso == 250);
    CHECK(copy.items == std::vector<std::pair<int32_t, int32_t>>{{ORE, 7}, {SWORD, 1}});
    const auto empty = player_shop::collection({});
    CHECK(empty.meso == 0);
    CHECK(empty.items.empty());
}

TEST_CASE("Fredrick shows the escrow and Collect claims it once with an operation ID")
{
    Fixture fixture;
    auto& window = fredrick(250, {{ORE, 7}, {SWORD, 1}});
    CHECK(window.is_active());
    CHECK(window.item_list().size() == 2);
    for (const auto text : {"Fredrick", "Earnings: 250 mesos", "7", "Collect", "Collect takes everything at once."})
    {
        CAPTURE(text);
        CHECK(window.drew(text));
    }
    CHECK_FALSE(window.drew("No unsold items"));
    REQUIRE(window.enabled());

    window.collect();
    only_merchant(CLAIM, true);
    CHECK(window.status() == "Sending...");
    CHECK_FALSE(window.enabled());
    window.collect();
    CHECK(sent.size() == 1);

    // Other replies change nothing; a refusal keeps the window with the reason and allows another try.
    TypedField::get().shop_result(window.pending_request() + 5, REJECTED);
    CHECK(window.status() == "Sending...");
    TypedField::get().shop_result(window.pending_request(), REJECTED);
    CHECK(window.is_active());
    CHECK(window.status() == CLAIM_REFUSED);
    CHECK(lines == Lines{{Text::RED, CLAIM_REFUSED}});
    CHECK(window.enabled());

    sent.clear();
    lines.clear();
    window.collect();
    TypedField::get().shop_result(window.pending_request(), ACCEPTED);
    CHECK_FALSE(window.is_active());
    CHECK(lines == Lines{{Text::WHITE, COLLECTED}});
}

TEST_CASE("Fredrick's empty escrow cannot be claimed; Close sends nothing; a late reply still reports")
{
    Fixture fixture;
    auto& empty = fredrick(0, {});
    CHECK(empty.status() == "Nothing to collect.");
    CHECK_FALSE(empty.enabled());
    CHECK(empty.drew("No unsold items"));
    CHECK(empty.drew("Earnings: 0 mesos"));
    empty.collect();
    CHECK(sent.empty());

    // Mesos alone can be claimed.
    auto& mesos = fredrick(5, {});
    CHECK(mesos.enabled());
    CHECK(mesos.drew("No unsold items"));

    // Closing sends nothing; the reply to an earlier Collect still reports.
    mesos.collect();
    mesos.send_key(0, true, true);
    CHECK_FALSE(mesos.is_active());
    only_merchant(CLAIM, true);
    TypedField::get().shop_result(mesos.pending_request(), ACCEPTED);
    CHECK(lines == Lines{{Text::WHITE, COLLECTED}});

    // Hiding with the field drops the claim.
    sent.clear();
    lines.clear();
    auto& dropped = fredrick(5, {{ORE, 1}});
    dropped.collect();
    const auto request = dropped.pending_request();
    dropped.hide();
    CHECK(dropped.pending_request() == 0);
    TypedField::get().shop_result(request, ACCEPTED);
    CHECK(lines.empty());

    // An unsendable claim says so and stays available.
    sent.clear();
    random_ok = false;
    auto& offline = fredrick(5, {{ORE, 1}});
    offline.collect();
    CHECK(sent.empty());
    CHECK(offline.status() == "The claim could not be sent.");
    CHECK(offline.enabled());
    CHECK(lines.empty());
}

TEST_CASE("Fredrick's window and the merchant setup fit desktop and phone sizes")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        auto& window = fredrick(250, {{ORE, 7}, {SWORD, 1}});
        const auto bounds = window.get_bounds();
        CHECK(inside(bounds, window.area()));
        CHECK(window.area().height() >= Constants::ui_pixels(44));
        const auto row = window.item_list().row_bounds(0);
        CHECK(inside(bounds, row));
        CHECK(row.b() <= window.area().t());
        window.hide();

        auto& shop = fixture.owned(merchant(false, {{POTION, 5, 2, 100}}));
        CHECK(inside(shop.get_bounds(), shop.area(ProbeShop::EXIT_BUTTON)));
        CHECK(inside(shop.get_bounds(), shop.area(ProbeShop::OPEN_BUTTON)));
        CHECK_FALSE(shop.area(ProbeShop::OPEN_BUTTON).overlaps(shop.area(ProbeShop::EXIT_BUTTON)));
        shop.hide();
    }
}

namespace
{
    int64_t now_ms()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    }

    // Presents spec for own_id with sales and an opening time, as an owner's PlayerShopChanged carries them.
    void present_owned(const Inventory& inventory, RoomSpec spec, std::vector<kitty_game_v1_PlayerShopSale> sales,
        int64_t opened, int32_t own_id = OWNER)
    {
        kitty_game_v1_PlayerShopChanged change{};
        change.has_room = true;
        change.room = wire(spec);
        change.room.sales_count = static_cast<pb_size_t>(sales.size());
        change.room.sales = sales.data();
        change.room.opened_unix_ms = opened;
        player_shop::changed(change, inventory, own_id);
    }

    kitty_game_v1_PlayerShopVisitor seated(uint32_t seat, int32_t id, const char* name, bool look)
    {
        kitty_game_v1_PlayerShopVisitor visitor{seat, id, const_cast<char*>(name)};
        visitor.has_appearance = look;
        visitor.appearance = {1, 3, 21000, 31000, 0, nullptr};
        return visitor;
    }
}

TEST_CASE("The wire room copies sales, the opening time and visitor looks, absent ones stay empty")
{
    kitty_game_v1_PlayerShopSale sales[] = {{POTION, 10, 30, const_cast<char*>("Ann")}, {ORE, 1, 5, nullptr}};
    kitty_game_v1_EquippedItem items[] = {{SWORD, -11}};
    kitty_game_v1_PlayerShopVisitor visitors[] = {{0, VISITOR, const_cast<char*>("Ann"), true, {0, 1, 20000, 30000, 1, items}},
        {1, 9, const_cast<char*>("Cid")}};
    kitty_game_v1_PlayerShopRoom wire_room{};
    wire_room.kind = HIRED;
    wire_room.visitors_count = 2;
    wire_room.visitors = visitors;
    wire_room.sales_count = 2;
    wire_room.sales = sales;
    wire_room.opened_unix_ms = 1700000000000;
    const auto room = player_shop::room(wire_room);
    REQUIRE(room.sales.size() == 2);
    CHECK(room.sales[0].item_id == POTION);
    CHECK(room.sales[0].quantity == 10);
    CHECK(room.sales[0].meso == 30);
    CHECK(room.sales[0].buyer == "Ann");
    CHECK(room.sales[1].buyer.empty());
    CHECK(room.opened_unix_ms == 1700000000000);
    REQUIRE(room.visitors.size() == 2);
    REQUIRE(room.visitors[0].look);
    CHECK(room.visitors[0].look->faceid == 20000);
    CHECK(room.visitors[0].look->equips.at(11) == SWORD);
    CHECK_FALSE(room.visitors[1].look);

    const auto empty = player_shop::room(kitty_game_v1_PlayerShopRoom{});
    CHECK(empty.sales.empty());
    CHECK(empty.opened_unix_ms == 0);
}

TEST_CASE("Open time counts whole minutes and hours, unknown or future openings are empty")
{
    constexpr int64_t OPENED = 1700000000000, MINUTE = 60000;
    CHECK(player_shop::open_time(OPENED, OPENED) == "Open for under a minute");
    CHECK(player_shop::open_time(OPENED, OPENED + MINUTE - 1) == "Open for under a minute");
    CHECK(player_shop::open_time(OPENED, OPENED + MINUTE) == "Open for 1 min");
    CHECK(player_shop::open_time(OPENED, OPENED + 59 * MINUTE + 59000) == "Open for 59 min");
    CHECK(player_shop::open_time(OPENED, OPENED + 60 * MINUTE) == "Open for 1 h 0 min");
    CHECK(player_shop::open_time(OPENED, OPENED + 125 * MINUTE) == "Open for 2 h 5 min");
    CHECK(player_shop::open_time(0, OPENED).empty());
    CHECK(player_shop::open_time(-5, OPENED).empty());
    CHECK(player_shop::open_time(OPENED, OPENED - 1).empty());
}

TEST_CASE("The sales text lists each sale with its quantity, mesos and buyer, or says there are none")
{
    player_shop::Room room;
    CHECK(player_shop::sales_text(room) == "No sales yet.");
    room.sales = {{POTION, 10, 1500, "Ann"}, {ORE, 1, 5, ""}};
    // The item data double names nothing, so items read by ID.
    CHECK(player_shop::sales_text(room) == "Sales:\nItem 2000000 x10 for 1,500 mesos to Ann\nItem 4010000 x1 for 5 mesos");
}

TEST_CASE("The owner opens its sales from Sales, a visitor has no Sales button")
{
    Fixture fixture;
    present_owned(fixture.inventory, merchant(true, {{POTION, 5, 2, 100}}),
        {{POTION, 5, 100, const_cast<char*>("Ann")}}, now_ms() - (125 * 60000 + 10000));
    auto* shop = window();
    REQUIRE(shop);
    shop->update_screen(Constants::viewwidth(), Constants::viewheight());
    shop->update();
    REQUIRE(shop->shows(ProbeShop::SALES_BUTTON));
    CHECK(shop->drew("Your merchant - Open for 2 h 5 min"));
    CHECK(inside(shop->bag_pane().area(), shop->area(ProbeShop::SALES_BUTTON)));
    sent.clear();
    shop->press(ProbeShop::SALES_BUTTON);
    CHECK(sent.empty());
    auto notice = UI::get().get_element<UIOk>();
    REQUIRE(notice);
    CHECK(notice->message_text == "Sales:\nItem 2000000 x5 for 100 mesos to Ann");
    shop->hide();

    // A stall owner in setup has no opening time and an empty log.
    present_owned(fixture.inventory, {}, {}, 0);
    shop = window();
    REQUIRE(shop);
    shop->update_screen(Constants::viewwidth(), Constants::viewheight());
    shop->update();
    CHECK(shop->drew("Your shop - Setting up"));
    shop->press(ProbeShop::SALES_BUTTON);
    notice = UI::get().get_element<UIOk>();
    REQUIRE(notice);
    CHECK(notice->message_text == "No sales yet.");
    shop->hide();

    auto& visitor = fixture.visiting();
    CHECK_FALSE(visitor.shows(ProbeShop::SALES_BUTTON));
    CHECK_FALSE(visitor.drew("Sales"));
}

TEST_CASE("An open stall owner without an opening time shows Open, Sales fits beside List and Chat")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        RoomSpec spec{true, {{POTION, 5, 2, 100}}};
        present_owned(fixture.inventory, spec, {}, 0);
        auto* shop = window();
        REQUIRE(shop);
        shop->update_screen(Constants::viewwidth(), Constants::viewheight());
        shop->update();
        if (view.width == 1280) CHECK(shop->drew("Your shop - Open"));
        const uint16_t ids[] = {ProbeShop::LIST_BUTTON, ProbeShop::CHAT_BUTTON, ProbeShop::SALES_BUTTON};
        for (const auto id : ids)
        {
            CAPTURE(id);
            CHECK(inside(shop->bag_pane().area(), shop->area(id)));
            CHECK(shop->area(id).height() >= Constants::ui_pixels(44));
        }
        CHECK_FALSE(shop->area(ids[0]).overlaps(shop->area(ids[1])));
        CHECK_FALSE(shop->area(ids[1]).overlaps(shop->area(ids[2])));
        shop->hide();
    }
}

TEST_CASE("Seated visitors with a look stand above the listings, without looks the listings keep the space")
{
    Fixture fixture;
    test_support::reset_char_info_data();
    RoomSpec spec{true, {{POTION, 10, 3, 1000}}, {seated(0, VISITOR, "Ann", true), seated(1, 9, "Cid", false)}};
    auto& shop = fixture.shown(spec, VISITOR, 1);
    CHECK(test_support::built_looks.size() == 1);
    const auto band = shop.portrait_band();
    REQUIRE_FALSE(band.empty());
    CHECK(band.b() < shop.listing_list().row_bounds(0).t());
    test_support::look_draws.clear();
    shop.drew("Ann");
    REQUIRE(test_support::look_draws.size() == 1);
    CHECK(test_support::look_draws[0].y() == band.b());
    CHECK(test_support::look_draws[0].x() < band.get_horizontal().center());
    shop.hide();

    // A refresh that drops the look drops the band.
    RoomSpec plain{true, {{POTION, 10, 3, 1000}}, {seated(0, VISITOR, "Ann", false)}};
    auto& again = fixture.shown(plain, VISITOR, 1);
    CHECK(again.portrait_band().empty());
    test_support::look_draws.clear();
    again.drew("Ann");
    CHECK(test_support::look_draws.empty());
    again.hide();

    // A short phone window keeps the listings instead.
    viewport(568, 320, true);
    auto& phone = fixture.shown(spec, VISITOR, 1);
    if (!phone.portrait_band().empty())
        CHECK(phone.listing_list().row_bounds(0).height() >= Constants::ui_pixels(44));
    CHECK(phone.listing_list().visible() >= 1);
}
