#include "DirectSession.h"

#include <pb_decode.h>
#include <pb_encode.h>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iomanip>

using namespace jrc::game;

namespace {
void check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

std::vector<uint8_t> encode(const pb_msgdesc_t* fields, const void* envelope)
{
    size_t size = 0;
    check(pb_get_encoded_size(&size, fields, envelope), "cannot size envelope");
    std::vector<uint8_t> bytes(size);
    auto stream = pb_ostream_from_buffer(bytes.data(), bytes.size());
    check(pb_encode(&stream, fields, envelope), "cannot encode envelope");
    return bytes;
}

struct Socket {
    std::vector<uint8_t> sent;
    DirectSession session{[this](const uint8_t* data, size_t len) {
        sent.assign(data, data + len);
        return true;
    }};
    uint64_t generation = session.begin();
    PB_BYTES_ARRAY_T(32) hash{32, {}};

    Socket() { session.opened(generation); }
    void queue(const ServerEnvelope& message)
    {
        const auto bytes = encode(kitty_game_v1_ServerEnvelope_fields, &message);
        check(session.enqueue(generation, bytes.data(), bytes.size()), "cannot queue message");
    }
    void hello()
    {
        char build[] = "go-fixture";
        std::memset(hash.bytes, 0x11, sizeof(hash.bytes));
        ClientEnvelope request{};
        request.which_body = kitty_game_v1_ClientEnvelope_hello_tag;
        request.body.hello.major = 1;
        request.body.hello.client_build = build;
        request.body.hello.content_source_hash = reinterpret_cast<pb_bytes_array_t*>(&hash);
        check(session.send(request) == 1, "hello sequence");
    }
    void welcome()
    {
        ServerEnvelope reply{};
        reply.sequence = reply.in_reply_to = 1;
        reply.response_end = true;
        reply.which_body = kitty_game_v1_ServerEnvelope_welcome_tag;
        reply.body.welcome.major = 1;
        reply.body.welcome.max_message_bytes = DirectSession::max_message;
        reply.body.welcome.content_source_hash = reinterpret_cast<pb_bytes_array_t*>(&hash);
        queue(reply);
        check(bool(session.poll()), "welcome missing");
    }
};

void test_session()
{
    Socket s;
    ClientEnvelope select{};
    select.which_body = kitty_game_v1_ClientEnvelope_select_world_tag;
    select.body.select_world.channel_id = 2;
    check(s.session.send(select) == 0, "command before negotiation");
    s.hello();
    s.welcome();
    check(s.session.send(select) == 2, "select-world sequence");

    ServerEnvelope first{};
    first.which_body = kitty_game_v1_ServerEnvelope_characters_listed_tag;
    first.sequence = 2;
    first.in_reply_to = 2;
    s.queue(first);
    ServerEnvelope push{};
    push.which_body = kitty_game_v1_ServerEnvelope_snapshot_begin_tag;
    push.sequence = 3;
    push.field_epoch = 7;
    push.body.snapshot_begin.snapshot_id = 42;
    s.queue(push);
    first.sequence = 4;
    first.response_end = true;
    s.queue(first);
    auto result = s.session.poll();
    check(result && !result->response_end, "first correlated reply");
    result = s.session.poll();
    check(result && !result->in_reply_to && s.session.field_epoch() == 7, "interleaved push");
    result = s.session.poll();
    check(result && result->response_end && result->in_reply_to == 2, "terminal reply");

    ClientEnvelope move{};
    move.which_body = kitty_game_v1_ClientEnvelope_begin_melee_attack_tag;
    move.field_epoch = 6;
    check(s.session.send(move) == 0, "stale command epoch");
    move.field_epoch = 7;
    check(s.session.send(move) == 3, "field command");
    ClientEnvelope chat{};
    chat.which_body = kitty_game_v1_ClientEnvelope_send_chat_tag;
    check(s.session.send(chat) == 0, "field command without epoch");
    chat.field_epoch = 7;
    check(s.session.send(chat) == 4, "family field command");
    select.field_epoch = 7;
    check(s.session.send(select) == 0, "session command with field epoch");
    s.session.cancel(3);
    ServerEnvelope denied{};
    denied.sequence = 5;
    denied.field_epoch = 7;
    denied.which_body = kitty_game_v1_ServerEnvelope_melee_attack_rejected_tag;
    denied.in_reply_to = 3;
    denied.response_end = true;
    s.queue(denied);
    check(!s.session.poll() && s.session.state() == DirectSession::State::Open, "cancelled result");

    push.sequence = 6;
    push.field_epoch = 8;
    s.queue(push);
    push.sequence = 7;
    push.field_epoch = 7;
    s.queue(push);
    s.session.ended(s.generation);
    result = s.session.poll();
    check(result && result->field_epoch == 8, "queued handoff drained on close");
    check(!s.session.poll() && s.session.state() == DirectSession::State::Closed, "drop stale epoch");

    auto old = s.generation;
    s.generation = s.session.begin();
    s.session.opened(s.generation);
    s.session.ended(old);
    const uint8_t data[] = {0x80};
    check(!s.session.enqueue(old, data, 1), "obsolete socket accepted");
    s.hello();
    check(s.session.enqueue(s.generation, data, 1), "queue malformed bytes");
    check(!s.session.poll() && s.session.state() == DirectSession::State::Failed, "malformed frame");
}

void test_limits()
{
    std::vector<uint8_t> bytes(DirectSession::max_message + 1);
    Socket over;
    check(!over.session.enqueue(over.generation, bytes.data(), bytes.size()), "oversize frame");
    Socket full;
    for (size_t i = 0; i < DirectSession::max_queue_bytes / DirectSession::max_message; ++i)
        check(full.session.enqueue(full.generation, bytes.data(), DirectSession::max_message), "queue before limit");
    check(!full.session.enqueue(full.generation, bytes.data(), 1), "queue overflow");

    Socket s;
    s.hello();
    s.welcome();
    ServerEnvelope response{};
    response.sequence = 3;
    response.which_body = kitty_game_v1_ServerEnvelope_authenticated_tag;
    s.queue(response);
    check(!s.session.poll() && s.session.state() == DirectSession::State::Failed, "sequence gap");
}

void print_hex(const std::vector<uint8_t>& bytes)
{
    for (auto byte : bytes)
        std::cout << std::hex << std::setw(2) << std::setfill('0') << unsigned(byte);
    std::cout << '\n';
}

template <typename Message>
void roundtrip(const pb_msgdesc_t* fields, const std::string& hex)
{
    std::vector<uint8_t> data;
    for (size_t i = 0; i < hex.size(); i += 2)
        data.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
    Message message{};
    auto in = pb_istream_from_buffer(data.data(), data.size());
    check(pb_decode(&in, fields, &message), "could not decode fixture");
    print_hex(encode(fields, &message));
    pb_release(fields, &message);
}
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string(argv[1]) == "hello") {
        Socket s;
        s.hello();
        print_hex(s.sent);
    } else if (argc == 3 && std::string(argv[1]) == "ClientEnvelope") {
        roundtrip<ClientEnvelope>(kitty_game_v1_ClientEnvelope_fields, argv[2]);
    } else if (argc == 3 && std::string(argv[1]) == "ServerEnvelope") {
        roundtrip<ServerEnvelope>(kitty_game_v1_ServerEnvelope_fields, argv[2]);
    } else {
        test_session();
        test_limits();
    }
}
