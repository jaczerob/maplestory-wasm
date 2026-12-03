#pragma once

#include "DirectSession.h"

namespace jrc::game {

class BrowserConnection {
public:
    BrowserConnection();
    ~BrowserConnection();
    BrowserConnection(const BrowserConnection&) = delete;
    BrowserConnection& operator=(const BrowserConnection&) = delete;

    bool connect(const std::string& game_path);
    void close();
    DirectSession& session() { return session_; }

private:
    void release_socket();
    DirectSession session_;
    // An EMSCRIPTEN_WEBSOCKET_T; the header declares no Emscripten types so native tests can include it.
    int socket_ = 0;
    uintptr_t callback_id_ = 0;
    uint64_t generation_ = 0;
};

} // namespace jrc::game
