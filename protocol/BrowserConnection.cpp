#include "BrowserConnection.h"

#include <emscripten/emscripten.h>
#include <unordered_map>

namespace jrc::game {
namespace {
// A closing browser socket can still deliver a scheduled callback after reconnect.
uintptr_t next_id = 1;
std::unordered_map<uintptr_t, BrowserConnection*> connections;
BrowserConnection* lookup(void* id)
{
    auto it = connections.find(reinterpret_cast<uintptr_t>(id));
    return it == connections.end() ? nullptr : it->second;
}

bool valid_route(const std::string& path)
{
    if (path == "/game/login")
        return true;
    const std::string prefix = "/game/channel/";
    if (path.size() > 64 || path.compare(0, prefix.size(), prefix) != 0)
        return false;
    auto split = path.find('/', prefix.size());
    if (split == std::string::npos || split == prefix.size() || split + 1 == path.size())
        return false;
    auto world = path.substr(prefix.size(), split - prefix.size());
    auto channel = path.substr(split + 1);
    return world.find_first_not_of("0123456789") == std::string::npos &&
        channel.front() != '0' && channel.find_first_not_of("0123456789") == std::string::npos;
}
}

BrowserConnection::BrowserConnection() : session_([this](const uint8_t* data, size_t size) {
    size_t buffered = 0;
    if (!socket_ || emscripten_websocket_get_buffered_amount(socket_, &buffered) != EMSCRIPTEN_RESULT_SUCCESS ||
        buffered > DirectSession::max_queue_bytes - size)
        return false;
    return emscripten_websocket_send_binary(socket_, const_cast<uint8_t*>(data), size) == EMSCRIPTEN_RESULT_SUCCESS;
}, [this] { release_socket(); }) {}

BrowserConnection::~BrowserConnection()
{
    release_socket();
}

void BrowserConnection::release_socket()
{
    connections.erase(callback_id_);
    if (socket_ > 0) {
        emscripten_websocket_close(socket_, 1000, nullptr);
        emscripten_websocket_delete(socket_);
    }
    callback_id_ = 0;
    socket_ = 0;
}

void BrowserConnection::close()
{
    release_socket();
    session_.ended(generation_);
}

bool BrowserConnection::connect(const std::string& path)
{
    close();
    generation_ = session_.begin();
    if (!valid_route(path) || !next_id || !emscripten_websocket_is_supported()) {
        session_.failed(generation_);
        return false;
    }

    char url[4096];
    const bool valid = EM_ASM_INT({
        const url = self.location.origin.replace(/^http/, "ws") + UTF8ToString($0);
        if (lengthBytesUTF8(url) >= $2) return 0;
        stringToUTF8(url, $1, $2);
        return 1;
    }, path.c_str(), url, sizeof(url));
    if (!valid) {
        session_.failed(generation_);
        return false;
    }
    EmscriptenWebSocketCreateAttributes attrs;
    emscripten_websocket_init_create_attributes(&attrs);
    attrs.url = url;
    attrs.createOnMainThread = true;
    socket_ = emscripten_websocket_new(&attrs);
    if (socket_ <= 0) {
        session_.failed(generation_);
        return false;
    }
    callback_id_ = next_id++;
    connections.emplace(callback_id_, this);
    auto id = reinterpret_cast<void*>(callback_id_);
    emscripten_websocket_set_onopen_callback(socket_, id, [](int, const EmscriptenWebSocketOpenEvent*, void* id) {
        if (auto* c = lookup(id))
            c->session_.opened(c->generation_);
        return true;
    });
    emscripten_websocket_set_onmessage_callback(socket_, id, [](int, const EmscriptenWebSocketMessageEvent* event, void* id) {
        if (auto* c = lookup(id)) {
            if (event->isText)
                c->session_.failed(c->generation_);
            else
                c->session_.enqueue(c->generation_, event->data, event->numBytes);
        }
        return true;
    });
    emscripten_websocket_set_onerror_callback(socket_, id, [](int, const EmscriptenWebSocketErrorEvent*, void* id) {
        if (auto* c = lookup(id))
            c->session_.failed(c->generation_);
        return true;
    });
    emscripten_websocket_set_onclose_callback(socket_, id, [](int, const EmscriptenWebSocketCloseEvent*, void* id) {
        if (auto* c = lookup(id))
            c->close();
        return true;
    });
    return true;
}
} // namespace jrc::game
