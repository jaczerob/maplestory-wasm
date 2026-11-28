#pragma once
#include "nlnx/node.hpp"

#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace jrc
{
    // Streams a map's background, tile and object art into the LazyFS browser cache in the background.
    // The NX walk spreads over updates; the media chunks download asynchronously, one map at a time.
    class MapPrefetch
    {
    public:
        // LazyFileBackend::CHUNK_SIZE: the unit LazyFS fetches and caches.
        static constexpr uint64_t CHUNK_SIZE = 2048 * 1024;
        // Art nodes walked per update.
        static constexpr size_t NODES_PER_UPDATE = 48;

        using Range = std::pair<uint64_t, uint64_t>;

        // The bytes bitmap::data() reads for a bitmap: 4 * width * height after a 4 byte header.
        static Range range(const nl::bitmap& bitmap);
        // Indices of the chunk_size chunks covering ranges (offset, length), sorted and unique.
        static std::vector<uint32_t> chunks(const std::vector<Range>& ranges, uint64_t chunk_size = CHUNK_SIZE);

        // Prefetches mapid's art (-1: none); a different map replaces the one in progress, the same map continues.
        void start(int32_t mapid);
        // Walks the next nodes, hands the chunks to LazyFS when done, and polls its progress.
        void update();

        int32_t get_map() const { return mapid; }
        // The map's name, known once the walk starts.
        const std::string& get_name() const { return name; }
        // Download progress to show, or -1 while walking, when idle, done, or already cached.
        int get_percent() const { return percent; }
        // Whether the walk finished; chunk_ids() then lists the map's art chunks.
        bool walked() const { return started && pending.empty(); }
        const std::vector<uint32_t>& chunk_ids() const { return found; }

    private:
        void begin();
        void walk(nl::node art);

        int32_t mapid = -1;
        bool started = false;
        std::string name;
        // Art paths still to walk and the ones seen, so shared tiles and objects walk once.
        std::vector<std::string> pending;
        std::set<std::string> seen;
        std::vector<Range> ranges;
        std::vector<uint32_t> found;
        int percent = -1;
    };
}
