#include <doctest/doctest.h>

#include <climits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests arm the field, swap in an element-keeping UI state, read pending commands and drive the dialogs.
#define private public
#include "client/Character/Inventory/Inventory.h"
#include "client/Data/ItemData.h"
#include "client/IO/UI.h"
#include "client/Graphics/Text.h"
#include "client/IO/UITypes/UICashShopDialog.h"
#include "client/IO/UITypes/UIMTS.h"
#include "client/IO/Components/MapleButton.h"
#include "client/IO/Components/PanelShell.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Audio/Audio.h"
#include "client/Constants.h"
#include "client/Gameplay/CashShop.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UITypes/ShopLayout.h"
#include "client/Net/Market.h"
#include "client/Util/Misc.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    // One sent envelope, with its strings copied before the caller's buffers go away.
    struct Sent
    {
        pb_size_t body = 0;
        bool operation = false;
        uint8_t operation_byte = 0;
        int32_t listing_id = 0, item_id = 0, quantity = 0, price = 0;
        kitty_game_v1_InventorySlot source{};
        kitty_game_v1_InventoryKind category{};
        uint32_t page = 0;
        std::string seller;
    };

    std::vector<Sent> sent;
    std::map<std::pair<InventoryType::Id, int16_t>, std::pair<int32_t, int32_t>> bag_slots;
    uint64_t next_sequence = 1;
    uint8_t next_operation = 1;
    int leaves = 0;
    // False makes the session refuse sends, as a closed socket does; false ids_ready refuses operation IDs.
    bool connected = true, ids_ready = true;

    constexpr int32_t POTION = 2000000, ORE = 4010000, SWORD = 1302000, CHAIR = 3010000;
    constexpr pb_size_t SEARCH = kitty_game_v1_ClientEnvelope_search_market_tag,
        LIST = kitty_game_v1_ClientEnvelope_list_market_item_tag,
        CANCEL = kitty_game_v1_ClientEnvelope_cancel_market_listing_tag,
        BUY = kitty_game_v1_ClientEnvelope_buy_market_listing_tag,
        CLAIM = kitty_game_v1_ClientEnvelope_claim_market_item_tag,
        ADD = kitty_game_v1_ClientEnvelope_add_to_market_cart_tag,
        REMOVE = kitty_game_v1_ClientEnvelope_remove_from_market_cart_tag,
        ENTER = kitty_game_v1_ClientEnvelope_enter_market_tag,
        LEAVE = kitty_game_v1_ClientEnvelope_leave_market_tag;
    constexpr auto ACCEPTED = kitty_game_v1_MarketRejection_MARKET_REJECTION_UNSPECIFIED;
    constexpr auto REFUSED = kitty_game_v1_MarketRejection_MARKET_REJECTION_REFUSED;
    constexpr auto STALE_LISTING = kitty_game_v1_MarketRejection_MARKET_REJECTION_STALE_LISTING;
    constexpr auto STALE_ITEM = kitty_game_v1_MarketRejection_MARKET_REJECTION_STALE_ITEM;
    constexpr auto NO_MESO = kitty_game_v1_MarketRejection_MARKET_REJECTION_NOT_ENOUGH_MESO;
    constexpr auto NO_NX = kitty_game_v1_MarketRejection_MARKET_REJECTION_NOT_ENOUGH_NX;
    constexpr auto FULL = kitty_game_v1_MarketRejection_MARKET_REJECTION_INVENTORY_FULL;
    constexpr auto CONFLICT = kitty_game_v1_MarketRejection_MARKET_REJECTION_OPERATION_CONFLICT;
    constexpr auto UNAVAILABLE = kitty_game_v1_MarketRejection_MARKET_REJECTION_UNAVAILABLE;
}

// The field's socket and operation IDs: the seam's real builders run against them.
namespace jrc::game
{
    TypedField& TypedField::get()
    {
        static TypedField field;
        return field;
    }

    bool random_operation_id(uint8_t* bytes)
    {
        if (!ids_ready) return false;
        std::fill(bytes, bytes + 16, next_operation++);
        return true;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        Sent copy{cmd.which_body, cmd.operation_id != nullptr};
        if (cmd.operation_id) {
            CHECK(cmd.operation_id->size == 16);
            copy.operation_byte = cmd.operation_id->bytes[0];
        }
        switch (cmd.which_body) {
        case SEARCH:
            copy.category = cmd.body.search_market.category;
            copy.page = cmd.body.search_market.page;
            copy.seller = cmd.body.search_market.seller_name ? cmd.body.search_market.seller_name : "";
            break;
        case LIST: {
            const auto& c = cmd.body.list_market_item;
            CHECK(c.has_source);
            copy.source = c.source;
            copy.item_id = c.item_id;
            copy.quantity = c.quantity;
            copy.price = c.price;
            break;
        }
        case CANCEL: copy.listing_id = cmd.body.cancel_market_listing.listing_id; break;
        case BUY:
            copy.listing_id = cmd.body.buy_market_listing.listing_id;
            copy.price = cmd.body.buy_market_listing.price;
            break;
        case CLAIM:
            copy.listing_id = cmd.body.claim_market_item.listing_id;
            copy.item_id = cmd.body.claim_market_item.item_id;
            break;
        case ADD: copy.listing_id = cmd.body.add_to_market_cart.listing_id; break;
        case REMOVE: copy.listing_id = cmd.body.remove_from_market_cart.listing_id; break;
        default: break;
        }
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

    // The market only enters through Stage on first entry, which these tests skip.
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    void Stage::clear() {}
    Music::Music(const std::string&) {}
    void Music::play() const {}
    void UI::enable() {}
    void UI::change_state(State) {}
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}

    void CashShop::leave() { ++leaves; }
    void CashShop::opened() { state = State::OPEN; }
    void CashShop::entry_rejected() { state = State::CLOSED; }
    void CashShop::notify(const std::string& text) { message = text; }
    int32_t CashShop::balance(int32_t) const { return 0; }

    const std::string& ItemData::get_name() const { return name; }
    void string_format::split_number(std::string& input)
    {
        for (size_t i = input.size(); i > 3; i -= 3) input.insert(i - 3, 1, ',');
    }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    void Text::change_color(Color value) { color = value; }
}

