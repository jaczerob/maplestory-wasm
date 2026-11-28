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

// Tests arm the field, swap in an element-keeping UI state, set mesos and drive the quantity dialog's field.
#define private public
#include "client/Character/Inventory/Inventory.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/IO/Components/BagPane.h"
#include "client/IO/UITypes/UITrade.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/SocialState.h"
#include "client/Net/Trade.h"
#include "client/Util/Misc.h"

using namespace jrc;
using game::ClientEnvelope;
using game::SocialState;
using game::TypedField;

namespace
{
    // One sent envelope, with its strings copied before the caller's buffers go away.
    struct Sent
    {
        pb_size_t body = 0, command = 0;
        std::string name;
        kitty_game_v1_AnswerTradeInvite answer{};
        kitty_game_v1_OfferTradeItem offer{};
        int32_t meso = 0;
        size_t operation = 0;
    };

    std::vector<Sent> sent;
    // Bag contents by tab and slot: item ID and count. The inventory double reads them.
    std::map<std::pair<InventoryType::Id, int16_t>, std::pair<int32_t, int32_t>> bag_slots;
    std::vector<std::pair<Text::Color, std::string>> lines;
    uint64_t next_sequence = 1;
    // False makes the session refuse sends, as a closed socket does; random false fails operation IDs.
    bool connected = true, random_ok = true;

    constexpr int32_t PARTNER = 42, POTION = 2000000, ORE = 4010000, SWORD = 1302000;
    constexpr pb_size_t INVITE = kitty_game_v1_TradeCommand_invite_tag, ANSWER = kitty_game_v1_TradeCommand_answer_tag,
        OFFER_ITEM = kitty_game_v1_TradeCommand_offer_item_tag, OFFER_MESO = kitty_game_v1_TradeCommand_offer_meso_tag,
        CONFIRM = kitty_game_v1_TradeCommand_confirm_tag, CANCEL = kitty_game_v1_TradeCommand_cancel_tag;
    constexpr auto ACCEPTED = kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_ACCEPTED;
    constexpr auto REJECTED = kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_REJECTED;
    constexpr auto STALE = kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_STALE_ITEM;
    constexpr auto CONFLICT = kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_OPERATION_CONFLICT;
}

