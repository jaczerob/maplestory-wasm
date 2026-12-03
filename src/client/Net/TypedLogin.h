#pragma once
#include "BrowserConnection.h"
#include "Login.h"
#include <array>
#include <optional>

namespace jrc::game {
// Converts a roster or field character into the client's login model.
CharEntry character_entry(const kitty_game_v1_CharacterSummary& summary);
// Fills a 16-byte operation ID from the browser's secure random source; false when unavailable.
bool random_operation_id(uint8_t* bytes);

class TypedLogin {
public:
    static TypedLogin& get();
    void login(const std::string& account, const std::string& password);
    void ticket(unsigned generation, const char* value, const char* hash, const char* error);
    void update();
    // Character select's Back: ends the session on the next update so the server releases the account.
    void leave();
    // Requests the character list on a 0-based channel.
    void select_channel(uint8_t channel_index);
    void select_character(int32_t id, std::string code = {});
    void register_code(int32_t id, std::string code);
    void delete_character(int32_t id, std::string code);
    void check_name(std::string name);
    void create_character(kitty_game_v1_CreateCharacter character);
    bool delete_requires_code() const { return verify_delete_; }
    const kitty_game_v1_CharacterCreationOptions* creation_options(bool female) const;
    bool can_create() const;

private:
    enum class Phase { Idle, Ticket, ConnectingLogin, LoginHello, Authenticating, Selection,
                       ConnectingChannel, ChannelHello, Entering, Field };
    // Closes the session and returns to the login screen, with a notice unless message is empty.
    void fail(std::string message);
    void show_error(const std::string& message);
    void handle(Received event);
    // Connects to the channel a Handoff names and enters it with the Handoff's ticket.
    void handoff(const kitty_game_v1_Handoff& h);
    void field(DirectSession& session);
    void challenge(kitty_game_v1_AdmissionRequirement requirement);
    // Hands the offered channels to LoginChannels, which requests the saved channel's roster.
    void channels(const kitty_game_v1_Authenticated& auth);
    // A refused selection request: a channel switch, a character creation or another notice.
    void refused();
    void characters(Received event);
    void send(ClientEnvelope cmd, bool durable = false);
    BrowserConnection socket_;
    Phase phase_ = Phase::Idle;
    unsigned generation_ = 0;
    std::string ticket_, error_;
    // Ends the session on the next update, outside the UI callback that asked; holds the notice.
    std::optional<std::string> deferred_end_;
    std::array<uint8_t,32> hash_{};
    int32_t channel_ = 0;
    bool verify_delete_ = false, pin_prompted_ = false;
    double deadline_ = 0;
    Received roster_;
};
}