namespace nl
{
    file::~file() {}
    node file::root() const { return {}; }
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

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    class ProbeMTS : public UIMTS
    {
    public:
        static constexpr uint16_t ACTION_BUTTON = ACTION, SELLER_BUTTON = SELLER, CART_BUTTON = CART_ACTION, EXIT_BUTTON = EXIT,
            PREVIOUS_BUTTON = PREVIOUS, NEXT_BUTTON = NEXT, VIEW = VIEW_FIRST, CATEGORY = CATEGORY_FIRST, ROW = ROW_FIRST;

        using UIMTS::bag_pane;
        using UIMTS::bag_tabs;
        using UIMTS::pending_request;
        using UIMTS::selected_row;
        using UIMTS::selection;
        using UIMTS::seller_filter;
        using UIMTS::view;

        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool shows(uint16_t id) const { return buttons.at(id)->is_visible(); }
        bool enabled(uint16_t id) const { return buttons.at(id)->is_active(); }
        bool has(uint16_t id) const { return buttons.count(id) == 1; }
        Button& button(uint16_t id) const { return *buttons.at(id); }
        // Ids of the buttons drawn now, enabled or not.
        std::vector<uint16_t> shown_ids() const
        {
            std::vector<uint16_t> ids;
            for (const auto& [id, b] : buttons)
                if (b->is_visible()) ids.push_back(id);
            return ids;
        }
        Point<int16_t> origin() const { return position; }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
            update();
        }
        void press(uint16_t id) { tap(center(area(id))); }
        void pick_row(size_t row) { press(ROW + static_cast<uint16_t>(row)); }
        void pick_view(uint8_t view) { press(VIEW + view); }
        void pick_slot(size_t slot) { tap(center(bag_pane().grid().slot_bounds(slot))); }
        void pick_tab(size_t tab) { tap(center(bag_tabs().segment_bounds(tab))); }
        std::string line() const { return selection().get_text(); }
        bool line_red() const { return selection().color == Text::DARKRED; }
    };

    TypedField& field() { return TypedField::get(); }
    ProbeMTS* window() { return static_cast<ProbeMTS*>(UI::get().get_element<UIMTS>().get()); }

    // The active dialog, or null.
    UICashShopDialog* dialog()
    {
        auto shown = UI::get().get_element<UICashShopDialog>();
        return shown && shown->is_active() ? shown.get() : nullptr;
    }

    // Types into the dialog's fields and presses OK.
    void confirm(const std::vector<std::string>& values = {})
    {
        auto* shown = dialog();
        REQUIRE(shown);
        REQUIRE(shown->fields.size() == values.size());
        for (size_t i = 0; i < values.size(); ++i) shown->fields[i]->change_text(values[i]);
        shown->confirm();
    }

    // Wire listings: the nanopb view points into these vectors.
    struct WireView
    {
        std::vector<kitty_game_v1_MarketListing> listings, sales, transfers, cart;
        int32_t nx = 5000;
        uint32_t page = 0, total = 0;
        kitty_game_v1_InventoryKind category = kitty_game_v1_InventoryKind_INVENTORY_KIND_UNSPECIFIED;

        static kitty_game_v1_MarketListing listing(int32_t id, int32_t item_id, int32_t quantity, int32_t price, const char* seller)
        {
            return {id, item_id, quantity, price, static_cast<int32_t>(market::fee(price)), const_cast<char*>(seller)};
        }

        kitty_game_v1_MarketCommandResult accepted()
        {
            kitty_game_v1_MarketCommandResult result{};
            result.has_view = true;
            auto& v = result.view;
            v.has_wallet = true;
            v.wallet = {nx, 7};
            v.page = page;
            v.category = category;
            v.total = std::max<uint32_t>(total, static_cast<uint32_t>(listings.size()));
            v.listings_count = static_cast<pb_size_t>(listings.size());
            v.listings = listings.data();
            v.sales_count = static_cast<pb_size_t>(sales.size());
            v.sales = sales.data();
            v.transfers_count = static_cast<pb_size_t>(transfers.size());
            v.transfers = transfers.data();
            v.cart_count = static_cast<pb_size_t>(cart.size());
            v.cart = cart.data();
            return result;
        }
    };

    // A page of two listings, one unsold sale, one claimable transfer and one cart listing.
    WireView market_view()
    {
        WireView view;
        view.listings = {WireView::listing(41, POTION, 5, 1000, "Seller"), WireView::listing(43, ORE, 10, 4000, "Other")};
        view.sales = {WireView::listing(42, SWORD, 1, 110, "Player")};
        view.transfers = {WireView::listing(40, ORE, 10, 500, "Other")};
        view.cart = {WireView::listing(44, ORE, 2, 300, "Third")};
        return view;
    }

    std::string label_of(const Button& button)
    {
        const auto* panel = dynamic_cast<const PanelButton*>(&button);
        return panel ? panel->label.get_text() : "";
    }

    kitty_game_v1_MarketCommandResult refused(kitty_game_v1_MarketRejection reason)
    {
        kitty_game_v1_MarketCommandResult result{};
        result.reason = reason;
        return result;
    }

    // Answers a request as TypedField::apply does.
    void reply(uint64_t request, const kitty_game_v1_MarketCommandResult& result)
    {
        field().market_result(request, result);
        if (auto* mts = window()) mts->update();
    }

    struct Fixture
    {
        test_support::HudFixture hud;
        Inventory inventory;

        Fixture()
        {
            UI::get().state = std::make_unique<KeepState>();
            sent.clear();
            next_sequence = 1;
            next_operation = 1;
            leaves = 0;
            connected = ids_ready = true;
            field().active_ = true;
            field().market_.clear();
            auto& shop = CashShop::get();
            shop.trading = true;
            shop.state = CashShop::State::OPEN;
            shop.message.clear();
            const_cast<ItemData&>(ItemData::get(POTION)).name = "Red Potion";
            const_cast<ItemData&>(ItemData::get(ORE)).name = "Bronze Ore";
            const_cast<ItemData&>(ItemData::get(SWORD)).name = "Sword";
            Constants::set_viewport_metrics(1280, 720, 1);
            Constants::set_usable_ui(0, 0, 1280, 720, false, false);
            inventory.meso = 100000;
            bag_slots = {{{InventoryType::USE, 1}, {POTION, 30}}, {{InventoryType::USE, 4}, {POTION, 1}},
                {{InventoryType::ETC, 2}, {ORE, 100}}, {{InventoryType::EQUIP, 3}, {SWORD, 1}},
                {{InventoryType::SETUP, 1}, {CHAIR, 1}}};
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            CashShop::get().trading = false;
            CashShop::get().state = CashShop::State::CLOSED;
        }

        // The open market showing view, its entry answered with market_view().
        ProbeMTS& opened(uint8_t view = UIMTS::BROWSE, WireView wire = market_view())
        {
            UI::get().emplace<UIMTS>(inventory);
            auto* mts = window();
            REQUIRE(mts);
            reply(0, wire.accepted());
            if (view != UIMTS::BROWSE) mts->pick_view(view);
            mts->update();
            sent.clear();
            return *mts;
        }

        // The Sell view on a bag tab (0 Equip, 1 Use, 2 Setup, 3 Etc).
        ProbeMTS& selling(size_t tab = 1)
        {
            auto& mts = opened(UIMTS::SELL);
            mts.pick_tab(tab);
            return mts;
        }
    };

    // Exactly one market command was sent; returns it.
    const Sent& only(pb_size_t body)
    {
        REQUIRE(sent.size() == 1);
        CHECK(sent[0].body == body);
        CHECK(sent[0].operation == (body == LIST || body == BUY || body == CLAIM));
        return sent[0];
    }
}