// The field's socket and the browser's random source: the trade seam's real builders run against them.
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
        if (cmd.which_body == kitty_game_v1_ClientEnvelope_trade_command_tag) {
            const auto& c = cmd.body.trade_command;
            copy.command = c.which_command;
            if (c.which_command == INVITE) copy.name = c.command.invite.name;
            if (c.which_command == ANSWER) copy.answer = c.command.answer;
            if (c.which_command == OFFER_ITEM) copy.offer = c.command.offer_item;
            if (c.which_command == OFFER_MESO) copy.meso = c.command.offer_meso.amount;
        }
        copy.operation = cmd.operation_id ? cmd.operation_id->size : 0;
        sent.push_back(copy);
        return connected ? next_sequence++ : 0;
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
    // Keeps emplaced elements like the game state, so the prompt and the window open for real.
    class KeepState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };

    struct OfferSpec
    {
        int32_t meso = 0;
        std::vector<kitty_game_v1_TradeItem> items;
        bool confirmed = false;
    };

    kitty_game_v1_TradeOffer wire(OfferSpec& spec)
    {
        return {spec.meso, static_cast<pb_size_t>(spec.items.size()), spec.items.data(), spec.confirmed};
    }

    // Applies a trade section built from temporaries and syncs as TypedField does.
    void apply_trade(const Inventory& inventory, bool room, int32_t partner_id = 0, const char* partner = "",
        OfferSpec own = {}, OfferSpec theirs = {}, const kitty_game_v1_TradeInvite* invite = nullptr)
    {
        kitty_game_v1_OwnerSocial social{};
        social.has_trade = true;
        if (invite)
        {
            social.trade.has_invite = true;
            social.trade.invite = *invite;
        }
        if (room)
        {
            social.trade.has_room = true;
            social.trade.room = {partner_id, const_cast<char*>(partner), true, wire(own), true, wire(theirs)};
        }
        REQUIRE(SocialState::get().apply(social));
        trade::sync(inventory);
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

    class ProbeTrade : public UITrade
    {
    public:
        static constexpr uint16_t OFFER = BT_OFFER, MESOS = BT_MESOS, CONFIRM_BUTTON = BT_CONFIRM, CANCEL_BUTTON = BT_CANCEL;

        using UITrade::bag_pane;
        using UITrade::offer_grid;
        using UITrade::own_offer;
        using UITrade::partner_offer;
        using UITrade::pending_request;
        using UITrade::select_tab;
        using UITrade::status;

        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }
        void pick(size_t slot) { tap(center(bag_pane().grid().slot_bounds(slot))); }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    ProbeTrade* window() { return static_cast<ProbeTrade*>(UI::get().get_element<UITrade>().get()); }

    struct Fixture
    {
        test_support::HudFixture hud;
        Inventory inventory;

        Fixture()
        {
            UI::get().state = std::make_unique<KeepState>();
            SocialState::get().clear();
            sent.clear();
            lines.clear();
            next_sequence = 1;
            connected = random_ok = true;
            TypedField::get().active_ = true;
            TypedField::get().trade_.clear();
            viewport(1280, 720);
            inventory.meso = 5000;
            bag_slots = {{{InventoryType::USE, 1}, {POTION, 30}}, {{InventoryType::USE, 4}, {POTION + 1, 1}},
                {{InventoryType::ETC, 2}, {ORE, 100}}};
        }
        ~Fixture() { UI::get().state = std::make_unique<UIStateNull>(); }

        // Opens the window for a joined partner and loads the Use tab.
        ProbeTrade& joined(OfferSpec own = {}, OfferSpec theirs = {})
        {
            apply_trade(inventory, true, PARTNER, "Friend", std::move(own), std::move(theirs));
            auto* trade = window();
            REQUIRE(trade);
            trade->update_screen(Constants::viewwidth(), Constants::viewheight());
            trade->select_tab(1);
            trade->update();
            return *trade;
        }
    };

    // Exactly one trade command was sent; returns it.
    const Sent& only(pb_size_t command)
    {
        REQUIRE(sent.size() == 1);
        CHECK(sent[0].body == kitty_game_v1_ClientEnvelope_trade_command_tag);
        CHECK(sent[0].command == command);
        CHECK(sent[0].operation == (command == CONFIRM ? 16u : 0u));
        return sent[0];
    }
}

TEST_CASE("Invite sends the name within 1-13 bytes and refuses empty, long and control names unsent")
{
    Fixture fixture;
    CHECK(trade::invite("Friend") == 1);
    CHECK(only(INVITE).name == "Friend");
    CHECK(TypedField::get().trade_.at(1) == INVITE);
    sent.clear();
    CHECK(trade::invite(std::string(13, 'a')) == 2);
    CHECK(only(INVITE).name == std::string(13, 'a'));
    sent.clear();
    for (const auto& name : {std::string(), std::string(14, 'a'), std::string("Fri\nend"), std::string("\x7f")})
    {
        CAPTURE(name);
        CHECK(trade::invite(name) == 0);
    }
    CHECK(sent.empty());
}

