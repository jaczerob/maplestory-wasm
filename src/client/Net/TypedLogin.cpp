#ifdef KITTY_TYPED_GAME
#include "TypedLogin.h"
#include "TypedField.h"
#include "LoginChannels.h"

#include "../Configuration.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UILogin.h"
#include "../IO/UITypes/UILoginNotice.h"
#include "../IO/UITypes/UICharSelect.h"
#include "../IO/UITypes/UICharCreation.h"
#include "../IO/UITypes/UISoftKey.h"
#include "../Gameplay/Stage.h"
#include <emscripten.h>
#include <algorithm>
#include <cstdio>
#include <string_view>

namespace jrc::game {
namespace {
constexpr double timeout_ms = 20000;
const char* value(const char* text) { return text ? text : ""; }

EM_JS(void, fetch_login_ticket, (unsigned generation, const char* account, const char* password), {
    const hash = Module.LazyFS?.contentSourceHash || "";
    const result = (ticket, error) => Module.ccall('typed_login_ticket', null,
        ['number', 'string', 'string', 'string'], [generation, ticket, hash, error]);
    if (!/^[a-f0-9]{64}$/.test(hash)) {
        result("", 'The asset server did not provide a content hash.');
        return;
    }
    Module.gameLoginTicket(UTF8ToString(account), UTF8ToString(password))
        .then(ticket => result(ticket, ""), err => result("", String(err.message || 'Account service is unavailable.')));
});

}

CharEntry character_entry(const kitty_game_v1_CharacterSummary& summary)
{
    CharEntry entry{};
    entry.cid = summary.character_id;
    entry.stats.name = value(summary.name);
    entry.stats.stats[Maplestat::LEVEL] = summary.level;
    entry.stats.stats[Maplestat::JOB] = summary.job_id;
    const auto& look = summary.appearance;
    entry.look.female = look.gender != 0;
    entry.look.skin = look.skin_color;
    entry.look.faceid = look.face_id;
    entry.look.hairid = look.hair_id;
    for (pb_size_t i = 0; i < look.equipped_items_count; ++i) {
        const auto& item = look.equipped_items[i];
        if (item.slot < 0 && item.slot > -100)
            entry.look.equips[-item.slot] = item.item_id;
    }
    for (pb_size_t i = 0; i < look.equipped_items_count; ++i) {
        const auto& item = look.equipped_items[i];
        if (item.slot <= -101 && item.slot >= -199) {
            const auto slot = -item.slot - 100;
            if (entry.look.equips.count(slot)) entry.look.maskedequips[slot] = entry.look.equips[slot];
            entry.look.equips[slot] = item.item_id;
        }
    }
    return entry;
}

TypedLogin& TypedLogin::get()
{
    static TypedLogin login;
    return login;
}

void TypedLogin::login(const std::string& account, const std::string& password)
{
    if (phase_ != Phase::Idle) return;
    error_.clear();
    phase_ = Phase::Ticket;
    deadline_ = emscripten_get_now() + timeout_ms;
    fetch_login_ticket(++generation_, account.c_str(), password.c_str());
}

extern "C" EMSCRIPTEN_KEEPALIVE void typed_login_ticket(unsigned generation, const char* ticket,
                                                        const char* hash, const char* error)
{
    TypedLogin::get().ticket(generation, ticket, hash, error);
}

void TypedLogin::ticket(unsigned generation, const char* ticket, const char* hash, const char* error)
{
    if (generation != generation_ || phase_ != Phase::Ticket) return;
    if (*error) { error_ = error; return; }
    std::string_view hex(hash);
    if (hex.size() != 64 || hex.find_first_not_of("0123456789abcdef") != hex.npos || !*ticket) {
        error_ = "Invalid game ticket or content hash.";
        return;
    }
    auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (size_t i = 0; i < hash_.size(); ++i)
        hash_[i] = digit(hex[i*2])*16 + digit(hex[i*2+1]);
    ticket_ = ticket;
    phase_ = Phase::ConnectingLogin;
    socket_.connect("/game/login");
}

void TypedLogin::show_error(const std::string& message)
{
    UI::get().remove(UIElement::LOGINWAIT);
    UI::get().emplace<UILoginNotice>(message);
    UI::get().enable();
}

void TypedLogin::fail(const std::string& message)
{
    socket_.close();
    phase_ = Phase::Idle;
    deadline_ = 0;
    deferred_failure_.clear();
    pin_prompted_ = false;
    ticket_.clear();
    roster_.reset();
    if (TypedField::get().active()) {
        Stage::get().clear();
        UI::get().change_state(UI::LOGIN);
    }
    TypedField::get().clear();
    LoginChannels::get().clear();
    for (const auto type : {UIElement::CHARSELECT, UIElement::CHARCREATION, UIElement::SOFTKEYBOARD})
        UI::get().remove(type);
    if (!UI::get().get_element<UILogin>()) UI::get().emplace<UILogin>();
    show_error(message);
}

bool random_operation_id(uint8_t* bytes)
{
    return EM_ASM_INT({
        if (!self.crypto?.getRandomValues) return 0;
        self.crypto.getRandomValues(HEAPU8.subarray($0, $0 + 16));
        return 1;
    }, bytes);
}

void TypedLogin::send(ClientEnvelope cmd, bool durable)
{
    PB_BYTES_ARRAY_T(16) operation{};
    if (durable) {
        operation.size = 16;
        if (!random_operation_id(operation.bytes)) {
            show_error("The browser could not create a secure operation identifier.");
            return;
        }
        cmd.operation_id = reinterpret_cast<pb_bytes_array_t*>(&operation);
    }
    error_.clear();
    if (!socket_.session().send(cmd)) {
        deferred_failure_ = "The game request could not be sent."; // Unwind the active UI callback first.
        return;
    }
    deadline_ = emscripten_get_now() + timeout_ms;
    UI::get().disable();
}

void TypedLogin::update()
{
    if (phase_ == Phase::Field) { field(socket_.session()); return; }
    if (phase_ == Phase::Idle) return;
    if (!deferred_failure_.empty()) { fail(deferred_failure_); return; }
    if (phase_ == Phase::Ticket && !error_.empty()) { fail(error_); return; }
    if (deadline_ && emscripten_get_now() >= deadline_) {
        fail("The game service timed out. Sign in again.");
        return;
    }
    if (phase_ == Phase::Ticket) return;
    auto& session = socket_.session();
    if ((phase_ == Phase::ConnectingLogin || phase_ == Phase::ConnectingChannel) &&
        session.state() == DirectSession::State::Open) {
        phase_ = phase_ == Phase::ConnectingLogin ? Phase::LoginHello : Phase::ChannelHello;
        PB_BYTES_ARRAY_T(32) content{};
        content.size = hash_.size();
        std::copy(hash_.begin(), hash_.end(), content.bytes);
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_hello_tag;
        cmd.body.hello.major = 1;
        char build[] = "kitty-browser";
        cmd.body.hello.client_build = build;
        cmd.body.hello.content_source_hash = reinterpret_cast<pb_bytes_array_t*>(&content);
        char challenges[] = "login.challenges";
        char* features[] = {challenges};
        if (phase_ == Phase::LoginHello) {
            cmd.body.hello.supported_features = features;
            cmd.body.hello.supported_features_count = 1;
        }
        send(cmd);
    }
    while (phase_ != Phase::Idle && phase_ != Phase::Field) {
        auto event = session.poll();
        if (!event) break;
        handle(std::move(event));
    }
    if (phase_ != Phase::Idle && phase_ != Phase::Field &&
        (session.state() == DirectSession::State::Closed || session.state() == DirectSession::State::Failed))
        fail(error_.empty() ? "The game connection closed. Sign in again." : error_);
}

void TypedLogin::handle(Received event)
{
    if (event->response_end) deadline_ = 0;
    switch (event->which_body) {
    case kitty_game_v1_ServerEnvelope_welcome_tag: {
        ClientEnvelope cmd{};
        if (phase_ == Phase::LoginHello) {
            phase_ = Phase::Authenticating;
            cmd.which_body = kitty_game_v1_ClientEnvelope_authenticate_tag;
            cmd.body.authenticate.login_ticket = ticket_.data();
        } else if (phase_ == Phase::ChannelHello) {
            phase_ = Phase::Entering;
            cmd.which_body = kitty_game_v1_ClientEnvelope_enter_channel_tag;
            cmd.body.enter_channel.channel_ticket = ticket_.data();
        } else break;
        send(cmd);
        ticket_.clear();
        return;
    }
    case kitty_game_v1_ServerEnvelope_admission_challenge_tag:
        if (phase_ != Phase::Authenticating) break;
        challenge(event->body.admission_challenge.requirement);
        return;
    case kitty_game_v1_ServerEnvelope_authenticated_tag:
        if (phase_ != Phase::Authenticating) break;
        phase_ = Phase::Selection;
        channels(event->body.authenticated);
        return;
    case kitty_game_v1_ServerEnvelope_characters_listed_tag:
        if (phase_ != Phase::Selection) break;
        characters(std::move(event));
        return;
    case kitty_game_v1_ServerEnvelope_name_checked_tag: {
        if (phase_ != Phase::Selection) break;
        UI::get().enable();
        if (auto creation = UI::get().get_element<UICharcreation>())
            creation->send_naming_result(!event->body.name_checked.available);
        return;
    }
    case kitty_game_v1_ServerEnvelope_character_created_tag:
    case kitty_game_v1_ServerEnvelope_character_deleted_tag:
    case kitty_game_v1_ServerEnvelope_selection_code_registered_tag:
        if (phase_ == Phase::Selection && !event->response_end) return; // The roster follows.
        break;
    case kitty_game_v1_ServerEnvelope_handoff_tag:
        if (phase_ != Phase::Selection || event->body.handoff.channel_id != channel_) {
            fail("Invalid or expired channel handoff.");
            return;
        }
        handoff(event->body.handoff);
        return;
    case kitty_game_v1_ServerEnvelope_snapshot_begin_tag:
        if (phase_ != Phase::Entering) break;
        phase_ = Phase::Field;
        deadline_ = 0;
        if (!TypedField::get().receive(std::move(event), socket_.session(), static_cast<uint8_t>(channel_ - 1)))
            fail("The field snapshot was rejected.");
        return;
    case kitty_game_v1_ServerEnvelope_error_tag:
        error_ = value(event->body.error.safe_message);
        if (error_.empty()) error_ = "The game service rejected the request.";
        if (phase_ == Phase::Selection) refused();
        else fail(error_);
        return;
    }
    fail("Unexpected game service response.");
}

void TypedLogin::challenge(kitty_game_v1_AdmissionRequirement requirement)
{
    ClientEnvelope cmd{};
    if (requirement == kitty_game_v1_AdmissionRequirement_ADMISSION_REQUIREMENT_ACCEPT_TERMS) {
        // Matches the v83 client, which accepts the terms request automatically.
        cmd.which_body = kitty_game_v1_ClientEnvelope_accept_terms_tag;
        send(cmd);
        return;
    }
    const bool retry = pin_prompted_ && requirement == kitty_game_v1_AdmissionRequirement_ADMISSION_REQUIREMENT_VERIFY_PIN;
    if (requirement != kitty_game_v1_AdmissionRequirement_ADMISSION_REQUIREMENT_VERIFY_PIN &&
        requirement != kitty_game_v1_AdmissionRequirement_ADMISSION_REQUIREMENT_REGISTER_PIN) {
        fail("Unsupported sign-in requirement.");
        return;
    }
    pin_prompted_ = true;
    UI::get().remove(UIElement::LOGINWAIT);
    UI::get().emplace<UISoftkey>([this](const std::string& pin) {
        ClientEnvelope submit{};
        submit.which_body = kitty_game_v1_ClientEnvelope_submit_login_pin_tag;
        submit.body.submit_login_pin.pin = const_cast<char*>(pin.c_str());
        send(submit);
    }, [this] { deferred_failure_ = "Sign-in was cancelled."; });
    if (retry) UI::get().emplace<UILoginNotice>(std::string("The PIN is incorrect."));
    UI::get().enable();
}

void TypedLogin::handoff(const kitty_game_v1_Handoff& h)
{
    const auto path = "/game/channel/0/" + std::to_string(h.channel_id);
    if (h.world_id != 0 || h.channel_id < 1 || h.channel_id > 255 || path != value(h.websocket_path) ||
        !*value(h.channel_ticket) || h.expires_unix_ms <= emscripten_date_now()) {
        fail("Invalid or expired channel handoff.");
        return;
    }
    TypedField::get().clear(); // The destination channel starts its own field epochs.
    ticket_ = h.channel_ticket;
    channel_ = h.channel_id;
    phase_ = Phase::ConnectingChannel;
    deadline_ = emscripten_get_now() + timeout_ms;
    socket_.connect(path);
}

void TypedLogin::field(DirectSession& session)
{
    auto& field = TypedField::get();
    while (auto event = session.poll()) {
        if (event->which_body == kitty_game_v1_ServerEnvelope_logged_out_tag) { fail("Signed out."); return; }
        // A server-started channel change, such as an event on another channel, moves the field.
        if (event->which_body == kitty_game_v1_ServerEnvelope_handoff_tag) { handoff(event->body.handoff); return; }
        const auto body = event->which_body;
        if (!field.receive(std::move(event), session, static_cast<uint8_t>(channel_ - 1))) {
            std::printf("Typed field rejected server body %u\n", static_cast<unsigned>(body));
            fail("The field connection lost synchronization. Sign in again.");
            return;
        }
    }
    if (!field.update()) { fail("The field connection lost synchronization. Sign in again."); return; }
    if (session.state() == DirectSession::State::Closed || session.state() == DirectSession::State::Failed)
        fail("The game connection closed. Sign in again.");
}

void TypedLogin::channels(const kitty_game_v1_Authenticated& auth)
{
    if (auth.worlds_count != 1 || auth.worlds[0].world_id != 0) { fail("The game server must offer one world."); return; }
    const auto& offered = auth.worlds[0];
    ServerListEntry entry{};
    for (pb_size_t i = 0; i < offered.channels_count; ++i) {
        const auto& ch = offered.channels[i];
        if (ch.channel_id != static_cast<int32_t>(i + 1) || ch.channel_id > 255) {
            fail("The game server sent an invalid channel list.");
            return;
        }
        entry.chloads.push_back(ch.available ? std::max(0, ch.population) : UICharSelect::FULL_LOAD);
    }
    if (Setting<SaveLogin>::get().load()) Setting<DefaultAccount>::get().save(value(auth.display_name));
    UI::get().remove(UIElement::LOGINWAIT);
    if (entry.chloads.empty() || !LoginChannels::get().list(entry)) fail("No game channels are available.");
}

void TypedLogin::select_channel(uint8_t channel_index)
{
    channel_ = channel_index + 1;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_select_world_tag;
    cmd.body.select_world = {0, channel_};
    send(cmd);
}

void TypedLogin::refused()
{
    if (LoginChannels::get().rejected()) {
        auto charselect = UI::get().get_element<UICharSelect>();
        if (charselect && charselect->is_active()) return charselect->channel_rejected();
        return fail(error_);
    }
    if (auto creation = UI::get().get_element<UICharcreation>(); creation && creation->creation_refused()) {
        UI::get().enable();
        return;
    }
    show_error(error_);
}

void TypedLogin::characters(Received event)
{
    const auto& list = event->body.characters_listed;
    if (list.world_id != 0 || list.channel_id != channel_ || list.characters_count > 255 ||
        list.character_slots < static_cast<int32_t>(list.characters_count) || list.character_slots > 255) {
        fail("The character roster exceeds this browser's supported range.");
        return;
    }
    int8_t policy = 0;
    switch (list.selection_code_policy) {
    case kitty_game_v1_CharacterSelectionCodePolicy_CHARACTER_SELECTION_CODE_POLICY_DISABLED: policy = 2; break;
    case kitty_game_v1_CharacterSelectionCodePolicy_CHARACTER_SELECTION_CODE_POLICY_REQUIRED: policy = 1; break;
    case kitty_game_v1_CharacterSelectionCodePolicy_CHARACTER_SELECTION_CODE_POLICY_SETUP_REQUIRED: break;
    default: fail("Unsupported character selection policy."); return;
    }

    std::vector<CharEntry> entries;
    for (pb_size_t i = 0; i < list.characters_count; ++i) entries.push_back(character_entry(list.characters[i]));
    auto direction = [](int change) -> int8_t { return change > 0 ? '+' : change < 0 ? '-' : '='; };
    for (pb_size_t i = 0; i < list.selection_details_count; ++i) {
        const auto& d = list.selection_details[i];
        auto entry = std::find_if(entries.begin(), entries.end(), [&](const auto& c) { return c.cid == d.character_id; });
        if (entry == entries.end()) continue;
        auto& s = entry->stats;
        s.stats[Maplestat::STR] = d.strength;
        s.stats[Maplestat::DEX] = d.dexterity;
        s.stats[Maplestat::INT] = d.intelligence;
        s.stats[Maplestat::LUK] = d.luck;
        s.rank = {d.rank, direction(d.rank_change)};
        s.jobrank = {d.job_rank, direction(d.job_rank_change)};
    }
    verify_delete_ = list.delete_requires_verification;
    const auto slots = static_cast<uint8_t>(list.character_slots);
    roster_ = std::move(event);
    auto& channels = LoginChannels::get();
    channels.received();
    // A channel switch or a roster after create or delete updates the open screen in place.
    if (auto charselect = UI::get().get_element<UICharSelect>()) {
        charselect->clear_pending_pic_request();
        charselect->replace_list(std::move(entries), slots, policy, channels.get_loads(), channels.get_selected());
        charselect->makeactive();
        UI::get().remove(UIElement::CHARCREATION);
        UI::get().enable();
        return;
    }
    // A new character select replaces the login screen and enables input once its first update has built it.
    UI::get().emplace<UICharSelect>(entries, entries.size(), slots, policy, channels.get_loads(), channels.get_selected());
}

const kitty_game_v1_CharacterCreationOptions* TypedLogin::creation_options(bool female) const
{
    if (!roster_) return nullptr;
    const auto& list = roster_->body.characters_listed;
    for (pb_size_t i = 0; i < list.creation_options_count; ++i) {
        const auto& o = list.creation_options[i];
        if (o.job_family == 1 && o.gender == static_cast<int>(female) && o.face_ids_count && o.hair_ids_count &&
            o.hair_colors_count && o.skin_colors_count && o.top_item_ids_count && o.bottom_item_ids_count &&
            o.shoes_item_ids_count && o.weapon_item_ids_count) return &o;
    }
    return nullptr;
}

bool TypedLogin::can_create() const
{
    return creation_options(false) || creation_options(true);
}

void TypedLogin::check_name(std::string name)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_check_name_tag;
    cmd.body.check_name.name = name.data();
    send(cmd);
}

void TypedLogin::create_character(kitty_game_v1_CreateCharacter character)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_create_character_tag;
    cmd.body.create_character = character;
    send(cmd, true);
}

void TypedLogin::select_character(int32_t id, std::string code)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_select_character_tag;
    cmd.body.select_character = {id, code.data()};
    send(cmd);
}

void TypedLogin::register_code(int32_t id, std::string code)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_register_selection_code_tag;
    cmd.body.register_selection_code = {id, code.data()};
    send(cmd, true);
}

void TypedLogin::delete_character(int32_t id, std::string code)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_delete_character_tag;
    cmd.body.delete_character = {id, code.data()};
    send(cmd, true);
}
}
#endif