TEST_CASE("List sends the whole stack at a bag slot with a fresh operation ID for every listable tab")
{
    Fixture fixture;
    const std::pair<InventoryType::Id, kitty_game_v1_InventoryKind> tabs[] = {
        {InventoryType::EQUIP, kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPMENT},
        {InventoryType::USE, kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE},
        {InventoryType::SETUP, kitty_game_v1_InventoryKind_INVENTORY_KIND_SETUP},
        {InventoryType::ETC, kitty_game_v1_InventoryKind_INVENTORY_KIND_ETC}};
    uint8_t operation = 0;
    for (const auto& [tab, kind] : tabs)
    {
        sent.clear();
        const auto request = market::list(tab, 3, POTION, 5, 1000);
        CHECK(request != 0);
        const auto& s = only(LIST);
        CHECK(s.source.inventory_kind == kind);
        CHECK(s.source.slot == 3);
        CHECK(s.item_id == POTION);
        CHECK(s.quantity == 5);
        CHECK(s.price == 1000);
        CHECK(s.operation_byte != operation);
        operation = s.operation_byte;
        CHECK(field().market_.at(request) == LIST);
    }
}

TEST_CASE("List refuses tabs slots items quantities and prices outside the wire bounds")
{
    Fixture fixture;
    CHECK(market::list(InventoryType::USE, 1, POTION, 1, market::MIN_PRICE) != 0);
    CHECK(market::list(InventoryType::USE, 1, POTION, 1, INT32_MAX) != 0);
    sent.clear();
    CHECK(market::list(InventoryType::USE, 1, POTION, 1, market::MIN_PRICE - 1) == 0);
    CHECK(market::list(InventoryType::USE, 1, POTION, 1, 0) == 0);
    CHECK(market::list(InventoryType::CASH, 1, POTION, 1, 1000) == 0);
    CHECK(market::list(InventoryType::EQUIPPED, 1, SWORD, 1, 1000) == 0);
    CHECK(market::list(InventoryType::NONE, 1, POTION, 1, 1000) == 0);
    CHECK(market::list(InventoryType::USE, 0, POTION, 1, 1000) == 0);
    CHECK(market::list(InventoryType::USE, -1, POTION, 1, 1000) == 0);
    CHECK(market::list(InventoryType::USE, 1, 0, 1, 1000) == 0);
    CHECK(market::list(InventoryType::USE, 1, POTION, 0, 1000) == 0);
    CHECK(market::list(InventoryType::USE, 1, POTION, -5, 1000) == 0);
    CHECK(sent.empty());
}

TEST_CASE("Cancel carries no operation ID while buy and claim do and non-positive arguments send nothing")
{
    Fixture fixture;
    CHECK(market::cancel(41) != 0);
    CHECK(only(CANCEL).listing_id == 41);
    sent.clear();
    CHECK(market::buy(41, 1000) != 0);
    CHECK(only(BUY).listing_id == 41);
    CHECK(sent[0].price == 1000);
    sent.clear();
    CHECK(market::claim(40, ORE) != 0);
    CHECK(only(CLAIM).listing_id == 40);
    CHECK(sent[0].item_id == ORE);
    sent.clear();

    CHECK(market::cancel(0) == 0);
    CHECK(market::cancel(-1) == 0);
    CHECK(market::buy(0, 1000) == 0);
    CHECK(market::buy(41, 0) == 0);
    CHECK(market::buy(41, -1) == 0);
    CHECK(market::claim(0, ORE) == 0);
    CHECK(market::claim(40, 0) == 0);
    CHECK(sent.empty());
}

TEST_CASE("Listing actions send nothing from an inactive field or without an operation ID or over a closed socket")
{
    Fixture fixture;
    field().active_ = false;
    CHECK(market::list(InventoryType::USE, 1, POTION, 1, 1000) == 0);
    CHECK(market::cancel(41) == 0);
    CHECK(market::buy(41, 1000) == 0);
    CHECK(market::claim(40, ORE) == 0);
    CHECK(sent.empty());

    field().active_ = true;
    ids_ready = false;
    CHECK(market::list(InventoryType::USE, 1, POTION, 1, 1000) == 0);
    CHECK(market::buy(41, 1000) == 0);
    CHECK(market::claim(40, ORE) == 0);
    CHECK(sent.empty());
    CHECK(market::cancel(41) != 0); // Cancel needs no operation ID.

    ids_ready = true;
    connected = false;
    sent.clear();
    CHECK(market::buy(41, 1000) == 0);
    CHECK(sent.size() == 1);
    CHECK(field().market_.size() == 1); // Only the earlier cancel.
}

TEST_CASE("Search sends the seller filter within 64 plain bytes with the category and page")
{
    Fixture fixture;
    market::browse(2, 3, "Sel");
    REQUIRE(sent.size() == 1);
    CHECK(sent[0].body == SEARCH);
    CHECK_FALSE(sent[0].operation);
    CHECK(sent[0].category == kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE);
    CHECK(sent[0].page == 3);
    CHECK(sent[0].seller == "Sel");
    CHECK(field().market_.empty()); // Pages are not listing actions.

    market::browse(0, 625, std::string(market::MAX_SELLER, 'a'));
    market::browse(0, 0);
    REQUIRE(sent.size() == 3);
    CHECK(sent[1].seller.size() == market::MAX_SELLER);
    CHECK(sent[2].seller.empty());
    CHECK(sent[2].category == kitty_game_v1_InventoryKind_INVENTORY_KIND_UNSPECIFIED);

    sent.clear();
    market::browse(0, 0, std::string(market::MAX_SELLER + 1, 'a'));
    market::browse(0, 0, std::string("Se\nl"));
    market::browse(0, 0, std::string("Se\x7Fl"));
    market::browse(6, 0, "Sel");
    market::browse(0, 626, "Sel");
    market::browse(0, -1, "Sel");
    field().active_ = false;
    market::browse(0, 0, "Sel");
    CHECK(sent.empty());
}

