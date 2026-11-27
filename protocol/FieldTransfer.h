#pragma once
#include "field_state.pb.h"
#include "field.pb.h"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace jrc::game {
struct ReleaseField {
    void operator()(kitty_game_v1_FieldSnapshot* snapshot) const;
};
using FieldSnapshot = std::unique_ptr<kitty_game_v1_FieldSnapshot, ReleaseField>;

class FieldTransfer {
public:
    static constexpr uint32_t part_bytes = 48 * 1024, max_bytes = 8 * 1024 * 1024;
    bool begin(uint64_t epoch, const kitty_game_v1_SnapshotBegin& begin);
    bool part(uint64_t epoch, const kitty_game_v1_SnapshotPart& part);
    bool finish(uint64_t epoch, const kitty_game_v1_SnapshotEnd& end);
    FieldSnapshot activate(uint64_t epoch, const kitty_game_v1_FieldActivated& event);
    uint64_t id() const { return id_; }
    uint64_t epoch() const { return epoch_; }

private:
    uint64_t id_ = 0, epoch_ = 0;
    uint32_t total_ = 0, expected_part_ = 0;
    std::array<uint8_t, 32> digest_{};
    std::vector<uint8_t> bytes_;
    FieldSnapshot decoded_;
};
}