TEST_CASE("Answer, offers, confirm and cancel build their bodies, out-of-range arguments send nothing")
{
    Fixture fixture;
    CHECK(trade::answer(PARTNER, 99, true));
    CHECK(only(ANSWER).answer.inviter_id == PARTNER);
    CHECK(sent[0].answer.invitation_id == 99);
    CHECK(sent[0].answer.accept);
    sent.clear();
    CHECK(trade::answer(PARTNER, 99, false));
    CHECK_FALSE(only(ANSWER).answer.accept);
    sent.clear();
    CHECK(trade::answer(0, 99, true) == 0);
    CHECK(trade::answer(-1, 99, true) == 0);
    CHECK(trade::answer(PARTNER, 0, true) == 0);
    CHECK(sent.empty());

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
        CHECK(trade::offer_item(tab, 3, POTION));
        const auto& offer = only(OFFER_ITEM).offer;
        CHECK(offer.has_source);
        CHECK(offer.source.inventory_kind == kind);
        CHECK(offer.source.slot == 3);
        CHECK(offer.item_id == POTION);
    }
    sent.clear();
    CHECK(trade::offer_item(InventoryType::EQUIP, std::numeric_limits<int16_t>::max(), SWORD));
    CHECK(only(OFFER_ITEM).offer.source.slot == std::numeric_limits<int16_t>::max());
    sent.clear();
    CHECK(trade::offer_item(InventoryType::EQUIPPED, 1, SWORD) == 0);
    CHECK(trade::offer_item(InventoryType::NONE, 1, SWORD) == 0);
    CHECK(trade::offer_item(InventoryType::USE, 0, POTION) == 0);
    CHECK(trade::offer_item(InventoryType::USE, -1, POTION) == 0);
    CHECK(trade::offer_item(InventoryType::USE, 1, 0) == 0);
    CHECK(sent.empty());

    for (const int32_t amount : {1, std::numeric_limits<int32_t>::max()})
    {
        sent.clear();
        CHECK(trade::offer_meso(amount));
        CHECK(only(OFFER_MESO).meso == amount);
    }
    sent.clear();
    CHECK(trade::offer_meso(0) == 0);
    CHECK(trade::offer_meso(-5) == 0);
    CHECK(sent.empty());

    CHECK(trade::confirm());
    only(CONFIRM);
    sent.clear();
    CHECK(trade::cancel());
    only(CANCEL);
}

TEST_CASE("Only confirm carries an operation ID, no random source, an inactive field or a closed socket send nothing")
{
    Fixture fixture;
    random_ok = false;
    CHECK(trade::confirm() == 0);
    CHECK(sent.empty());
    CHECK(trade::cancel());
    only(CANCEL);
    random_ok = true;

    sent.clear();
    TypedField::get().active_ = false;
    CHECK(trade::invite("Friend") == 0);
    CHECK(trade::confirm() == 0);
    CHECK(sent.empty());

    TypedField::get().active_ = true;
    TypedField::get().trade_.clear();
    connected = false;
    CHECK(trade::offer_meso(10) == 0);
    CHECK(sent.size() == 1);
    CHECK(TypedField::get().trade_.empty());
}

TEST_CASE("Results answer only pending commands, refusals print red status lines with the command's text")
{
    Fixture fixture;
    const auto invite = trade::invite("Friend");
    TypedField::get().trade_result(invite + 100, REJECTED);
    CHECK(lines.empty());
    TypedField::get().trade_result(invite, ACCEPTED);
    CHECK(lines.empty());
    CHECK(TypedField::get().trade_.empty());
    TypedField::get().trade_result(invite, REJECTED);
    CHECK(lines.empty());

    const std::pair<uint64_t, std::string> refusals[] = {
        {trade::invite("Friend"), "That character cannot trade right now."},
        {trade::answer(PARTNER, 5, true), "That trade invitation is no longer open."},
        {trade::offer_item(InventoryType::USE, 1, POTION), "That item cannot be offered."},
        {trade::offer_meso(10), "Those mesos cannot be offered."},
        {trade::confirm(), "The trade cannot be confirmed yet."},
        {trade::cancel(), "The trade could not be cancelled."}};
    for (const auto& [request, text] : refusals)
    {
        CAPTURE(text);
        lines.clear();
        TypedField::get().trade_result(request, REJECTED);
        REQUIRE(lines.size() == 1);
        CHECK(lines[0].first == Text::RED);
        CHECK(lines[0].second == text);
    }

    lines.clear();
    TypedField::get().trade_result(trade::offer_item(InventoryType::USE, 1, POTION), STALE);
    TypedField::get().trade_result(trade::confirm(), CONFLICT);
    CHECK(lines == std::vector<std::pair<Text::Color, std::string>>{{Text::RED, "That item has moved. Pick it again."},
        {Text::RED, "That confirmation conflicted with an earlier one."}});
}