TEST_CASE("Accepted actions present their text and the view and refusals show the reason")
{
    Fixture fixture;
    const std::pair<pb_size_t, std::string> successes[] = {
        {LIST, "Your item is listed for sale."},
        {CANCEL, "Your listing was cancelled. Claim the item from Transfers."},
        {BUY, "You bought the item. Claim it from Transfers."},
        {CLAIM, "The item was moved to your bag."},
        {SEARCH, "MTS listings loaded."}, {0, "MTS listings loaded."}};
    for (const auto& [body, text] : successes)
        CHECK(market::success_text(body) == text);

    const std::pair<kitty_game_v1_MarketRejection, std::string> reasons[] = {
        {STALE_LISTING, "That listing is no longer available."},
        {STALE_ITEM, "That item has moved. Pick it again."},
        {NO_MESO, "Listing an item costs 5000 mesos."},
        {NO_NX, "You do not have enough NX Prepaid."},
        {FULL, "Make room in your inventory first."},
        {CONFLICT, "That request conflicted with an earlier one."},
        {UNAVAILABLE, "The Maple Trading System is unavailable right now."}};
    for (const pb_size_t body : {LIST, CANCEL, BUY, CLAIM})
        for (const auto& [reason, text] : reasons)
            CHECK(market::refusal_text(body, reason) == text);
    CHECK(market::refusal_text(LIST, REFUSED) == "That item cannot be listed.");
    CHECK(market::refusal_text(CANCEL, REFUSED) == "That listing cannot be cancelled.");
    CHECK(market::refusal_text(BUY, REFUSED) == "That listing cannot be bought.");
    CHECK(market::refusal_text(CLAIM, REFUSED) == "That item cannot be claimed.");
    for (const auto reason : {REFUSED, STALE_LISTING, UNAVAILABLE})
    {
        CHECK(market::refusal_text(0, reason) == "The Maple Trading System could not complete the request.");
        CHECK(market::refusal_text(SEARCH, reason) == "The Maple Trading System could not complete the request.");
    }

    auto& mts = fixture.opened();
    const auto request = market::claim(40, ORE);
    WireView after = market_view();
    after.transfers.clear();
    after.nx = 1234;
    reply(request, after.accepted());
    CHECK(CashShop::get().message == "The item was moved to your bag.");
    CHECK(field().market_.empty());
    mts.pick_view(UIMTS::TRANSFERS);
    CHECK_FALSE(mts.shows(ProbeMTS::ROW)); // The claimed transfer left the view.

    const auto cancel = market::cancel(42);
    reply(cancel, refused(STALE_LISTING));
    CHECK(CashShop::get().message == "That listing is no longer available.");
    CHECK(mts.status.color == Text::RED);
    CHECK(field().market_.empty());
}

TEST_CASE("Results reach nothing outside an open market")
{
    Fixture fixture;
    fixture.opened();
    const auto before = CashShop::get().message;
    CHECK(before == "MTS listings loaded.");
    CashShop::get().trading = false;
    reply(market::buy(41, 1000), refused(NO_NX));
    CHECK(CashShop::get().message == before);
    CHECK(field().market_.empty());

    CashShop::get().trading = true;
    for (const auto state : {CashShop::State::CLOSED, CashShop::State::ENTERING})
    {
        CashShop::get().state = state;
        reply(market::buy(41, 1000), refused(NO_NX));
        CHECK(CashShop::get().message == before);
    }
    CHECK(field().market_.empty());
}

TEST_CASE("Rows select and deselect while empty rows and the Sell view have none")
{
    Fixture fixture;
    auto& mts = fixture.opened();
    CHECK(mts.shows(ProbeMTS::ROW));
    CHECK(mts.shows(ProbeMTS::ROW + 1));
    CHECK_FALSE(mts.shows(ProbeMTS::ROW + 2));
    CHECK(mts.selected_row() == -1);
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));
    CHECK(mts.line().empty());

    mts.pick_row(1);
    CHECK(mts.selected_row() == 1);
    mts.pick_row(1);
    CHECK(mts.selected_row() == -1);
    mts.pick_row(0);
    mts.pick_view(UIMTS::SALES);
    CHECK(mts.selected_row() == -1);
    mts.pick_view(UIMTS::SELL);
    for (uint16_t i = 0; i < 16; ++i) CHECK_FALSE(mts.shows(ProbeMTS::ROW + i));
    CHECK_FALSE(mts.shows(ProbeMTS::PREVIOUS_BUTTON));
    CHECK_FALSE(mts.shows(ProbeMTS::NEXT_BUTTON));
}

TEST_CASE("Buy shows the total and needs enough NX Prepaid and confirms before sending")
{
    Fixture fixture;
    WireView wire = market_view();
    wire.nx = 1200; // Listing 41 costs 1000 + 200.
    auto& mts = fixture.opened(UIMTS::BROWSE, wire);
    mts.pick_row(0);
    CHECK(mts.line() == "Red Potion x5 from Seller: 1200 NX (price 1000 + fee 200)");
    CHECK_FALSE(mts.line_red());
    CHECK(mts.enabled(ProbeMTS::ACTION_BUTTON));

    mts.pick_row(1); // 4000 + 500 is more than 1200.
    CHECK(mts.line() == "Not enough NX Prepaid: 4500 NX needed.");
    CHECK(mts.line_red());
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));
    mts.press(ProbeMTS::ACTION_BUTTON);
    CHECK_FALSE(dialog());

    wire.nx = 1199;
    reply(0, wire.accepted());
    mts.pick_row(0);
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));

    wire.nx = 1200;
    reply(0, wire.accepted());
    mts.pick_row(0);
    mts.press(ProbeMTS::ACTION_BUTTON);
    REQUIRE(dialog());
    CHECK(sent.empty());
    confirm();
    const auto& s = only(BUY);
    CHECK(s.listing_id == 41);
    CHECK(s.price == 1000);
    CHECK_FALSE(dialog());
    CHECK(mts.pending_request() != 0);
    mts.update();
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));
}

TEST_CASE("One action is pending at a time and only its reply ends it")
{
    Fixture fixture;
    auto& mts = fixture.opened(UIMTS::TRANSFERS);
    mts.pick_row(0);
    CHECK(mts.line() == "Bronze Ore x10 - claim it to your bag.");
    mts.press(ProbeMTS::ACTION_BUTTON);
    const auto request = mts.pending_request();
    CHECK(only(CLAIM).listing_id == 40);
    CHECK(request != 0);

    reply(0, market_view().accepted()); // A page reply leaves the action pending.
    CHECK(mts.pending_request() == request);
    reply(request + 7, refused(REFUSED));
    CHECK(mts.pending_request() == request);
    mts.pick_row(0);
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));

    reply(request, refused(FULL));
    CHECK(mts.pending_request() == 0);
    CHECK(CashShop::get().message == "Make room in your inventory first.");
    CHECK(mts.status.color == Text::RED);
    CHECK(mts.selected_row() == 0); // A refusal keeps the selection for a retry.
    CHECK(mts.enabled(ProbeMTS::ACTION_BUTTON));
}

