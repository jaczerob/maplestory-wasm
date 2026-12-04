#include <doctest/doctest.h>

#include <algorithm>
#include <climits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests arm the field, swap in an element-keeping UI state, read pending commands and drive the dialogs' fields.
#define private public
#include "client/Character/Inventory/Inventory.h"
#include "client/Data/ItemData.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Constants.h"
#include "client/IO/UITypes/UIMailbox.h"
#include "client/Net/Messaging.h"
#include "client/Net/Mailbox.h"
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
        std::string recipient, message;
        int32_t meso = 0, item_id = 0, quantity = 0, parcel_id = 0;
        bool has_source = false;
        kitty_game_v1_InventorySlot source{};
    };

    std::vector<Sent> sent;
    // Bag contents by tab and slot: item ID and count. The inventory double reads them.
    std::map<std::pair<InventoryType::Id, int16_t>, std::pair<int32_t, int32_t>> bag_slots;
    std::vector<std::pair<Text::Color, std::string>> lines;
    uint64_t next_sequence = 1;
    uint8_t next_operation = 1;
    // False makes the session refuse sends, as a closed socket does; false ids_ready refuses operation IDs.
    bool connected = true, ids_ready = true;

    constexpr int32_t POTION = 2000000, ELIXIR = 2000004, ORE = 4010000, SWORD = 1302000, CAPE = 1102000, GIFT = 5150000;
    constexpr pb_size_t OPEN = kitty_game_v1_ClientEnvelope_open_mailbox_tag, SEND = kitty_game_v1_ClientEnvelope_send_parcel_tag,
        CLAIM = kitty_game_v1_ClientEnvelope_claim_parcel_tag, RETURN = kitty_game_v1_ClientEnvelope_return_parcel_tag,
        DISCARD = kitty_game_v1_ClientEnvelope_delete_parcel_tag;
    constexpr auto ACCEPTED = kitty_game_v1_MailRejection_MAIL_REJECTION_UNSPECIFIED;
    constexpr auto REFUSED = kitty_game_v1_MailRejection_MAIL_REJECTION_REFUSED;
    constexpr auto NO_MESO = kitty_game_v1_MailRejection_MAIL_REJECTION_NOT_ENOUGH_MESO;
    constexpr auto NO_SPACE = kitty_game_v1_MailRejection_MAIL_REJECTION_NO_SPACE;
    constexpr auto NO_RECIPIENT = kitty_game_v1_MailRejection_MAIL_REJECTION_RECIPIENT_UNAVAILABLE;
    constexpr auto GONE = kitty_game_v1_MailRejection_MAIL_REJECTION_PARCEL_UNAVAILABLE;
    constexpr auto STALE = kitty_game_v1_MailRejection_MAIL_REJECTION_STALE_ITEM;
    constexpr auto CONFLICT = kitty_game_v1_MailRejection_MAIL_REJECTION_OPERATION_CONFLICT;
    constexpr auto UNAVAILABLE = kitty_game_v1_MailRejection_MAIL_REJECTION_UNAVAILABLE;

    using Lines = std::vector<std::pair<Text::Color, std::string>>;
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
        case SEND: {
            const auto& p = cmd.body.send_parcel;
            copy.recipient = p.recipient_name;
            copy.message = p.message ? p.message : "";
            copy.meso = p.meso;
            copy.has_source = p.has_source;
            copy.source = p.source;
            copy.item_id = p.item_id;
            copy.quantity = p.quantity;
            break;
        }
        case CLAIM: copy.parcel_id = cmd.body.claim_parcel.parcel_id; break;
        case RETURN: copy.parcel_id = cmd.body.return_parcel.parcel_id; break;
        case DISCARD: copy.parcel_id = cmd.body.delete_parcel.parcel_id; break;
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

    // Wire mailbox storage: the nanopb view points into these vectors.
    struct WireBox
    {
        std::vector<kitty_game_v1_Parcel> parcels;
        std::vector<kitty_game_v1_CashLockerEntry> gifts;

        WireBox& parcel(int32_t id, const char* sender, int32_t meso, const char* message, int32_t item_id = 0,
            int32_t quantity = 0)
        {
            kitty_game_v1_Parcel p{};
            p.parcel_id = id;
            p.sender_name = const_cast<char*>(sender);
            p.meso = meso;
            p.message = const_cast<char*>(message);
            p.sent_unix_ms = 1700000000000;
            p.has_item = item_id != 0;
            p.item.item_id = item_id;
            p.item.quantity = quantity;
            parcels.push_back(p);
            return *this;
        }

        WireBox& gift(int32_t item_id, const char* from, const char* message)
        {
            kitty_game_v1_CashLockerEntry g{};
            g.item_id = item_id;
            g.quantity = 1;
            g.gift_from = const_cast<char*>(from);
            g.gift_message = const_cast<char*>(message);
            gifts.push_back(g);
            return *this;
        }

        kitty_game_v1_Mailbox wire()
        {
            return {static_cast<pb_size_t>(parcels.size()), parcels.data(), static_cast<pb_size_t>(gifts.size()), gifts.data()};
        }
    };

    // Two item parcels, a meso parcel and a gift.
    WireBox full_box()
    {
        WireBox box;
        box.parcel(101, "Bob", 100, "for you", ORE, 4).parcel(102, "Ann", 50, "").parcel(103, "Cid", 0, "a sword", SWORD, 1)
            .gift(GIFT, "Dee", "enjoy");
        return box;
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

    class ProbeMail : public UIMailbox
    {
    public:
        static constexpr uint16_t CLAIM_BUTTON = BT_CLAIM, RETURN_BUTTON = BT_RETURN, DELETE_BUTTON = BT_DELETE,
            MESOS_BUTTON = BT_MESOS, SEND_BUTTON = BT_SEND;

        using UIMailbox::bag_pane;
        using UIMailbox::bag_tabs;
        using UIMailbox::body;
        using UIMailbox::cost;
        using UIMailbox::cost_line;
        using UIMailbox::empty_line;
        using UIMailbox::item_line;
        using UIMailbox::mail_list;
        using UIMailbox::message_field;
        using UIMailbox::meso;
        using UIMailbox::pending_request;
        using UIMailbox::recipient_field;
        using UIMailbox::select_tab;
        using UIMailbox::shown_box;
        using UIMailbox::status;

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
        void pick_row(size_t row) { tap(center(mail_list().row_bounds(row))); }
        void pick_slot(size_t slot) { tap(center(bag_pane().grid().slot_bounds(slot))); }
        // The bag loads the tab's slots on update.
        void pick_tab(size_t tab)
        {
            tap(center(bag_tabs().segment_bounds(tab)));
            update();
        }
        void type(const std::string& name)
        {
            recipient_field().set_text(name);
            update();
        }
    };

    ProbeMail* window() { return static_cast<ProbeMail*>(UI::get().get_element<UIMailbox>().get()); }

    // The active quantity dialog, or null.
    UIEnterNumber* number_dialog()
    {
        auto dialog = UI::get().get_element<UIEnterNumber>();
        return dialog && dialog->is_active() ? dialog.get() : nullptr;
    }

    void answer(UIEnterNumber& dialog, const std::string& value)
    {
        dialog.numfield.change_text(value);
        dialog.send_key(KeyAction::RETURN, true, false);
    }

    TypedField& field() { return TypedField::get(); }

    // Answers the window's pending command as TypedField does.
    void reply(ProbeMail& mail, kitty_game_v1_MailRejection reason, WireBox box = {})
    {
        auto wire = box.wire();
        field().mail_result(mail.pending_request(), reason, reason == ACCEPTED ? &wire : nullptr);
        mail.update();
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
            next_operation = 1;
            connected = true;
            ids_ready = true;
            field().active_ = true;
            field().mail_.clear();
            const_cast<ItemData&>(ItemData::get(POTION)).name = "Red Potion";
            viewport(1280, 720);
            inventory.meso = 100000;
            bag_slots = {{{InventoryType::USE, 1}, {POTION, 30}}, {{InventoryType::USE, 4}, {ELIXIR, 1}},
                {{InventoryType::ETC, 2}, {ORE, 100}}, {{InventoryType::EQUIP, 3}, {SWORD, 1}}};
        }
        ~Fixture() { UI::get().state = std::make_unique<UIStateNull>(); }

        // The shown mailbox on tab, its OpenMailbox answered with box.
        ProbeMail& opened(WireBox box = full_box(), size_t tab = UIMailbox::RECEIVED)
        {
            mailbox::show(inventory);
            auto* mail = window();
            REQUIRE(mail);
            mail->update_screen(Constants::viewwidth(), Constants::viewheight());
            mail->update();
            reply(*mail, ACCEPTED, std::move(box));
            mail->select_tab(tab);
            mail->update();
            sent.clear();
            lines.clear();
            return *mail;
        }
        // The Send tab with Friend typed.
        ProbeMail& sending()
        {
            auto& mail = opened(WireBox{}, UIMailbox::SEND);
            mail.type("Friend");
            return mail;
        }
    };

    // Exactly one mail command was sent; returns it.
    const Sent& only(pb_size_t body)
    {
        REQUIRE(sent.size() == 1);
        CHECK(sent[0].body == body);
        CHECK(sent[0].operation == (body != OPEN));
        return sent[0];
    }
}

