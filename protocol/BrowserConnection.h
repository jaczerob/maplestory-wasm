#pragma once

#include "DirectSession.h"
#include <emscripten/websocket.h>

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
    EMSCRIPTEN_WEBSOCKET_T socket_ = 0;
    uintptr_t callback_id_ = 0;
    uint64_t generation_ = 0;
};

} // namespace jrc::game