TEST_CASE("A closed socket leaves nothing pending and a refused dialog open")
{
    Fixture fixture;
    auto& mts = fixture.opened();
    connected = false;
    mts.pick_row(0);
    mts.press(ProbeMTS::ACTION_BUTTON);
    confirm();
    CHECK(sent.size() == 1);
    CHECK(mts.pending_request() == 0);
    CHECK(dialog()); // The dialog stays with its error.
}

TEST_CASE("Cancel asks first in Sales and an accepted cancel keeps the Sales view")
{
    Fixture fixture;
    auto& mts = fixture.opened(UIMTS::SALES);
    mts.pick_row(0);
    CHECK(mts.line() == "Sword x1 - listed for 110 NX.");
    mts.press(ProbeMTS::ACTION_BUTTON);
    REQUIRE(dialog());
    dialog()->send_key(0, true, true);
    CHECK_FALSE(dialog());
    CHECK(sent.empty());
    CHECK(leaves == 0);

    mts.press(ProbeMTS::ACTION_BUTTON);
    confirm();
    CHECK(only(CANCEL).listing_id == 42);
    WireView after = market_view();
    after.transfers.push_back(after.sales[0]);
    after.sales.clear();
    reply(mts.pending_request(), after.accepted());
    CHECK(mts.view() == UIMTS::SALES);
    CHECK(mts.selected_row() == -1);
    CHECK_FALSE(mts.shows(ProbeMTS::ROW));
    CHECK(CashShop::get().message == "Your listing was cancelled. Claim the item from Transfers.");
    CHECK(mts.status.color == Text::BLACK);
}

TEST_CASE("Seller search trims the name and starts at page one and keeps the filter while paging")
{
    Fixture fixture;
    auto& mts = fixture.opened();
    CHECK(mts.shows(ProbeMTS::SELLER_BUTTON));
    mts.press(ProbeMTS::CATEGORY + 2);
    sent.clear();
    WireView paged = market_view();
    paged.total = 40;
    paged.category = kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE;
    reply(0, paged.accepted());
    mts.press(ProbeMTS::NEXT_BUTTON);
    sent.clear();

    mts.press(ProbeMTS::SELLER_BUTTON);
    confirm({"  Sel  "});
    REQUIRE(sent.size() == 1);
    CHECK(sent[0].seller == "Sel");
    CHECK(sent[0].page == 0);
    CHECK(sent[0].category == kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE);
    CHECK(mts.seller_filter() == "Sel");
    CHECK(mts.seller_label.get_text() == "Seller: Sel");

    reply(0, paged.accepted());
    mts.press(ProbeMTS::NEXT_BUTTON);
    REQUIRE(sent.size() == 2);
    CHECK(sent[1].seller == "Sel");
    CHECK(sent[1].page == 1);

    mts.press(ProbeMTS::SELLER_BUTTON);
    confirm({""});
    CHECK(sent.back().seller.empty());
    CHECK(mts.seller_label.get_text().empty());

    mts.pick_view(UIMTS::TRANSFERS);
    CHECK_FALSE(mts.shows(ProbeMTS::SELLER_BUTTON));
}

TEST_CASE("Sell lists the picked bag stack at the typed price and equipment lists one")
{
    Fixture fixture;
    auto& mts = fixture.selling();
    CHECK(mts.line() == "Pick an item from your bag to sell.");
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));
    REQUIRE(mts.bag_pane().items().size() == 2);

    mts.pick_slot(0);
    CHECK(mts.line() == "Red Potion x30 - listing costs 5000 mesos.");
    CHECK(mts.enabled(ProbeMTS::ACTION_BUTTON));
    mts.pick_slot(0);
    CHECK_FALSE(mts.bag_pane().selected());
    mts.pick_slot(0);

    mts.press(ProbeMTS::ACTION_BUTTON);
    for (const auto* bad : {"", "109", "abc", "12a", "2147483648", "99999999999"})
    {
        confirm({bad});
        CHECK(dialog());
    }
    CHECK(sent.empty());
    confirm({"110"});
    const auto& s = only(LIST);
    CHECK(s.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE);
    CHECK(s.source.slot == 1);
    CHECK(s.item_id == POTION);
    CHECK(s.quantity == 30);
    CHECK(s.price == 110);
    CHECK_FALSE(dialog());

    reply(mts.pending_request(), market_view().accepted());
    mts.pick_tab(0);
    sent.clear();
    mts.pick_slot(0);
    CHECK(mts.line() == "Sword x1 - listing costs 5000 mesos.");
    mts.press(ProbeMTS::ACTION_BUTTON);
    confirm({"2147483647"});
    CHECK(only(LIST).quantity == 1);
    CHECK(sent[0].price == INT32_MAX);
}

TEST_CASE("Listing needs the 5000 meso fee")
{
    Fixture fixture;
    fixture.inventory.meso = 5000;
    auto& mts = fixture.selling();
    mts.pick_slot(0);
    CHECK(mts.enabled(ProbeMTS::ACTION_BUTTON));
    fixture.inventory.meso = 4999;
    mts.update();
    CHECK(mts.line() == "Listing an item costs 5000 mesos.");
    CHECK(mts.line_red());
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));
    mts.press(ProbeMTS::ACTION_BUTTON);
    CHECK_FALSE(dialog());
}

TEST_CASE("An accepted listing marks its slot and spends the fee but a refused one does not")
{
    Fixture fixture;
    fixture.inventory.meso = 9999;
    auto& mts = fixture.selling();
    mts.pick_slot(0);
    mts.press(ProbeMTS::ACTION_BUTTON);
    confirm({"500"});
    reply(mts.pending_request(), refused(STALE_ITEM));
    CHECK(CashShop::get().message == "That item has moved. Pick it again.");
    CHECK(mts.bag_pane().selected());
    CHECK(mts.enabled(ProbeMTS::ACTION_BUTTON));

    mts.press(ProbeMTS::ACTION_BUTTON);
    confirm({"500"});
    reply(mts.pending_request(), market_view().accepted());
    CHECK(CashShop::get().message == "Your item is listed for sale.");
    CHECK(mts.view() == UIMTS::SELL);
    CHECK_FALSE(mts.bag_pane().selected());
    mts.pick_slot(0);
    CHECK(mts.line() == "Already listed. Your bag updates when you leave the Maple Trading System.");
    CHECK(mts.line_red());
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));

    mts.pick_slot(1); // 9999 less one 5000 fee leaves 4999.
    CHECK(mts.line() == "Listing an item costs 5000 mesos.");
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));
    fixture.inventory.meso = 10000;
    mts.update();
    CHECK(mts.enabled(ProbeMTS::ACTION_BUTTON));
}

