#include "BrowserConnection.h"
#include <emscripten.h>

using namespace jrc::game;

namespace {
BrowserConnection connection;
int step = 0;

void finish(bool success)
{
    EM_ASM({ document.documentElement.dataset.result = $0 ? "passed" : "failed"; }, success);
    connection.close();
    emscripten_cancel_main_loop();
}

void update()
{
    auto& session = connection.session();
    if (session.state() == DirectSession::State::Failed) {
        finish(step == 3);  // The second peer sends a text frame.
        return;
    }
    if (step == 0 && session.state() == DirectSession::State::Open) {
        char build[] = "browser-interop";
        PB_BYTES_ARRAY_T(32) hash{32, {}};
        for (uint8_t i = 0; i < 32; ++i)
            hash.bytes[i] = i;
        ClientEnvelope command{};
        command.which_body = kitty_game_v1_ClientEnvelope_hello_tag;
        command.body.hello.major = 1;
        command.body.hello.client_build = build;
        command.body.hello.content_source_hash = reinterpret_cast<pb_bytes_array_t*>(&hash);
        if (session.send(command) != 1) {
            finish(false);
            return;
        }
        step = 1;
    }
    if (auto reply = session.poll()) {
        if (step == 1 && reply->which_body == kitty_game_v1_ServerEnvelope_welcome_tag) {
            if (EM_ASM_INT({ return self.location.search === "?hello"; })) {
                finish(true);
                return;
            }
            ClientEnvelope command{};
            command.which_body = kitty_game_v1_ClientEnvelope_logout_tag;
            if (session.send(command) != 2) {
                finish(false);
                return;
            }
            step = 2;
        } else if (step == 2 && reply->which_body == kitty_game_v1_ServerEnvelope_logged_out_tag) {
            if (!connection.connect("/game/channel/0/2")) {
                finish(false);
                return;
            }
            step = 3;
        } else {
            finish(false);
        }
    }
}
}

int main()
{
    if (!connection.connect("/game/login")) {
        finish(false);
        return 1;
    }
    emscripten_set_main_loop(update, 0, true);
}