TEST_CASE("Fees add the server's trade fee bands to the 5,000 meso delivery fee")
{
    const std::pair<int32_t, int64_t> cases[] = {{0, 5000}, {1, 5000}, {99'999, 5000}, {100'000, 5800}, {999'999, 12'999},
        {1'000'000, 23'000}, {4'999'999, 94'999}, {5'000'000, 155'000}, {9'999'999, 304'999}, {10'000'000, 405'000},
        {24'999'999, 1'004'999}, {25'000'000, 1'255'000}, {99'999'999, 5'004'999}, {100'000'000, 6'005'000},
        {INT32_MAX, 128'854'018}};
    for (const auto& [meso, fee] : cases)
    {
        CAPTURE(meso);
        CHECK(mailbox::fee(meso) == fee);
    }
    CHECK(mailbox::recipient_name("  Friend ") == "Friend");
    CHECK(mailbox::recipient_name("   ").empty());
    CHECK(mailbox::recipient_name("A B") == "A B");
}

TEST_CASE("Open carries no operation ID; nothing is sent from an inactive field or kept from a closed socket")
{
    Fixture fixture;
    CHECK(mailbox::open() == 1);
    only(OPEN);
    CHECK(field().mail_.at(1) == OPEN);

    sent.clear();
    field().active_ = false;
    CHECK(mailbox::open() == 0);
    CHECK(sent.empty());

    field().active_ = true;
    connected = false;
    CHECK(mailbox::open() == 0);
    CHECK(sent.size() == 1);
    CHECK(field().mail_.size() == 1);
}

TEST_CASE("Send carries an item, meso, a trimmed recipient and a fresh operation ID")
{
    Fixture fixture;
    CHECK(mailbox::send(" Friend ", InventoryType::ETC, 2, ORE, 4, 100, "for you") == 1);
    const auto& item = only(SEND);
    CHECK(item.recipient == "Friend");
    CHECK(item.message == "for you");
    CHECK(item.meso == 100);
    CHECK(item.has_source);
    CHECK(item.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_ETC);
    CHECK(item.source.slot == 2);
    CHECK(item.item_id == ORE);
    CHECK(item.quantity == 4);
    CHECK(field().mail_.at(1) == SEND);
    const auto first_operation = item.operation_byte;

    sent.clear();
    CHECK(mailbox::send("Away", InventoryType::NONE, 0, 0, 0, 50, "") == 2);
    const auto& meso = only(SEND);
    CHECK_FALSE(meso.has_source);
    CHECK(meso.item_id == 0);
    CHECK(meso.quantity == 0);
    CHECK(meso.meso == 50);
    CHECK(meso.operation_byte != first_operation);

    // Every bag tab sends its item; an item alone needs no meso.
    for (const auto tab : {InventoryType::EQUIP, InventoryType::USE, InventoryType::SETUP, InventoryType::CASH})
    {
        CAPTURE(tab);
        sent.clear();
        CHECK(mailbox::send("Friend", tab, 1, SWORD, 1, 0, ""));
        CHECK(only(SEND).has_source);
        CHECK(sent[0].meso == 0);
    }
}

TEST_CASE("Send refuses names, notes, meso and items outside the wire bounds and sends nothing")
{
    Fixture fixture;
    CHECK(mailbox::send(std::string(13, 'a'), InventoryType::NONE, 0, 0, 0, 1, std::string(200, 'b')));
    sent.clear();
    CHECK(mailbox::send("Friend", InventoryType::NONE, 0, 0, 0, 2'000'000'000, ""));
    sent.clear();
    field().mail_.clear();

    struct Case { const char* why; std::string name, note; InventoryType::Id tab; int16_t slot; int32_t item, quantity, meso; };
    const Case cases[] = {
        {"empty name", "", "", InventoryType::NONE, 0, 0, 0, 10},
        {"spaces", "   ", "", InventoryType::NONE, 0, 0, 0, 10},
        {"14 bytes", std::string(14, 'a'), "", InventoryType::NONE, 0, 0, 0, 10},
        {"control in name", "Fri\tend", "", InventoryType::NONE, 0, 0, 0, 10},
        {"201-byte note", "Friend", std::string(201, 'b'), InventoryType::NONE, 0, 0, 0, 10},
        {"newline in note", "Friend", "a\nb", InventoryType::NONE, 0, 0, 0, 10},
        {"delete byte in note", "Friend", "a\x7f", InventoryType::NONE, 0, 0, 0, 10},
        {"nothing to send", "Friend", "", InventoryType::NONE, 0, 0, 0, 0},
        {"negative meso", "Friend", "", InventoryType::ETC, 2, ORE, 1, -1},
        {"cost overflow", "Friend", "", InventoryType::NONE, 0, 0, 0, INT32_MAX},
        {"slot zero", "Friend", "", InventoryType::ETC, 0, ORE, 1, 0},
        {"negative slot", "Friend", "", InventoryType::ETC, -1, ORE, 1, 0},
        {"no item ID", "Friend", "", InventoryType::ETC, 2, 0, 1, 0},
        {"zero quantity", "Friend", "", InventoryType::ETC, 2, ORE, 0, 0},
        {"equipped item, no meso", "Friend", "", InventoryType::EQUIPPED, 1, SWORD, 1, 0},
    };
    for (const auto& c : cases)
    {
        CAPTURE(c.why);
        CHECK(mailbox::send(c.name, c.tab, c.slot, c.item, c.quantity, c.meso, c.note) == 0);
    }
    CHECK(sent.empty());
    CHECK(field().mail_.empty());

    ids_ready = false;
    CHECK(mailbox::send("Friend", InventoryType::NONE, 0, 0, 0, 10, "") == 0);
    CHECK(mailbox::claim(101) == 0);
    CHECK(sent.empty());
    ids_ready = true;
    field().active_ = false;
    CHECK(mailbox::send("Friend", InventoryType::NONE, 0, 0, 0, 10, "") == 0);
    CHECK(sent.empty());
}

TEST_CASE("Claim, send back and delete name their parcel with an operation ID; non-positive IDs send nothing")
{
    Fixture fixture;
    const std::pair<uint64_t (*)(int32_t), pb_size_t> commands[] = {{mailbox::claim, CLAIM},
        {mailbox::send_back, RETURN}, {mailbox::discard, DISCARD}};
    for (const auto& [command, body] : commands)
    {
        CAPTURE(body);
        sent.clear();
        CHECK(command(101));
        CHECK(only(body).parcel_id == 101);
        CHECK(field().mail_.at(next_sequence - 1) == body);
        sent.clear();
        CHECK(command(0) == 0);
        CHECK(command(-5) == 0);
        CHECK(sent.empty());
    }
}

TEST_CASE("Results print each command's text, red for every refusal; unknown and repeated replies change nothing")
{
    Fixture fixture;
    const std::pair<pb_size_t, const char*> accepted[] = {{OPEN, ""}, {SEND, "Your package was sent."},
        {CLAIM, "You claimed the package."}, {RETURN, "The package was sent back."}, {DISCARD, "The package was deleted."}};
    for (const auto& [body, text] : accepted)
    {
        CAPTURE(body);
        lines.clear();
        field().mail_[7] = body;
        WireBox box;
        auto wire = box.wire();
        field().mail_result(7, ACCEPTED, &wire);
        CHECK(lines == (*text ? Lines{{Text::WHITE, text}} : Lines{}));
        CHECK(field().mail_.empty());
    }

    struct Refusal { pb_size_t body; kitty_game_v1_MailRejection reason; const char* text; };
    const Refusal refusals[] = {
        {OPEN, REFUSED, "The mailbox cannot be opened right now."},
        {SEND, REFUSED, "That package cannot be sent."},
        {CLAIM, REFUSED, "That package cannot be claimed."},
        {RETURN, REFUSED, "That package cannot be sent back."},
        {DISCARD, REFUSED, "That package cannot be deleted."},
        {SEND, NO_MESO, "You do not have enough mesos."},
        {CLAIM, NO_SPACE, "Make room in your inventory first."},
        {SEND, NO_RECIPIENT, "That character cannot receive packages."},
        {RETURN, NO_RECIPIENT, "The sender can no longer receive packages."},
        {CLAIM, GONE, "That package is no longer in your mailbox."},
        {DISCARD, GONE, "That package is no longer in your mailbox."},
        {SEND, STALE, "That item has moved. Pick it again."},
        {CLAIM, CONFLICT, "That request conflicted with an earlier one."},
        {OPEN, UNAVAILABLE, "The mailbox is unavailable right now."},
        // Accepted without a mailbox breaks the contract and reads as the command's refusal.
        {CLAIM, ACCEPTED, "That package cannot be claimed."},
    };
    for (const auto& r : refusals)
    {
        CAPTURE(r.body);
        CAPTURE(r.reason);
        lines.clear();
        field().mail_[8] = r.body;
        field().mail_result(8, r.reason, nullptr);
        CHECK(lines == Lines{{Text::RED, r.text}});
    }

    lines.clear();
    field().mail_result(99, REFUSED, nullptr);
    field().mail_[9] = CLAIM;
    field().mail_result(9, GONE, nullptr);
    field().mail_result(9, GONE, nullptr);
    CHECK(lines.size() == 1);
}

TEST_CASE("Arrivals announce the sender and reload only an open, idle mailbox")
{
    Fixture fixture;
    WireBox box;
    box.parcel(101, "Bob", 100, "for you", ORE, 4).gift(GIFT, "Dee", "enjoy");
    kitty_game_v1_MailArrived parcel{};
    parcel.which_mail = kitty_game_v1_MailArrived_parcel_tag;
    parcel.mail.parcel = box.parcels[0];
    mailbox::arrived(parcel);
    kitty_game_v1_MailArrived gift{};
    gift.which_mail = kitty_game_v1_MailArrived_gift_tag;
    gift.mail.gift = box.gifts[0];
    mailbox::arrived(gift);
    mailbox::arrived(kitty_game_v1_MailArrived{});
    CHECK(lines == Lines{{Text::YELLOW, "A package from Bob has arrived. Open the Mailbox to claim it."},
        {Text::YELLOW, "A gift from Dee is waiting in your Cash Shop inventory."}});
    CHECK(sent.empty());

    auto& mail = fixture.opened();
    mailbox::arrived(parcel);
    only(OPEN);
    // A second arrival while that read is pending sends nothing more.
    mailbox::arrived(parcel);
    CHECK(sent.size() == 1);
    reply(mail, ACCEPTED, box);
    sent.clear();
    mail.send_key(0, true, true);
    CHECK_FALSE(mail.is_active());
    mailbox::arrived(parcel);
    CHECK(sent.empty());
}

TEST_CASE("Opening shows the read, then the mailbox, an empty mailbox or the failure")
{
    Fixture fixture;
    mailbox::show(fixture.inventory);
    auto* mail = window();
    REQUIRE(mail);
    mail->update();
    only(OPEN);
    CHECK(mail->is_active());
    CHECK(mail->empty_line() == "Opening your mailbox...");
    CHECK(mail->status() == "Please wait...");
    CHECK_FALSE(mail->shown_box());

    reply(*mail, ACCEPTED, full_box());
    REQUIRE(mail->shown_box());
    CHECK(mail->shown_box()->parcels.size() == 3);
    CHECK(mail->shown_box()->gifts.size() == 1);
    CHECK(mail->mail_list().size() == 4);
    CHECK(mail->empty_line().empty());
    CHECK(mail->status().empty());
    const auto& first = mail->shown_box()->parcels[0];
    CHECK(first.id == 101);
    CHECK(first.sender == "Bob");
    CHECK(first.meso == 100);
    CHECK(first.message == "for you");
    CHECK(first.item_id == ORE);
    CHECK(first.quantity == 4);
    CHECK(mail->shown_box()->parcels[1].item_id == 0);
    CHECK(mail->shown_box()->gifts[0].from == "Dee");

    sent.clear();
    mail->send_key(0, true, true);
    mailbox::show(fixture.inventory);
    mail = window();
    mail->update();
    only(OPEN);
    reply(*mail, ACCEPTED, {});
    CHECK(mail->mail_list().size() == 0);
    CHECK(mail->empty_line() == "Your mailbox is empty.");

    // An unsent read keeps the last mailbox shown.
    sent.clear();
    connected = false;
    mail->reload();
    CHECK(mail->status() == "The mailbox is not available right now.");
    CHECK(mail->pending_request() == 0);
    CHECK(mail->shown_box());
    connected = true;
    mail->reload();
    reply(*mail, UNAVAILABLE);
    CHECK(mail->status() == "The mailbox is unavailable right now.");
    CHECK(mail->shown_box());
}

TEST_CASE("A failed first read leaves the window explaining it")
{
    Fixture fixture;
    field().active_ = false;
    mailbox::show(fixture.inventory);
    auto* mail = window();
    REQUIRE(mail);
    mail->update();
    CHECK(sent.empty());
    CHECK(mail->empty_line() == "The mailbox could not be opened.");
    CHECK(mail->status() == "The mailbox is not available right now.");
}

TEST_CASE("Parcel actions need a selected parcel and no pending command; gifts have none")
{
    Fixture fixture;
    auto& mail = fixture.opened();
    for (const auto id : {ProbeMail::CLAIM_BUTTON, ProbeMail::RETURN_BUTTON, ProbeMail::DELETE_BUTTON})
    {
        CHECK(mail.shows(id));
        CHECK_FALSE(mail.enabled(id));
    }
    CHECK_FALSE(mail.shows(ProbeMail::SEND_BUTTON));
    CHECK_FALSE(mail.shows(ProbeMail::MESOS_BUTTON));
    mail.press(ProbeMail::CLAIM_BUTTON);
    CHECK(sent.empty());

    mail.pick_row(3);
    CHECK(mail.mail_list().selected() == 3);
    CHECK_FALSE(mail.enabled(ProbeMail::CLAIM_BUTTON));
    mail.pick_row(0);
    for (const auto id : {ProbeMail::CLAIM_BUTTON, ProbeMail::RETURN_BUTTON, ProbeMail::DELETE_BUTTON})
        CHECK(mail.enabled(id));

    mail.press(ProbeMail::CLAIM_BUTTON);
    CHECK(only(CLAIM).parcel_id == 101);
    CHECK(mail.status() == "Please wait...");
    for (const auto id : {ProbeMail::CLAIM_BUTTON, ProbeMail::RETURN_BUTTON, ProbeMail::DELETE_BUTTON})
        CHECK_FALSE(mail.enabled(id));
    mail.press(ProbeMail::RETURN_BUTTON);
    mail.reload();
    CHECK(sent.size() == 1);

    // The reply replaces the mailbox and clears the selection.
    WireBox left;
    left.parcel(102, "Ann", 50, "");
    reply(mail, ACCEPTED, left);
    CHECK(mail.status() == "You claimed the package.");
    CHECK(lines == Lines{{Text::WHITE, "You claimed the package."}});
    CHECK(mail.mail_list().size() == 1);
    CHECK(mail.mail_list().selected() == -1);
    CHECK_FALSE(mail.enabled(ProbeMail::CLAIM_BUTTON));
}

TEST_CASE("Claim, send back and delete refusals keep the mailbox and show the reason")
{
    Fixture fixture;
    auto& mail = fixture.opened();
    mail.pick_row(0);
    mail.press(ProbeMail::CLAIM_BUTTON);
    reply(mail, NO_SPACE);
    CHECK(mail.status() == "Make room in your inventory first.");
    CHECK(lines == Lines{{Text::RED, "Make room in your inventory first."}});
    CHECK(mail.mail_list().size() == 4);
    CHECK(mail.mail_list().selected() == 0);
    CHECK(mail.enabled(ProbeMail::CLAIM_BUTTON));

    sent.clear();
    mail.press(ProbeMail::RETURN_BUTTON);
    CHECK(only(RETURN).parcel_id == 101);
    reply(mail, NO_RECIPIENT);
    CHECK(mail.status() == "The sender can no longer receive packages.");

    sent.clear();
    mail.pick_row(1);
    mail.press(ProbeMail::RETURN_BUTTON);
    CHECK(only(RETURN).parcel_id == 102);
    // A protocol error reads as the command's refusal.
    field().mail_result(mail.pending_request(), REFUSED, nullptr);
    CHECK(mail.status() == "That package cannot be sent back.");
    CHECK(mail.pending_request() == 0);

    // An unsent command explains itself and leaves nothing pending.
    sent.clear();
    connected = false;
    mail.press(ProbeMail::CLAIM_BUTTON);
    CHECK(mail.status() == "The mailbox is not available right now.");
    CHECK(mail.pending_request() == 0);
    CHECK(mail.enabled(ProbeMail::CLAIM_BUTTON));
}

TEST_CASE("Delete asks first; Cancel sends nothing and a late Yes after closing sends nothing")
{
    Fixture fixture;
    auto& mail = fixture.opened();
    mail.pick_row(2);
    mail.press(ProbeMail::DELETE_BUTTON);
    auto confirm = UI::get().get_element<UIYesNo>();
    REQUIRE(confirm);
    CHECK(confirm->is_active());
    CHECK(confirm->message_text == "Delete this package? Its contents will be lost.");
    confirm->send_key(0, true, true);
    CHECK(sent.empty());

    mail.press(ProbeMail::DELETE_BUTTON);
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    CHECK(only(DISCARD).parcel_id == 103);
    WireBox left;
    left.parcel(101, "Bob", 100, "for you", ORE, 4);
    reply(mail, ACCEPTED, left);
    CHECK(mail.status() == "The package was deleted.");

    sent.clear();
    mail.pick_row(0);
    mail.press(ProbeMail::DELETE_BUTTON);
    mail.send_key(0, true, true);
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    CHECK(sent.empty());
    mail.discard(101);
    CHECK(sent.empty());
}

TEST_CASE("Send needs a recipient and mesos or an item, and shows the cost with its fee")
{
    Fixture fixture;
    auto& mail = fixture.opened(WireBox{}, UIMailbox::SEND);
    CHECK(mail.shows(ProbeMail::SEND_BUTTON));
    CHECK(mail.shows(ProbeMail::MESOS_BUTTON));
    CHECK_FALSE(mail.shows(ProbeMail::CLAIM_BUTTON));
    CHECK_FALSE(mail.enabled(ProbeMail::SEND_BUTTON));
    CHECK(mail.cost_line() == "Cost: 5,000 mesos (fee 5,000 mesos)");
    CHECK(mail.item_line() == "Item: none - pick one from your bag");

    mail.type("   ");
    CHECK_FALSE(mail.enabled(ProbeMail::SEND_BUTTON));
    mail.type("Friend");
    CHECK_FALSE(mail.enabled(ProbeMail::SEND_BUTTON));
    mail.press(ProbeMail::SEND_BUTTON);
    CHECK(sent.empty());

    // Mesos come from a dialog capped at the balance.
    mail.press(ProbeMail::MESOS_BUTTON);
    auto* dialog = number_dialog();
    REQUIRE(dialog);
    CHECK(dialog->min == 0);
    CHECK(dialog->max == 100000);
    answer(*dialog, "1000");
    mail.update();
    CHECK(mail.meso() == 1000);
    CHECK(mail.cost() == 6000);
    CHECK(mail.cost_line() == "Cost: 6,000 mesos (fee 5,000 mesos)");
    CHECK(mail.enabled(ProbeMail::SEND_BUTTON));

    // The fee can push the cost past the balance.
    mail.set_meso(96000);
    mail.update();
    CHECK(mail.cost_line() == "Not enough mesos: 101,000 mesos needed");
    CHECK_FALSE(mail.enabled(ProbeMail::SEND_BUTTON));
    mail.set_meso(95000);
    mail.update();
    CHECK(mail.cost() == 100000);
    CHECK(mail.enabled(ProbeMail::SEND_BUTTON));
    mail.set_meso(-5);
    CHECK(mail.meso() == 0);

    // Even an item alone pays the delivery fee.
    fixture.inventory.meso = 4999;
    mail.pick_tab(1);
    mail.pick_slot(0);
    mail.update();
    CHECK_FALSE(mail.enabled(ProbeMail::SEND_BUTTON));
    fixture.inventory.meso = 5000;
    mail.update();
    CHECK(mail.enabled(ProbeMail::SEND_BUTTON));
}

TEST_CASE("Mesos alone send at once; an accepted send clears the form, a refusal keeps it")
{
    Fixture fixture;
    auto& mail = fixture.sending();
    mail.message_field().set_text("hi");
    mail.set_meso(500);
    mail.update();
    mail.press(ProbeMail::SEND_BUTTON);
    const auto& out = only(SEND);
    CHECK(out.recipient == "Friend");
    CHECK(out.message == "hi");
    CHECK(out.meso == 500);
    CHECK_FALSE(out.has_source);
    CHECK_FALSE(number_dialog());
    CHECK_FALSE(mail.enabled(ProbeMail::SEND_BUTTON));
    mail.press(ProbeMail::SEND_BUTTON);
    CHECK(sent.size() == 1);

    reply(mail, NO_RECIPIENT);
    CHECK(mail.status() == "That character cannot receive packages.");
    CHECK(mail.recipient_field().text() == "Friend");
    CHECK(mail.message_field().text() == "hi");
    CHECK(mail.meso() == 500);

    sent.clear();
    mail.press(ProbeMail::SEND_BUTTON);
    only(SEND);
    reply(mail, NO_MESO);
    CHECK(mail.status() == "You do not have enough mesos.");

    sent.clear();
    mail.press(ProbeMail::SEND_BUTTON);
    only(SEND);
    reply(mail, ACCEPTED, {});
    CHECK(mail.status() == "Your package was sent.");
    CHECK(lines.back() == std::make_pair(Text::WHITE, std::string("Your package was sent.")));
    CHECK(mail.recipient_field().text().empty());
    CHECK(mail.message_field().text().empty());
    CHECK(mail.meso() == 0);
    CHECK_FALSE(mail.enabled(ProbeMail::SEND_BUTTON));
}

TEST_CASE("A bag stack asks how many to send; single items and equipment send whole")
{
    Fixture fixture;
    auto& mail = fixture.sending();
    mail.pick_tab(1);
    CHECK(mail.bag_pane().tab() == InventoryType::USE);
    mail.pick_slot(0);
    mail.update();
    CHECK(mail.item_line() == "Item: Red Potion (30)");
    mail.press(ProbeMail::SEND_BUTTON);
    CHECK(sent.empty());
    auto* dialog = number_dialog();
    REQUIRE(dialog);
    CHECK(dialog->min == 1);
    CHECK(dialog->max == 30);
    answer(*dialog, "10");
    const auto& part = only(SEND);
    CHECK(part.has_source);
    CHECK(part.source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE);
    CHECK(part.source.slot == 1);
    CHECK(part.item_id == POTION);
    CHECK(part.quantity == 10);
    CHECK(part.meso == 0);
    reply(mail, STALE);
    CHECK(mail.status() == "That item has moved. Pick it again.");

    // Cancelled quantity: nothing is sent.
    sent.clear();
    mail.press(ProbeMail::SEND_BUTTON);
    number_dialog()->send_key(0, true, true);
    CHECK(sent.empty());

    // A single potion sends without asking.
    mail.pick_slot(1);
    mail.update();
    mail.press(ProbeMail::SEND_BUTTON);
    CHECK_FALSE(number_dialog());
    CHECK(only(SEND).item_id == ELIXIR);
    CHECK(sent[0].quantity == 1);
    reply(mail, REFUSED);
    CHECK(mail.status() == "That package cannot be sent.");

    // Equipment sends the whole item.
    sent.clear();
    mail.pick_tab(0);
    CHECK(mail.bag_pane().tab() == InventoryType::EQUIP);
    mail.pick_slot(0);
    mail.update();
    mail.press(ProbeMail::SEND_BUTTON);
    CHECK_FALSE(number_dialog());
    CHECK(only(SEND).source.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPMENT);
    CHECK(sent[0].quantity == 1);
    reply(mail, ACCEPTED, {});
    CHECK(mail.bag_pane().grid().selected() == -1);

    // A second press on the attached slot takes it off; switching tabs drops it.
    mail.type("Friend");
    mail.pick_tab(3);
    mail.pick_slot(0);
    CHECK(mail.bag_pane().selected());
    mail.pick_slot(0);
    CHECK_FALSE(mail.bag_pane().selected());
    mail.pick_slot(0);
    mail.pick_tab(1);
    CHECK_FALSE(mail.bag_pane().selected());
}

TEST_CASE("A quantity answered after the item left, the window closed or another send started sends nothing")
{
    Fixture fixture;
    auto& mail = fixture.sending();
    mail.pick_tab(1);
    mail.pick_slot(0);
    mail.update();
    mail.press(ProbeMail::SEND_BUTTON);
    bag_slots.erase({InventoryType::USE, 1});
    mail.update();
    answer(*number_dialog(), "5");
    CHECK(sent.empty());

    bag_slots[{InventoryType::USE, 1}] = {POTION, 30};
    mail.update();
    mail.pick_slot(0);
    mail.update();
    mail.press(ProbeMail::SEND_BUTTON);
    mail.send_key(0, true, true);
    answer(*number_dialog(), "5");
    CHECK(sent.empty());

    // A second answer while the first send is pending.
    auto& again = fixture.sending();
    again.pick_tab(1);
    again.pick_slot(0);
    again.update();
    again.press(ProbeMail::SEND_BUTTON);
    again.send_quantity(5);
    CHECK(only(SEND).quantity == 5);
    again.send_quantity(5);
    CHECK(sent.size() == 1);
}

TEST_CASE("A new field forgets the pending command and a late reply leaves the window alone")
{
    Fixture fixture;
    auto& mail = fixture.opened();
    mail.pick_row(0);
    mail.press(ProbeMail::CLAIM_BUTTON);
    const auto request = mail.pending_request();
    REQUIRE(request);
    mail.cancel();
    CHECK(mail.pending_request() == 0);
    CHECK(mail.status().empty());
    CHECK(mail.enabled(ProbeMail::CLAIM_BUTTON));
    mail.result(request, "late", true);
    CHECK(mail.status().empty());
}

TEST_CASE("Text fields lose focus on tab changes and closing")
{
    Fixture fixture;
    auto& mail = fixture.sending();
    mail.tap(center(mail.recipient_field().box));
    CHECK(mail.recipient_field().focused());
    mail.select_tab(UIMailbox::RECEIVED);
    CHECK_FALSE(mail.recipient_field().focused());
    mail.select_tab(UIMailbox::SEND);
    mail.tap(center(mail.message_field().box));
    CHECK(mail.message_field().focused());
    mail.send_key(0, true, true);
    CHECK_FALSE(mail.is_active());
    CHECK_FALSE(mail.message_field().focused());
}

TEST_CASE("Both tabs fit the card at desktop and phone sizes without overlap")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        auto& mail = fixture.opened();
        mail.update_screen(Constants::viewwidth(), Constants::viewheight());
        mail.update();
        const auto body = mail.body();
        const int16_t target = Constants::ui_pixels(44);

        const auto row = mail.mail_list().row_bounds(0);
        CHECK(inside(body, row));
        for (const auto id : {ProbeMail::CLAIM_BUTTON, ProbeMail::RETURN_BUTTON, ProbeMail::DELETE_BUTTON})
        {
            CAPTURE(id);
            CHECK(inside(body, mail.area(id)));
            CHECK(mail.area(id).height() >= target);
            CHECK(row.b() <= mail.area(id).t());
        }
        CHECK_FALSE(mail.area(ProbeMail::CLAIM_BUTTON).overlaps(mail.area(ProbeMail::RETURN_BUTTON)));
        CHECK_FALSE(mail.area(ProbeMail::RETURN_BUTTON).overlaps(mail.area(ProbeMail::DELETE_BUTTON)));

        mail.select_tab(UIMailbox::SEND);
        mail.update();
        const auto bag = mail.bag_pane().area();
        CHECK(inside(body, bag));
        const Rectangle<int16_t> form[] = {mail.recipient_field().box, mail.area(ProbeMail::MESOS_BUTTON),
            mail.message_field().box, mail.area(ProbeMail::SEND_BUTTON)};
        for (size_t i = 0; i < std::size(form); ++i)
        {
            CAPTURE(i);
            CHECK(inside(body, form[i]));
            CHECK(form[i].r() <= bag.l());
            CHECK(form[i].height() >= target);
            for (size_t j = i + 1; j < std::size(form); ++j) CHECK_FALSE(form[i].overlaps(form[j]));
        }
        // The item and cost lines sit between the message and Send.
        CHECK(mail.message_field().box.b() <= mail.area(ProbeMail::SEND_BUTTON).t() - 2 * Constants::ui_pixels(20));
        for (size_t tab = 0; tab < 5; ++tab) CHECK(inside(bag, mail.bag_tabs().segment_bounds(tab)));
        CHECK(inside(bag, mail.bag_pane().grid().slot_bounds(0)));
        CHECK(mail.bag_pane().grid().slot_bounds(0).b() <= mail.bag_tabs().segment_bounds(0).t());
        mail.send_key(0, true, true);
    }
}
