#include "DirectSession.h"

#include <pb_common.h>
#include <pb_decode.h>
#include <pb_encode.h>
#include <algorithm>
#include <string_view>
#include <utility>

namespace jrc::game {

namespace {
bool feature_set(char* const* names, size_t count, std::set<std::string>& out)
{
    out.clear();
    if (count > 64 || (count && !names))
        return false;
    for (size_t i = 0; i < count; ++i) {
        if (!names[i])
            return false;
        std::string name(names[i]);
        if (name.empty() || name.size() > 64 || name.front() < 'a' || name.front() > 'z' ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") != std::string::npos ||
            !out.insert(name).second)
            return false;
    }
    return true;
}

bool includes(const std::set<std::string>& all, const std::set<std::string>& subset)
{
    return std::includes(all.begin(), all.end(), subset.begin(), subset.end());
}

// Session commands run before a field exists and carry no field epoch; every other command is
// field-scoped, matching the server's ValidateClient.
bool field_command(pb_size_t body)
{
    switch (body) {
    case kitty_game_v1_ClientEnvelope_hello_tag:
    case kitty_game_v1_ClientEnvelope_accept_terms_tag:
    case kitty_game_v1_ClientEnvelope_submit_login_pin_tag:
    case kitty_game_v1_ClientEnvelope_authenticate_tag:
    case kitty_game_v1_ClientEnvelope_select_world_tag:
    case kitty_game_v1_ClientEnvelope_select_character_tag:
    case kitty_game_v1_ClientEnvelope_register_selection_code_tag:
    case kitty_game_v1_ClientEnvelope_create_character_tag:
    case kitty_game_v1_ClientEnvelope_delete_character_tag:
    case kitty_game_v1_ClientEnvelope_check_name_tag:
    case kitty_game_v1_ClientEnvelope_logout_tag:
    case kitty_game_v1_ClientEnvelope_enter_channel_tag:
        return false;
    default:
        return true;
    }
}

bool needs_epoch(pb_size_t body)
{
    switch (body) {
    case kitty_game_v1_ServerEnvelope_welcome_tag:
    case kitty_game_v1_ServerEnvelope_authenticated_tag:
    case kitty_game_v1_ServerEnvelope_characters_listed_tag:
    case kitty_game_v1_ServerEnvelope_character_created_tag:
    case kitty_game_v1_ServerEnvelope_character_deleted_tag:
    case kitty_game_v1_ServerEnvelope_name_checked_tag:
    case kitty_game_v1_ServerEnvelope_handoff_tag:
    case kitty_game_v1_ServerEnvelope_logged_out_tag:
    case kitty_game_v1_ServerEnvelope_selection_code_registered_tag:
    case kitty_game_v1_ServerEnvelope_error_tag:
        return false;
    default:
        return true;
    }
}
}

void ReleaseEnvelope::operator()(ServerEnvelope* envelope) const
{
    pb_release(kitty_game_v1_ServerEnvelope_fields, envelope);
    delete envelope;
}

DirectSession::DirectSession(Sender sender, std::function<void()> close_on_error) :
    sender_(std::move(sender)), close_on_error_(std::move(close_on_error)) {}

void DirectSession::reset(State state)
{
    state_ = state;
    epoch_ = 0;
    negotiated_ = false;
    limit_ = max_message;
    pending_.clear();
    selected_.clear();
    incoming_.clear();
    queued_bytes_ = 0;
}

uint64_t DirectSession::begin()
{
    reset(State::Connecting);
    next_in_ = next_out_ = 1;
    return ++generation_;
}

void DirectSession::opened(uint64_t socket)
{
    if (socket == generation_ && state_ == State::Connecting)
        state_ = State::Open;
}

void DirectSession::ended(uint64_t socket)
{
    if (socket == generation_ && (state_ == State::Open || state_ == State::Connecting)) {
        if (incoming_.empty())
            reset(State::Closed);
        else
            state_ = State::Draining;
    }
}

void DirectSession::failed(uint64_t socket)
{
    if (socket == generation_ && state_ != State::Failed) {
        reset(State::Failed);
        if (close_on_error_)
            close_on_error_();
    }
}

bool DirectSession::record_hello(const kitty_game_v1_Hello& hello)
{
    if (hello.major != 1 || !hello.content_source_hash || hello.content_source_hash->size != 32 ||
        !hello.client_build || !*hello.client_build || std::string_view(hello.client_build).size() > 64 ||
        !feature_set(hello.supported_features, hello.supported_features_count, supported_) ||
        !feature_set(hello.required_features, hello.required_features_count, required_) ||
        !includes(supported_, required_))
        return false;
    hash_.assign(hello.content_source_hash->bytes, hello.content_source_hash->bytes + 32);
    max_minor_ = hello.max_minor;
    return true;
}

bool DirectSession::accept_welcome(const kitty_game_v1_Welcome& welcome)
{
    if (welcome.major != 1 || welcome.minor > max_minor_ || !welcome.content_source_hash ||
        welcome.content_source_hash->size != hash_.size() ||
        !std::equal(hash_.begin(), hash_.end(), welcome.content_source_hash->bytes) ||
        !welcome.max_message_bytes || welcome.max_message_bytes > max_message ||
        !feature_set(welcome.selected_features, welcome.selected_features_count, selected_) ||
        !includes(supported_, selected_) || !includes(selected_, required_))
        return false;
    limit_ = welcome.max_message_bytes;
    negotiated_ = true;
    return true;
}

uint64_t DirectSession::send(ClientEnvelope command)
{
    const bool hello = command.which_body == kitty_game_v1_ClientEnvelope_hello_tag;
    if (state_ != State::Open || !next_out_ || !command.which_body ||
        pending_.size() >= max_queue_messages || hello != (next_out_ == 1) ||
        (!hello && !negotiated_) || (hello && !record_hello(command.body.hello)))
        return 0;
    pb_field_iter_t field;
    if (!pb_field_iter_begin(&field, kitty_game_v1_ClientEnvelope_fields, &command) ||
        !pb_field_iter_find(&field, command.which_body) || PB_HTYPE(field.type) != PB_HTYPE_ONEOF)
        return 0;
    if (field_command(command.which_body)) {
        if (!epoch_ || command.field_epoch != epoch_)
            return 0;
    } else if (command.field_epoch) {
        return 0;
    }
    command.sequence = next_out_;
    size_t size;
    if (!pb_get_encoded_size(&size, kitty_game_v1_ClientEnvelope_fields, &command) || size > limit_)
        return 0;
    std::vector<uint8_t> bytes(size);
    auto stream = pb_ostream_from_buffer(bytes.data(), bytes.size());
    if (!pb_encode(&stream, kitty_game_v1_ClientEnvelope_fields, &command))
        return 0;
    if (!sender_(bytes.data(), bytes.size())) {
        failed(generation_);
        return 0;
    }
    pending_.emplace(next_out_, false);
    return next_out_++;
}

void DirectSession::cancel(uint64_t request)
{
    auto it = pending_.find(request);
    if (it != pending_.end())
        it->second = true;
}

bool DirectSession::enqueue(uint64_t socket, const uint8_t* data, size_t size)
{
    if (socket != generation_ || state_ != State::Open)
        return false;
    if (!data || !size || size > limit_ || incoming_.size() >= max_queue_messages ||
        size > max_queue_bytes - queued_bytes_) {
        failed(socket);
        return false;
    }
    incoming_.emplace_back(data, data + size);
    queued_bytes_ += size;
    return true;
}

Received DirectSession::poll()
{
    while (!incoming_.empty()) {
        auto bytes = std::move(incoming_.front());
        incoming_.pop_front();
        queued_bytes_ -= bytes.size();
        Received result(new ServerEnvelope{});
        auto stream = pb_istream_from_buffer(bytes.data(), bytes.size());
        if (bytes.size() > limit_ || !pb_decode(&stream, kitty_game_v1_ServerEnvelope_fields, result.get()) ||
            !result->which_body || !next_in_ || result->sequence != next_in_++ ||
            (result->response_end && !result->in_reply_to)) {
            failed(generation_);
            return {};
        }
        const bool welcome = result->which_body == kitty_game_v1_ServerEnvelope_welcome_tag;
        const bool error = result->which_body == kitty_game_v1_ServerEnvelope_error_tag;
        auto request = pending_.find(result->in_reply_to);
        if ((result->in_reply_to && request == pending_.end()) ||
            (!negotiated_ && !(result->in_reply_to == 1 && result->response_end && (welcome || error))) ||
            (welcome && (negotiated_ || !accept_welcome(result->body.welcome)))) {
            failed(generation_);
            return {};
        }
        const bool cancelled = request != pending_.end() && request->second;
        if (result->response_end)
            pending_.erase(request);

        if (needs_epoch(result->which_body) && !result->field_epoch) {
            failed(generation_);
            return {};
        }
        if (result->field_epoch && result->field_epoch < epoch_)
            continue;
        if (result->field_epoch > epoch_) {
            if (result->which_body != kitty_game_v1_ServerEnvelope_snapshot_begin_tag) {
                failed(generation_);
                return {};
            }
            epoch_ = result->field_epoch;
        }
        if (!cancelled)
            return result;
    }
    if (state_ == State::Draining)
        reset(State::Closed);
    return {};
}

} // namespace jrc::game
