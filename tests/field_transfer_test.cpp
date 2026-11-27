// Native checks for bounded field snapshot assembly and activation.
#include "FieldTransfer.h"
#include "picosha2/picosha2.h"
#include "pb_encode.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

using namespace jrc::game;

namespace {
int failures = 0;

void check(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

// Encodes a renderable field whose NPC list makes the payload span two parts.
std::vector<uint8_t> snapshot_bytes(bool with_owner, size_t npcs = 4000)
{
    kitty_game_v1_FieldSnapshot snap{};
    char name[] = "Hero";
    kitty_game_v1_FieldActor actor{};
    actor.has_character = actor.character.has_appearance = actor.has_position = true;
    actor.character.character_id = with_owner ? 7 : 8;
    actor.character.name = name;
    actor.position = {5, 10};
    std::vector<kitty_game_v1_FieldNpc> list(npcs);
    for (size_t i = 0; i < npcs; ++i) {
        list[i].object_id = static_cast<int32_t>(1000 + i);
        list[i].template_id = 2100;
        list[i].has_position = true;
        list[i].position = {static_cast<int32_t>(i), -20};
    }
    snap.owner_actor_id = 7;
    snap.field_revision = 1;
    snap.has_map = true;
    snap.map.map_id = 10000;
    snap.actors = &actor;
    snap.actors_count = 1;
    snap.npcs = list.data();
    snap.npcs_count = static_cast<pb_size_t>(npcs);
    snap.has_owner_core = snap.has_owner_profile = snap.has_owner_movement_stats = true;
    snap.has_owner_drops = snap.has_owner_motion = true;
    snap.owner_motion.movement_revision = 1;
    snap.owner_motion.has_state = snap.owner_motion.state.has_position = true;
    snap.owner_motion.state.position = {5, 10};
    size_t size = 0;
    pb_get_encoded_size(&size, kitty_game_v1_FieldSnapshot_fields, &snap);
    std::vector<uint8_t> bytes(size);
    auto out = pb_ostream_from_buffer(bytes.data(), bytes.size());
    check(pb_encode(&out, kitty_game_v1_FieldSnapshot_fields, &snap), "encode snapshot");
    return bytes;
}

struct Bytes {
    explicit Bytes(const uint8_t* data, size_t size)
        : array(static_cast<pb_bytes_array_t*>(std::malloc(PB_BYTES_ARRAY_T_ALLOCSIZE(size))))
    {
        array->size = static_cast<pb_size_t>(size);
        if (size) std::memcpy(array->bytes, data, size);
    }
    ~Bytes() { std::free(array); }
    pb_bytes_array_t* array;
};

struct Transfer {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> digest = std::vector<uint8_t>(32);
    uint64_t id = 9;

    explicit Transfer(std::vector<uint8_t> payload) : bytes(std::move(payload))
    {
        picosha2::hash256(bytes.begin(), bytes.end(), digest.begin(), digest.end());
    }
    uint32_t parts() const { return static_cast<uint32_t>((bytes.size() + FieldTransfer::part_bytes - 1) / FieldTransfer::part_bytes); }
    bool begin(FieldTransfer& t, uint64_t epoch, uint32_t total = 0) const
    {
        Bytes sha(digest.data(), digest.size());
        kitty_game_v1_SnapshotBegin b{id, total ? total : static_cast<uint32_t>(bytes.size()), parts(), sha.array};
        if (total) b.part_count = (total + FieldTransfer::part_bytes - 1) / FieldTransfer::part_bytes;
        return t.begin(epoch, b);
    }
    bool part(FieldTransfer& t, uint64_t epoch, uint32_t index) const
    {
        const size_t start = size_t{index} * FieldTransfer::part_bytes;
        const size_t size = std::min<size_t>(FieldTransfer::part_bytes, bytes.size() - start);
        Bytes payload(bytes.data() + start, size);
        return t.part(epoch, {id, index, payload.array});
    }
    bool all(FieldTransfer& t, uint64_t epoch) const
    {
        if (!begin(t, epoch)) return false;
        for (uint32_t i = 0; i < parts(); ++i)
            if (!part(t, epoch, i)) return false;
        return t.finish(epoch, {id});
    }
};

void test_golden_snapshot()
{
    FieldTransfer t;
    Transfer golden(snapshot_bytes(true));
    check(golden.parts() == 2, "fixture spans two parts");
    check(golden.all(t, 4), "complete transfer verifies");
    check(!t.activate(4, {10}), "activation for another snapshot is refused");
    auto field = t.activate(4, {9});
    check(field && field->npcs_count == 4000 && field->owner_actor_id == 7, "activation yields the decoded field");
    check(!t.activate(4, {9}), "a snapshot activates once");
}

void test_rejected_parts()
{
    Transfer golden(snapshot_bytes(true));
    FieldTransfer missing;
    check(golden.begin(missing, 1) && !golden.part(missing, 1, 1), "a skipped part is refused");
    FieldTransfer repeated;
    check(golden.begin(repeated, 1) && golden.part(repeated, 1, 0) && !golden.part(repeated, 1, 0), "a repeated part is refused");
    FieldTransfer early;
    check(golden.begin(early, 1) && golden.part(early, 1, 0) && !early.finish(1, {golden.id}), "an incomplete transfer cannot finish");
    FieldTransfer oversized;
    check(!golden.begin(oversized, 1, FieldTransfer::max_bytes + 1), "an oversized total is refused");
    FieldTransfer wrong_epoch;
    check(golden.begin(wrong_epoch, 2) && !golden.part(wrong_epoch, 3, 0), "a part from another epoch is refused");
}

void test_digest_and_epochs()
{
    Transfer corrupt(snapshot_bytes(true));
    corrupt.digest[0] ^= 0xff;
    FieldTransfer t;
    check(!corrupt.all(t, 5), "a bad digest is refused");
    Transfer golden(snapshot_bytes(true));
    check(golden.all(t, 6), "a fresh epoch recovers after a failure");
    check(!golden.begin(t, 6) && !golden.begin(t, 5), "a stale or repeated epoch cannot restart");
    check(golden.all(t, 7) && t.activate(7, {9}), "the next epoch replaces the field");
}

void test_unrenderable()
{
    FieldTransfer t;
    Transfer orphan(snapshot_bytes(false, 1));
    check(!orphan.all(t, 1), "a snapshot without the owner actor is refused");
}
}

int main()
{
    test_golden_snapshot();
    test_rejected_parts();
    test_digest_and_epochs();
    test_unrenderable();
    if (failures) return 1;
    std::puts("field transfer tests passed");
    return 0;
}
