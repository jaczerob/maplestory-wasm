#pragma once

#include "game.pb.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace jrc::game {

using ClientEnvelope = kitty_game_v1_ClientEnvelope;
using ServerEnvelope = kitty_game_v1_ServerEnvelope;

struct ReleaseEnvelope {
    void operator()(ServerEnvelope* envelope) const;
};
using Received = std::unique_ptr<ServerEnvelope, ReleaseEnvelope>;

class DirectSession {
public:
    using Sender = std::function<bool(const uint8_t*, size_t)>;
    enum class State { Closed, Connecting, Open, Draining, Failed };

    explicit DirectSession(Sender sender, std::function<void()> close_on_error = {});
    DirectSession(const DirectSession&) = delete;
    DirectSession& operator=(const DirectSession&) = delete;

    uint64_t begin();
    void opened(uint64_t socket);
    void ended(uint64_t socket);
    void failed(uint64_t socket);
    bool enqueue(uint64_t socket, const uint8_t* data, size_t size);
    Received poll();

    // Command payload pointers need to live only until send returns.
    // A zero return indicates that the request was not sent.
    uint64_t send(ClientEnvelope command);
    void cancel(uint64_t request);
    State state() const { return state_; }
    uint64_t field_epoch() const { return epoch_; }
    bool supports(const std::string& feature) const { return selected_.count(feature) != 0; }

    static constexpr size_t max_message = 64 * 1024;
    static constexpr size_t max_queue_bytes = 4 * 1024 * 1024;
    static constexpr size_t max_queue_messages = 256;

private:
    bool record_hello(const kitty_game_v1_Hello& hello);
    bool accept_welcome(const kitty_game_v1_Welcome& welcome);
    void reset(State state);

    Sender sender_;
    std::function<void()> close_on_error_;
    State state_ = State::Closed;
    uint64_t generation_ = 0;
    uint64_t next_out_ = 1;
    uint64_t next_in_ = 1;
    uint64_t epoch_ = 0;
    bool negotiated_ = false;
    uint32_t max_minor_ = 0;
    size_t limit_ = max_message;
    std::vector<uint8_t> hash_;
    std::set<std::string> required_, supported_, selected_;
    std::unordered_map<uint64_t, bool> pending_;  // Value is true if locally cancelled.
    std::deque<std::vector<uint8_t>> incoming_;
    size_t queued_bytes_ = 0;
};

} // namespace jrc::game
