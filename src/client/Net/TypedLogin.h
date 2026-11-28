#pragma once
#ifdef KITTY_TYPED_GAME
#include "BrowserConnection.h"
#include "Login.h"
#include <array>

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
    void select_channel(uint8_t world_index, uint8_t channel_index, const std::string& name);
    const std::string& world_name() const { return world_name_; }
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
    void fail(const std::string& message);
    void show_error(const std::string& message);
    void handle(Received event);
    // Connects to the channel a Handoff names and enters it with the Handoff's ticket.
    void handoff(const kitty_game_v1_Handoff& h);
    void field(DirectSession& session);
    void challenge(kitty_game_v1_AdmissionRequirement requirement);
    void worlds(const kitty_game_v1_Authenticated& auth);
    void characters(Received event);
    void send(ClientEnvelope cmd, bool durable = false);
    BrowserConnection socket_;
    Phase phase_ = Phase::Idle;
    unsigned generation_ = 0;
    std::string ticket_, error_, world_name_, deferred_failure_;
    std::array<uint8_t,32> hash_{};
    int32_t world_ = 0, channel_ = 0;
    std::vector<int32_t> world_ids_;
    bool verify_delete_ = false, pin_prompted_ = false;
    double deadline_ = 0;
    Received roster_;
};
}
#endif