TEST_CASE("The Sell view offers Equip Use Setup and Etc and switching tabs clears the pick")
{
    Fixture fixture;
    auto& mts = fixture.selling(1);
    mts.pick_slot(0);
    REQUIRE(mts.bag_pane().selected());
    const std::pair<size_t, int32_t> tabs[] = {{0, SWORD}, {2, CHAIR}, {3, ORE}, {1, POTION}};
    for (const auto& [tab, item] : tabs)
    {
        mts.pick_tab(tab);
        CHECK(mts.bag_tabs().selected() == tab);
        CHECK_FALSE(mts.bag_pane().selected());
        REQUIRE_FALSE(mts.bag_pane().items().empty());
        CHECK(mts.bag_pane().items()[0].id == item);
    }
}

TEST_CASE("Transfers and Sales page locally and clamp when a reply shortens them")
{
    Fixture fixture;
    WireView many = market_view();
    many.transfers.clear();
    for (int32_t i = 0; i < 20; ++i) many.transfers.push_back(WireView::listing(100 + i, ORE, 1, 200, "Other"));
    auto& mts = fixture.opened(UIMTS::TRANSFERS, many);
    CHECK(mts.shows(ProbeMTS::NEXT_BUTTON));
    mts.press(ProbeMTS::NEXT_BUTTON);
    CHECK(mts.page_label.get_text() == "Page 2 / 2");
    CHECK(sent.empty());
    mts.pick_row(3);
    mts.press(ProbeMTS::ACTION_BUTTON);
    CHECK(only(CLAIM).listing_id == 119);

    many.transfers.resize(10);
    reply(mts.pending_request(), many.accepted());
    CHECK(mts.page_label.get_text() == "Page 1 / 1");
    CHECK(mts.shows(ProbeMTS::ROW + 9));
    CHECK_FALSE(mts.shows(ProbeMTS::ROW + 10));
}

namespace
{
    using Rect = Rectangle<int16_t>;

    // Regions of ITC.img/Base/backgrnd, window-relative: the right panel's frame, the NX, MAPLE POINT and
    // MESOS fields, the blank recess beside them, and the EXIT artwork.
    constexpr Rect RIGHT_PANEL{273, 780, 16, 506};
    constexpr Rect FIELDS[] = {{255, 461, 529, 547}, {255, 461, 550, 568}, {255, 461, 571, 589}};
    constexpr Rect RECESS{475, 631, 528, 591};
    constexpr Rect EXIT_ART{633, 711, 539, 585};

    Rect moved(const Rect& r, Point<int16_t> by) { return {r.getlt() + by, r.getrb() + by}; }

    bool within(const Rect& inner, const Rect& outer)
    {
        return !inner.empty() && inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() &&
            inner.b() <= outer.b();
    }

    // Glyph boxes of the last draw, from the text double: 6 px per character, 12 px tall from the draw point, scaled.
    std::vector<std::pair<std::string, Rect>> drawn_labels()
    {
        std::vector<std::pair<std::string, Rect>> labels;
        for (size_t i = 0; i < test_support::drawn_text.size(); ++i)
        {
            const auto& text = test_support::drawn_text[i];
            if (text.empty()) continue;
            const auto pos = test_support::text_positions[i];
            const auto scale = test_support::text_scales[i];
            const auto width = static_cast<int16_t>(text.size() * 6 * scale);
            const auto align = test_support::text_alignments[i];
            const auto left = static_cast<int16_t>(align == Text::LEFT ? pos.x() :
                align == Text::CENTER ? pos.x() - width / 2 : pos.x() - width);
            labels.push_back({text, {left, static_cast<int16_t>(left + width), pos.y(), static_cast<int16_t>(pos.y() + 12 * scale)}});
        }
        return labels;
    }

    // Checks every drawn label, fill and visible button of the open view against the artwork regions.
    void check_layout(ProbeMTS& mts)
    {
        const auto origin = mts.origin();
        const bool touch = Constants::touch_first();
        test_support::HudFixture::reset();
        mts.draw(1.0f);

        const auto shown = mts.shown_ids();
        const auto hit = [&](uint16_t id) { return touch ? mts.button(id).touch_bounds(origin) : mts.area(id); };
        const Rect window{origin, origin + Point<int16_t>(ShopLayout::WIDTH, ShopLayout::HEIGHT)};
        for (size_t i = 0; i < shown.size(); ++i)
        {
            CAPTURE(shown[i]);
            CHECK(within(mts.area(shown[i]), moved(shown[i] == ProbeMTS::EXIT_BUTTON ? EXIT_ART : RIGHT_PANEL, origin)));
            CHECK(within(hit(shown[i]), window));
            for (size_t j = i + 1; j < shown.size(); ++j)
            {
                CAPTURE(shown[j]);
                CHECK_FALSE(hit(shown[i]).overlaps(hit(shown[j])));
            }
        }

        const auto labels = drawn_labels();
        CHECK_FALSE(labels.empty());
        for (size_t i = 0; i < labels.size(); ++i)
        {
            const auto& [text, box] = labels[i];
            CAPTURE(text);
            const bool in_field = std::any_of(std::begin(FIELDS), std::end(FIELDS),
                [&](const Rect& field) { return within(box, moved(field, origin)); });
            CHECK((within(box, moved(RIGHT_PANEL, origin)) || within(box, moved(RECESS, origin)) || in_field));
            // A label is its button's caption or clear of every button.
            const bool caption = std::any_of(shown.begin(), shown.end(), [&](uint16_t id) { return within(box, mts.area(id)); });
            for (const auto id : shown)
            {
                CAPTURE(id);
                if (!caption) CHECK_FALSE(box.overlaps(mts.area(id)));
            }
            for (size_t j = i + 1; j < labels.size(); ++j)
            {
                CAPTURE(labels[j].first);
                CHECK_FALSE(box.overlaps(labels[j].second));
            }
        }
        for (const auto& fill : test_support::rgba_draws)
            CHECK(within(fill.bounds, moved(RIGHT_PANEL, origin)));
    }