TEST_CASE("Every TradeNotice prints its outcome, only a failed settlement is red")
{
    Fixture fixture;
    const std::tuple<kitty_game_v1_TradeNoticeKind, Text::Color, const char*> notices[] = {
        {kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_COMPLETED, Text::WHITE, "The trade is complete."},
        {kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_CANCELLED, Text::WHITE, "The trade was cancelled."},
        {kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_DECLINED, Text::WHITE, "Your trade invitation was declined."},
        {kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_FAILED, Text::RED, "The trade failed. Both offers were returned."},
        {kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_UNSPECIFIED, Text::RED, "The trade failed. Both offers were returned."}};
    for (const auto& [kind, color, text] : notices)
    {
        CAPTURE(text);
        lines.clear();
        TypedField::get().trade_notice(kind);
        REQUIRE(lines.size() == 1);
        CHECK(lines[0].first == color);
        CHECK(lines[0].second == text);
    }
}

TEST_CASE("A new invitation prompts once with Accept and Decline, which answer it with its IDs")
{
    Fixture fixture;
    kitty_game_v1_TradeInvite invite{PARTNER, const_cast<char*>("Friend"), 1001, 0};
    apply_trade(fixture.inventory, false, 0, "", {}, {}, &invite);
    auto prompt = UI::get().get_element<UIYesNo>();
    REQUIRE(prompt);
    CHECK(prompt->is_active());
    CHECK(prompt->message_text == "Friend wants to trade with you.");
    CHECK_FALSE(UI::get().get_element<UITrade>());
    prompt->send_key(KeyAction::RETURN, true, false);
    const auto& answer = only(ANSWER).answer;
    CHECK(answer.inviter_id == PARTNER);
    CHECK(answer.invitation_id == 1001);
    CHECK(answer.accept);

    // The same invitation in a later section does not prompt again.
    sent.clear();
    apply_trade(fixture.inventory, false, 0, "", {}, {}, &invite);
    CHECK_FALSE(UI::get().get_element<UIYesNo>()->is_active());

    // A nameless new invitation prompts, and Escape declines it.
    kitty_game_v1_TradeInvite next{PARTNER + 1, nullptr, 1002, 0};
    apply_trade(fixture.inventory, false, 0, "", {}, {}, &next);
    prompt = UI::get().get_element<UIYesNo>();
    REQUIRE(prompt->is_active());
    CHECK(prompt->message_text == "Someone wants to trade with you.");
    prompt->send_key(0, true, true);
    CHECK(only(ANSWER).answer.inviter_id == PARTNER + 1);
    CHECK_FALSE(sent[0].answer.accept);
}

TEST_CASE("A room opens the window, a closed room hides it without a command, and no section leaves it alone")
{
    Fixture fixture;
    apply_trade(fixture.inventory, false);
    CHECK_FALSE(UI::get().get_element<UITrade>());

    apply_trade(fixture.inventory, true);
    auto* trade = window();
    REQUIRE(trade);
    CHECK(trade->is_active());
    trade->update();
    CHECK(trade->partner_offer().name == "Waiting for a partner");
    CHECK(trade->status() == "Waiting for a partner to join.");
    CHECK_FALSE(trade->enabled(ProbeTrade::CONFIRM_BUTTON));
    CHECK(trade->enabled(ProbeTrade::MESOS));
    CHECK_FALSE(trade->enabled(ProbeTrade::OFFER));

    // A later section for the same room keeps the window.
    apply_trade(fixture.inventory, true, PARTNER, "Friend");
    CHECK(window() == trade);
    trade->update();
    CHECK(trade->partner_offer().name == "Friend");
    CHECK(trade->enabled(ProbeTrade::CONFIRM_BUTTON));

    apply_trade(fixture.inventory, false);
    CHECK_FALSE(trade->is_active());
    CHECK(sent.empty());
    apply_trade(fixture.inventory, false);
    CHECK_FALSE(trade->is_active());

    // A room after the window closed opens a fresh one.
    apply_trade(fixture.inventory, true, PARTNER, "Friend");
    REQUIRE(window());
    CHECK(window()->is_active());
}

