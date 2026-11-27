#include "FieldTransfer.h"
#include "picosha2/picosha2.h"
#include "pb_common.h"
#include "pb_decode.h"

#include <algorithm>
#include <unordered_set>

namespace jrc::game {
namespace {
// Account for decoded arrays before nanopb allocates. Tiny repeated submessages can expand far beyond wire size.
bool within_budget(pb_istream_t& in, const pb_msgdesc_t* schema, size_t& budget, int depth = 0)
{
    if (depth > 32) return false;
    pb_field_iter_t field;
    pb_field_iter_begin(&field, schema, nullptr);
    while (in.bytes_left) {
        pb_wire_type_t wire;
        uint32_t tag;
        bool eof = false;
        if (!pb_decode_tag(&in, &wire, &tag, &eof)) return false;
        if (!pb_field_iter_find(&field, tag)) {
            if (!pb_skip_field(&in, wire)) return false;
            continue;
        }
        if (PB_HTYPE(field.type) == PB_HTYPE_REPEATED) {
            if (field.data_size > budget) return false;
            budget -= field.data_size;
        }
        if (wire != PB_WT_STRING) {
            if (!pb_skip_field(&in, wire)) return false;
            continue;
        }
        pb_istream_t sub;
        if (!pb_make_string_substream(&in, &sub)) return false;
        if (PB_LTYPE_IS_SUBMSG(field.type)) {
            if (!within_budget(sub, field.submsg_desc, budget, depth + 1)) return false;
        } else {
            const auto scale = PB_HTYPE(field.type) == PB_HTYPE_REPEATED ? std::max<size_t>(1,field.data_size) : 1;
            if (sub.bytes_left > budget / scale) return false;
            budget -= sub.bytes_left * scale;
        }
        if (!pb_close_string_substream(&in, &sub)) return false;
    }
    return true;
}

bool can_render(const kitty_game_v1_FieldSnapshot& snapshot)
{
    if (!snapshot.has_map || !snapshot.field_revision || !snapshot.has_owner_core ||
        !snapshot.has_owner_profile || !snapshot.has_owner_movement_stats || !snapshot.has_owner_motion ||
        !snapshot.owner_motion.movement_revision || !snapshot.owner_motion.has_state ||
        !snapshot.owner_motion.state.has_position || !snapshot.has_owner_drops || snapshot.owner_actor_id <= 0 ||
        snapshot.actors_count > 4096 || snapshot.npcs_count > 4096 || snapshot.mobs_count > 4096 ||
        snapshot.reactors_count > 4096 || snapshot.public_drops_count > 200 || snapshot.owner_drops.drops_count > 200)
        return false;
    std::unordered_set<int32_t> actors;
    bool found_owner = false;
    for (pb_size_t i = 0; i < snapshot.actors_count; ++i) {
        const auto& actor = snapshot.actors[i];
        if (!actor.has_character || !actor.character.has_appearance || !actor.character.name ||
            !actor.has_position || actor.character.character_id <= 0 ||
            !actors.insert(actor.character.character_id).second) return false;
        if (actor.character.character_id == snapshot.owner_actor_id) {
            const auto& position = snapshot.owner_motion.state.position;
            if (actor.position.x != position.x || actor.position.y != position.y) return false;
            found_owner = true;
        }
    }
    return found_owner;
}
}

void ReleaseField::operator()(kitty_game_v1_FieldSnapshot* snapshot) const
{
    pb_release(kitty_game_v1_FieldSnapshot_fields, snapshot);
    delete snapshot;
}

bool FieldTransfer::begin(uint64_t epoch, const kitty_game_v1_SnapshotBegin& begin)
{
    if (!epoch || epoch <= epoch_ || !begin.snapshot_id || !begin.total_bytes || begin.total_bytes > max_bytes ||
        begin.part_count != (begin.total_bytes + part_bytes - 1) / part_bytes || !begin.sha256 || begin.sha256->size != 32)
        return false;
    decoded_.reset();
    bytes_.clear();
    bytes_.reserve(begin.total_bytes);
    std::copy_n(begin.sha256->bytes, 32, digest_.begin());
    epoch_ = epoch;
    id_ = begin.snapshot_id;
    total_ = begin.total_bytes;
    expected_part_ = 0;
    return true;
}

bool FieldTransfer::part(uint64_t epoch, const kitty_game_v1_SnapshotPart& part)
{
    if (epoch != epoch_ || part.snapshot_id != id_ || part.index != expected_part_ || !total_ ||
        !part.payload || !part.payload->size || part.payload->size != std::min<size_t>(part_bytes, total_ - bytes_.size()))
        return false;
    bytes_.insert(bytes_.end(), part.payload->bytes, part.payload->bytes + part.payload->size);
    ++expected_part_;
    return true;
}

bool FieldTransfer::finish(uint64_t epoch, const kitty_game_v1_SnapshotEnd& end)
{
    if (!total_ || epoch != epoch_ || end.snapshot_id != id_ || bytes_.size() != total_) return false;
    std::array<uint8_t,32> digest{};
    picosha2::hash256(bytes_.begin(), bytes_.end(), digest.begin(), digest.end());
    if (digest != digest_) return false;
    auto wire = pb_istream_from_buffer(bytes_.data(), bytes_.size());
    auto scan = wire;
    size_t budget = 32 * 1024 * 1024;
    FieldSnapshot field(new kitty_game_v1_FieldSnapshot{});
    if (!within_budget(scan, kitty_game_v1_FieldSnapshot_fields, budget) ||
        !pb_decode(&wire, kitty_game_v1_FieldSnapshot_fields, field.get()) || !can_render(*field)) return false;
    decoded_ = std::move(field);
    std::vector<uint8_t>().swap(bytes_);
    total_ = 0;
    return true;
}

FieldSnapshot FieldTransfer::activate(uint64_t epoch, const kitty_game_v1_FieldActivated& event)
{
    if (epoch != epoch_ || event.snapshot_id != id_) return {};
    return std::move(decoded_);
}
}