    // The glyph box of the drawn label with this text.
    Rect label(const std::string& text)
    {
        const auto labels = drawn_labels();
        const auto found = std::find_if(labels.begin(), labels.end(), [&](const auto& l) { return l.first == text; });
        REQUIRE(found != labels.end());
        return found->second;
    }

    struct Viewport { double width, height; bool touch; };
}

TEST_CASE("Controls and labels sit in the matching artwork regions without overlapping")
{
    const Viewport viewports[] = {{800, 600, false}, {1280, 720, false}, {1280, 720, true}, {844, 390, true},
        {568, 320, true}};
    for (const auto& viewport : viewports)
    {
        for (const uint8_t view : {UIMTS::BROWSE, UIMTS::TRANSFERS, UIMTS::SALES, UIMTS::CART, UIMTS::SELL})
        {
            CAPTURE(viewport.width);
            CAPTURE(viewport.height);
            CAPTURE(viewport.touch);
            CAPTURE(static_cast<int>(view));
            Fixture fixture;
            Constants::set_viewport_metrics(viewport.width, viewport.height, 1);
            Constants::set_usable_ui(0, 0, viewport.width, viewport.height, viewport.touch, false);
            Constants::fit_shop_ui(true);
            auto& mts = fixture.opened(view);
            mts.update_screen(Constants::viewwidth(), Constants::viewheight());
            const auto origin = mts.origin();
            // Desktop starts the shop at the canvas top, VIEWYOFFSET above UI y 0; touch keeps it in the usable area.
            const Rect canvas = viewport.touch ? Constants::usable_ui() :
                Rect{0, Constants::viewwidth(), static_cast<int16_t>(-Constants::VIEWYOFFSET), Constants::viewheight()};
            CHECK(within({origin, origin + Point<int16_t>(ShopLayout::WIDTH, ShopLayout::HEIGHT)}, canvas));
            if (view == UIMTS::BROWSE)
            {
                mts.press(ProbeMTS::SELLER_BUTTON);
                confirm({"Sel"});
            }
            if (view == UIMTS::SELL) mts.pick_slot(0);
            else mts.pick_row(0);
            CashShop::get().message = "Bought.";
            mts.update();
            REQUIRE_FALSE(mts.line().empty());
            check_layout(mts);

            CHECK(within(label("5,000"), moved(FIELDS[0], origin)));
            CHECK(within(label("7"), moved(FIELDS[1], origin)));
            CHECK(within(label("100,000"), moved(FIELDS[2], origin)));
            CHECK(within(label("Bought."), moved(RECESS, origin)));
            // Longer messages wrap inside the recess.
            CHECK(mts.status.maxwidth > 0);
            CHECK(mts.status.maxwidth <= RECESS.width());
            if (view == UIMTS::SELL)
            {
                const auto& bag = mts.bag_pane();
                CHECK(within(bag.area(), moved(RIGHT_PANEL, origin)));
                CHECK(within(bag.grid().slot_bounds(0), bag.area()));
                CHECK(bag.grid().slot_bounds(0).b() < bag.footer().t());
                CHECK(within(mts.bag_tabs().segment_bounds(3), bag.area()));
                CHECK_FALSE(bag.area().overlaps(mts.area(ProbeMTS::ACTION_BUTTON)));
            }
            else
            {
                CHECK(label(view == UIMTS::BROWSE ? "Seller: Sel" : "Page 1 / 1").r() <= origin.x() + RIGHT_PANEL.r());
                CHECK(mts.area(ProbeMTS::ROW + 15).b() < mts.area(ProbeMTS::ACTION_BUTTON).t());
            }
            Constants::fit_shop_ui(false);
        }
    }
    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
}

TEST_CASE("Long names shorten and large amounts shrink inside their columns")
{
    Fixture fixture;
    WireView wire = market_view();
    const std::string long_seller(market::MAX_SELLER, 'S');
    wire.listings[0] = WireView::listing(41, POTION, 5, INT32_MAX, long_seller.c_str());
    const_cast<ItemData&>(ItemData::get(POTION)).name = std::string(80, 'P');
    auto& mts = fixture.opened(UIMTS::BROWSE, wire);
    check_layout(mts);
    const auto labels = drawn_labels();
    CHECK(std::none_of(labels.begin(), labels.end(), [&](const auto& l) { return l.first == long_seller; }));
    CHECK(std::any_of(labels.begin(), labels.end(), [&](const auto& l) {
        return l.first.size() > 3 && l.first.compare(l.first.size() - 3, 3, "...") == 0 && l.first[0] == 'S'; }));
    // Every digit stays: the amount draws whole, scaled below 1.
    const auto price = std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), "2,147,483,647");
    REQUIRE(price != test_support::drawn_text.end());
    CHECK(test_support::text_scales[price - test_support::drawn_text.begin()] < 1.0f);
    // Short amounts keep their size.
    const auto small = std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), "4,000");
    REQUIRE(small != test_support::drawn_text.end());
    CHECK(test_support::text_scales[small - test_support::drawn_text.begin()] == 1.0f);
}

TEST_CASE("Each view shows its own action art while Claim keeps a code-drawn button")
{
    Fixture fixture;
    auto& mts = fixture.opened();
    const std::pair<uint8_t, bool> views[] = {{UIMTS::TRANSFERS, true}, {UIMTS::SALES, false}, {UIMTS::CART, false},
        {UIMTS::SELL, false}, {UIMTS::BROWSE, false}};
    for (const auto& [view, code_drawn] : views)
    {
        CAPTURE(static_cast<int>(view));
        mts.pick_view(view);
        CHECK(mts.view() == view);
        auto* action = &mts.button(ProbeMTS::ACTION_BUTTON);
        CHECK((dynamic_cast<PanelButton*>(action) != nullptr) == code_drawn);
        CHECK((dynamic_cast<MapleButton*>(action) != nullptr) == !code_drawn);
        CHECK(mts.shows(ProbeMTS::ACTION_BUTTON));
        CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON)); // Nothing is picked in a fresh view.
        CHECK(mts.shows(ProbeMTS::SELLER_BUTTON) == (view == UIMTS::BROWSE));
        // The skin has no cart art: Browse adds and Cart removes with a code-drawn button.
        const bool carting = view == UIMTS::BROWSE || view == UIMTS::CART;
        CHECK(mts.shows(ProbeMTS::CART_BUTTON) == carting);
        CHECK_FALSE(mts.enabled(ProbeMTS::CART_BUTTON));
        if (carting) CHECK(label_of(mts.button(ProbeMTS::CART_BUTTON)) == (view == UIMTS::CART ? "Remove" : "Add to Cart"));
    }
    CHECK(dynamic_cast<MapleButton*>(&mts.button(ProbeMTS::EXIT_BUTTON)));
    mts.press(ProbeMTS::EXIT_BUTTON);
    CHECK(leaves == 1);
}