TEST_CASE("Both offers show their stacks, mesos and confirmation, and an empty offer says so")
{
    Fixture fixture;
    auto& trade = fixture.joined({250, {{POTION, 30}}, false}, {1234567, {{ORE, 100}, {SWORD, 1}}, true});
    CHECK(trade.own_offer().name == "You");
    CHECK(trade.own_offer().meso == 250);
    CHECK(trade.own_offer().items == std::vector<std::pair<int32_t, int32_t>>{{POTION, 30}});
    CHECK(trade.partner_offer().items == std::vector<std::pair<int32_t, int32_t>>{{ORE, 100}, {SWORD, 1}});
    CHECK(trade.offer_grid(true).size() == 1);
    CHECK(trade.offer_grid(false).size() == 2);
    for (const auto text : {"You", "Friend - Confirmed", "250 mesos", "1,234,567 mesos", "Trade", "Bag", "5,000 mesos",
         "Friend confirmed. Confirm to trade.", "30", "100"})
    {
        CAPTURE(text);
        CHECK(trade.drew(text));
    }
    CHECK_FALSE(trade.drew("No offer yet"));

    auto& empty = fixture.joined();
    CHECK(empty.drew("No offer yet"));
    CHECK(empty.status() == "Offer items or mesos, then confirm.");
}

TEST_CASE("Offer sends the selected whole stack once and waits, the result or a moved stack updates the window")
{
    Fixture fixture;
    auto& trade = fixture.joined();
    REQUIRE(trade.bag_pane().items().size() == 2);
    trade.press(ProbeTrade::OFFER);
    CHECK(sent.empty());

    trade.pick(0);
    trade.update();
    REQUIRE(trade.enabled(ProbeTrade::OFFER));
    trade.press(ProbeTrade::OFFER);
    const auto& offer = only(OFFER_ITEM).offer;
    CHECK(offer.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE);
    CHECK(offer.source.slot == 1);
    CHECK(offer.item_id == POTION);
    CHECK(trade.status() == "Sending...");
    trade.update();
    for (const auto id : {ProbeTrade::OFFER, ProbeTrade::MESOS, ProbeTrade::CONFIRM_BUTTON})
        CHECK_FALSE(trade.enabled(id));
    CHECK(trade.enabled(ProbeTrade::CANCEL_BUTTON));
    trade.press(ProbeTrade::OFFER);
    CHECK(sent.size() == 1);

    // Another request's reply changes nothing; this one's refusal shows in the window and the status line.
    TypedField::get().trade_result(trade.pending_request() + 1, STALE);
    CHECK(trade.pending_request() != 0);
    TypedField::get().trade_result(trade.pending_request(), STALE);
    CHECK(trade.pending_request() == 0);
    CHECK(trade.status() == "That item has moved. Pick it again.");
    CHECK(lines.size() == 1);

    // Accepted: the server's inventory delta empties the slot, the Bag reloads without a selection.
    trade.update();
    trade.press(ProbeTrade::OFFER);
    TypedField::get().trade_result(trade.pending_request(), ACCEPTED);
    CHECK(trade.status() == "Offer items or mesos, then confirm.");
    bag_slots.erase({InventoryType::USE, 1});
    trade.update();
    CHECK(trade.bag_pane().items().size() == 1);
    CHECK_FALSE(trade.bag_pane().selected());
    CHECK_FALSE(trade.enabled(ProbeTrade::OFFER));
}

