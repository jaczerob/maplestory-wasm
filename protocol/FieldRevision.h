#pragma once
#include <cstdint>
#include <unordered_set>

namespace jrc::game {
// The public field revision. Revisions of the owner's accepted movement arrive only in MovementAccepted
// (feature movement.owner_echo_omitted), possibly before earlier deltas.
class FieldRevision {
public:
    void reset(uint64_t revision)
    {
        current_ = revision;
        omitted_.clear();
    }
    // A public delta's revision: true when it is the next one.
    bool next(uint64_t revision)
    {
        skip();
        if (revision != current_ + 1) return false;
        current_ = revision;
        return true;
    }
    // An accepted report's field revision, which no delta carries; zero when a delta carries it.
    bool omit(uint64_t revision)
    {
        if (!revision) return true;
        if (revision <= current_ || !omitted_.insert(revision).second) return false;
        skip();
        return true;
    }
    uint64_t current() const { return current_; }

private:
    void skip()
    {
        while (omitted_.erase(current_ + 1)) ++current_;
    }

    uint64_t current_ = 0;
    std::unordered_set<uint64_t> omitted_;
};
}