TEST_CASE("Cart actions carry no operation ID and non-positive listings send nothing")
{
    Fixture fixture;
    const auto add = market::add_to_cart(41);
    CHECK(add != 0);
    CHECK(only(ADD).listing_id == 41);
    CHECK(field().market_.at(add) == ADD);
    sent.clear();
    const auto remove = market::remove_from_cart(44);
    CHECK(only(REMOVE).listing_id == 44);
    CHECK(field().market_.at(remove) == REMOVE);
    sent.clear();
    CHECK(market::add_to_cart(0) == 0);
    CHECK(market::add_to_cart(-1) == 0);
    CHECK(market::remove_from_cart(0) == 0);
    field().active_ = false;
    CHECK(market::add_to_cart(41) == 0);
    CHECK(sent.empty());

    CHECK(market::success_text(ADD) == "The listing is in your cart.");
    CHECK(market::success_text(REMOVE) == "The listing left your cart.");
    CHECK(market::refusal_text(ADD, STALE_LISTING) == "That listing is no longer available.");
    CHECK(market::refusal_text(ADD, REFUSED) == "Your cart is full, or that listing is yours.");
    CHECK(market::refusal_text(REMOVE, REFUSED) == "That listing could not leave your cart.");
}

TEST_CASE("Browse adds another seller's listing to the cart once and the reply updates the Cart view")
{
    Fixture fixture;
    WireView wire = market_view();
    wire.listings.push_back(WireView::listing(42, SWORD, 1, 110, "Player")); // The owner's own sale.
    wire.listings.push_back(WireView::listing(44, ORE, 2, 300, "Third"));    // Already in the cart.
    auto& mts = fixture.opened(UIMTS::BROWSE, wire);
    CHECK_FALSE(mts.enabled(ProbeMTS::CART_BUTTON));
    for (const size_t row : {2u, 3u})
    {
        CAPTURE(row);
        mts.pick_row(row);
        CHECK_FALSE(mts.enabled(ProbeMTS::CART_BUTTON));
        mts.press(ProbeMTS::CART_BUTTON);
        CHECK(sent.empty());
    }
    mts.pick_row(0);
    REQUIRE(mts.enabled(ProbeMTS::CART_BUTTON));
    mts.press(ProbeMTS::CART_BUTTON);
    CHECK(only(ADD).listing_id == 41);
    const auto request = mts.pending_request();
    CHECK(request != 0);
    CHECK_FALSE(mts.enabled(ProbeMTS::CART_BUTTON)); // One action at a time.
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));

    wire.cart.insert(wire.cart.begin(), WireView::listing(41, POTION, 5, 1000, "Seller"));
    reply(request, wire.accepted());
    CHECK(mts.pending_request() == 0);
    CHECK(CashShop::get().message == "The listing is in your cart.");
    mts.pick_row(0);
    CHECK_FALSE(mts.enabled(ProbeMTS::CART_BUTTON));
    mts.pick_view(UIMTS::CART);
    CHECK(mts.shows(ProbeMTS::ROW));
    CHECK(mts.shows(ProbeMTS::ROW + 1));
    CHECK_FALSE(mts.shows(ProbeMTS::ROW + 2));
}

TEST_CASE("The Cart view buys the selected listing after confirming and removes it without asking")
{
    Fixture fixture;
    WireView wire = market_view();
    wire.cart = {WireView::listing(43, ORE, 10, 4000, "Other"), WireView::listing(41, POTION, 5, 1000, "Seller")};
    wire.nx = 1200;
    auto& mts = fixture.opened(UIMTS::CART, wire);
    mts.pick_row(0); // 4000 + 500 is more than 1200.
    CHECK(mts.line() == "Not enough NX Prepaid: 4500 NX needed.");
    CHECK(mts.line_red());
    CHECK_FALSE(mts.enabled(ProbeMTS::ACTION_BUTTON));
    CHECK(mts.enabled(ProbeMTS::CART_BUTTON)); // Removing needs no NX.

    mts.pick_row(1);
    CHECK(mts.line() == "Red Potion x5 from Seller: 1200 NX (price 1000 + fee 200)");
    mts.press(ProbeMTS::ACTION_BUTTON);
    REQUIRE(dialog());
    CHECK(sent.empty());
    confirm();
    const auto& bought = only(BUY);
    CHECK(bought.listing_id == 41);
    CHECK(bought.price == 1000);
    const auto request = mts.pending_request();
    wire.cart.pop_back(); // A sold listing leaves the cart.
    reply(request, wire.accepted());
    CHECK(mts.view() == UIMTS::CART);
    CHECK_FALSE(mts.shows(ProbeMTS::ROW + 1));

    sent.clear();
    mts.pick_row(0);
    mts.press(ProbeMTS::CART_BUTTON);
    CHECK_FALSE(dialog());
    CHECK(only(REMOVE).listing_id == 43);
    reply(mts.pending_request(), refused(UNAVAILABLE));
    CHECK(mts.pending_request() == 0);
    CHECK(CashShop::get().message == "The Maple Trading System is unavailable right now.");
    CHECK(mts.selected_row() == 0); // A refusal keeps the cart and the selection.
}

TEST_CASE("An entry accepted after the client gave up leaves the market and a late refusal changes nothing")
{
    Fixture fixture;
    auto& shop = CashShop::get();
    for (const bool accepted : {true, false})
    {
        CAPTURE(accepted);
        sent.clear();
        field().market_.clear();
        shop.trading = true;
        shop.state = CashShop::State::ENTERING;
        field().enter_market();
        REQUIRE(sent.size() == 1);
        CHECK(sent[0].body == ENTER);
        const uint64_t request = next_sequence - 1;
        CHECK(field().market_.at(request) == ENTER);
        shop.state = CashShop::State::CLOSED; // CashShop::update timed the entry out and kept the field.
        shop.trading = false;
        sent.clear();
        reply(request, accepted ? market_view().accepted() : refused(UNAVAILABLE));
        if (accepted)
        {
            REQUIRE(sent.size() == 1);
            CHECK(sent[0].body == LEAVE);
        }
        else
        {
            CHECK(sent.empty());
        }
        CHECK(shop.state == CashShop::State::CLOSED);
        CHECK(field().market_.empty());
    }
    // A page or action reply after leaving is still dropped.
    sent.clear();
    reply(market::buy(41, 1000), market_view().accepted());
    CHECK(sent.size() == 1);
    CHECK(sent[0].body == BUY);
}