TEST_CASE("Desktop double-click offers the selection, touch needs Offer, the tabs switch the Bag")
{
    Fixture fixture;
    auto& trade = fixture.joined();
    trade.pick(1);
    CHECK(sent.empty());
    trade.pick(1);
    CHECK(only(OFFER_ITEM).offer.item_id == POTION + 1);
    CHECK(only(OFFER_ITEM).offer.source.slot == 4);

    sent.clear();
    TypedField::get().trade_result(trade.pending_request(), ACCEPTED);
    viewport(568, 320, true);
    auto& touch = fixture.joined();
    touch.pick(0);
    touch.pick(0);
    CHECK(sent.empty());
    CHECK(touch.bag_pane().selected()->id == POTION);

    touch.select_tab(3);
    touch.update();
    CHECK(touch.bag_pane().tab() == InventoryType::ETC);
    REQUIRE(touch.bag_pane().items().size() == 1);
    CHECK(touch.bag_pane().items()[0].id == ORE);
    CHECK_FALSE(touch.bag_pane().selected());
    touch.pick(0);
    touch.update();
    touch.press(ProbeTrade::OFFER);
    CHECK(only(OFFER_ITEM).offer.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_ETC);
}

TEST_CASE("Nine offered stacks disable Offer")
{
    Fixture fixture;
    OfferSpec full;
    full.items.assign(trade::MAX_ITEMS, {ORE, 1});
    auto& trade = fixture.joined(full);
    trade.bag_pane().grid().select(0);
    trade.update();
    CHECK_FALSE(trade.enabled(ProbeTrade::OFFER));
    trade.press(ProbeTrade::OFFER);
    CHECK(sent.empty());

    OfferSpec eight;
    eight.items.assign(trade::MAX_ITEMS - 1, {ORE, 1});
    auto& room = fixture.joined(eight);
    room.bag_pane().grid().select(0);
    room.update();
    CHECK(room.enabled(ProbeTrade::OFFER));
}

TEST_CASE("Mesos asks for an amount up to the carried mesos and offers it, none carried disables it")
{
    Fixture fixture;
    auto& trade = fixture.joined();
    trade.press(ProbeTrade::MESOS);
    auto amount = UI::get().get_element<UIEnterNumber>();
    REQUIRE(amount);
    CHECK(amount->max == 5000);
    amount->numfield.change_text("5001");
    amount->send_key(KeyAction::RETURN, true, false);
    CHECK(sent.empty());
    amount->numfield.change_text("400");
    amount->send_key(KeyAction::RETURN, true, false);
    CHECK(only(OFFER_MESO).meso == 400);
    CHECK(trade.status() == "Sending...");

    // A dialog answered after the window started waiting, or closed, sends nothing more.
    sent.clear();
    trade.offer_meso(10);
    CHECK(sent.empty());
    TypedField::get().trade_result(trade.pending_request(), ACCEPTED);
    trade.hide();
    trade.offer_meso(10);
    CHECK(sent.empty());

    fixture.inventory.meso = static_cast<int64_t>(std::numeric_limits<int32_t>::max()) + 10;
    auto& rich = fixture.joined();
    rich.press(ProbeTrade::MESOS);
    CHECK(UI::get().get_element<UIEnterNumber>()->max == std::numeric_limits<int32_t>::max());

    fixture.inventory.meso = 0;
    auto& poor = fixture.joined();
    UI::get().get_element<UIEnterNumber>()->deactivate();
    CHECK_FALSE(poor.enabled(ProbeTrade::MESOS));
    poor.press(ProbeTrade::MESOS);
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>()->is_active());
}

TEST_CASE("Confirm locks: offers stop, the note follows both confirmations, and Confirm needs a partner")
{
    Fixture fixture;
    auto& trade = fixture.joined();
    trade.press(ProbeTrade::CONFIRM_BUTTON);
    only(CONFIRM);
    TypedField::get().trade_result(trade.pending_request(), ACCEPTED);

    auto& mine = fixture.joined({0, {}, true}, {});
    mine.pick(0);
    mine.update();
    for (const auto id : {ProbeTrade::OFFER, ProbeTrade::MESOS, ProbeTrade::CONFIRM_BUTTON})
        CHECK_FALSE(mine.enabled(id));
    CHECK(mine.status() == "Waiting for Friend to confirm.");
    CHECK(mine.drew("You - Confirmed"));

    auto& theirs = fixture.joined({}, {0, {}, true});
    theirs.pick(0);
    theirs.update();
    CHECK_FALSE(theirs.enabled(ProbeTrade::OFFER));
    CHECK_FALSE(theirs.enabled(ProbeTrade::MESOS));
    CHECK(theirs.enabled(ProbeTrade::CONFIRM_BUTTON));
    CHECK(theirs.status() == "Friend confirmed. Confirm to trade.");

    auto& both = fixture.joined({0, {}, true}, {0, {}, true});
    CHECK(both.status() == "Completing the trade...");

    // A refused confirmation re-enables it with the reason.
    sent.clear();
    auto& refused = fixture.joined();
    refused.press(ProbeTrade::CONFIRM_BUTTON);
    TypedField::get().trade_result(refused.pending_request(), CONFLICT);
    refused.update();
    CHECK(refused.status() == "That confirmation conflicted with an earlier one.");
    CHECK(refused.enabled(ProbeTrade::CONFIRM_BUTTON));
}

TEST_CASE("Cancel, Close and Escape cancel the trade and hide, an unsendable cancel still hides with a red line")
{
    Fixture fixture;
    fixture.joined().press(ProbeTrade::CANCEL_BUTTON);
    only(CANCEL);
    CHECK_FALSE(window()->is_active());

    sent.clear();
    auto& escaped = fixture.joined();
    escaped.send_key(0, true, true);
    only(CANCEL);
    CHECK_FALSE(escaped.is_active());

    sent.clear();
    TypedField::get().active_ = false;
    auto& offline = fixture.joined();
    offline.press(ProbeTrade::CANCEL_BUTTON);
    CHECK(sent.empty());
    CHECK_FALSE(offline.is_active());
    CHECK(lines == std::vector<std::pair<Text::Color, std::string>>{{Text::RED, "The trade could not be cancelled."}});

    // Hiding for a closed room drops the pending command, so a late reply is ignored.
    TypedField::get().active_ = true;
    auto& closing = fixture.joined();
    closing.press(ProbeTrade::CONFIRM_BUTTON);
    const auto request = closing.pending_request();
    apply_trade(fixture.inventory, false);
    CHECK(closing.pending_request() == 0);
    lines.clear();
    TypedField::get().trade_result(request, ACCEPTED);
    CHECK(lines.empty());
}

TEST_CASE("A declined invitation shows in the open window, which stays open for Cancel")
{
    Fixture fixture;
    apply_trade(fixture.inventory, true);
    auto* trade = window();
    trade->update();
    TypedField::get().trade_notice(kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_DECLINED);
    trade->update();
    CHECK(trade->is_active());
    CHECK(trade->status() == "Your trade invitation was declined.");
    CHECK(trade->drew("Your trade invitation was declined."));
}

TEST_CASE("Offers, Bag and buttons fit the card at desktop and phone sizes without overlap")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        OfferSpec many;
        many.items.assign(trade::MAX_ITEMS, {ORE, 2});
        auto& trade = fixture.joined(many, many);
        const auto bounds = trade.get_bounds();
        const auto bag = trade.bag_pane().area();
        CHECK(inside(bounds, bag));
        for (const auto id : {ProbeTrade::OFFER, ProbeTrade::MESOS, ProbeTrade::CONFIRM_BUTTON, ProbeTrade::CANCEL_BUTTON})
        {
            CAPTURE(id);
            CHECK(inside(bounds, trade.area(id)));
            CHECK(trade.area(id).height() >= Constants::ui_pixels(44));
        }
        for (const auto id : {ProbeTrade::OFFER, ProbeTrade::MESOS}) CHECK(inside(bag, trade.area(id)));
        for (const auto id : {ProbeTrade::CONFIRM_BUTTON, ProbeTrade::CANCEL_BUTTON})
        {
            CHECK(trade.area(id).r() <= bag.l());
            CHECK_FALSE(trade.area(id).overlaps(trade.area(id == ProbeTrade::CONFIRM_BUTTON ? ProbeTrade::CANCEL_BUTTON :
                ProbeTrade::CONFIRM_BUTTON)));
        }
        CHECK(inside(bag, trade.bag_pane().grid().slot_bounds(0)));
        CHECK_FALSE(trade.bag_pane().grid().slot_bounds(0).overlaps(trade.area(ProbeTrade::OFFER)));
        CHECK_FALSE(trade.bag_pane().grid().slot_bounds(0).overlaps(trade.area(ProbeTrade::MESOS)));
        // One full row per offer stays visible, partner above owner, both above the buttons.
        const auto partner = trade.offer_grid(false).slot_bounds(0), own = trade.offer_grid(true).slot_bounds(0);
        CHECK(inside(bounds, partner));
        CHECK(inside(bounds, own));
        CHECK(partner.r() <= bag.l());
        CHECK(partner.b() <= own.t());
        CHECK(own.b() <= trade.area(ProbeTrade::CONFIRM_BUTTON).t());
        CHECK(partner.height() == Constants::ui_pixels(52));
    }
}

TEST_CASE("The Bag pane polls its tab: counts, equipment without counts, kept and cleared selections, mesos")
{
    Fixture fixture;
    bag_slots[{InventoryType::EQUIP, 2}] = {SWORD, 1};
    BagPane bag(fixture.inventory);
    bag.set_area({100, 500, 50, 400});
    CHECK(inside(bag.area(), bag.header()));
    CHECK(inside(bag.area(), bag.footer()));
    CHECK(bag.header().b() < bag.footer().t());
    CHECK(bag.header().height() == Constants::ui_pixels(44));
    CHECK(bag.tab() == InventoryType::EQUIP);
    CHECK(bag.grid().size() == 0);

    bag.update();
    REQUIRE(bag.items().size() == 1);
    CHECK(bag.items()[0].id == SWORD);
    CHECK(bag.items()[0].slot == 2);
    CHECK_FALSE(bag.selected());
    bag.grid().select(0);
    bag.update();
    CHECK(bag.selected()->id == SWORD);

    bag.set_tab(InventoryType::USE);
    CHECK_FALSE(bag.selected());
    bag.update();
    REQUIRE(bag.items().size() == 2);
    CHECK(bag.items()[0].count == 30);
    bag.grid().select(1);
    CHECK(bag.selected()->slot == 4);
    bag.grid().select(5);
    CHECK_FALSE(bag.selected());

    // A count change reloads and clears the selection; counts draw only above one.
    bag.grid().select(0);
    bag_slots[{InventoryType::USE, 1}].second = 12;
    bag.update();
    CHECK(bag.items()[0].count == 12);
    CHECK_FALSE(bag.selected());
    test_support::drawn_text.clear();
    bag.draw(bag.area().r());
    const auto drawn = [](const char* text) {
        return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), std::string(text));
    };
    CHECK(drawn("Bag") == 1);
    CHECK(drawn("5,000 mesos") == 1);
    CHECK(drawn("12") > 0);
    CHECK(drawn("1") == 0);

    fixture.inventory.meso = 7;
    bag.update();
    test_support::drawn_text.clear();
    bag.draw(bag.area().r());
    CHECK(drawn("7 mesos") == 1);
}
