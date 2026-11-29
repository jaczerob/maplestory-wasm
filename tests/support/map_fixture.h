#pragma once

#include "nlnx/file.hpp"
#include "nlnx/node.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace test_support
{
    struct MapNode
    {
        std::string name;
        int64_t value = 0;
        std::vector<MapNode> children;
    };

    inline MapNode foothold(int id, int x1, int y1, int x2, int y2, int prev = 0, int next = 0)
    {
        return {std::to_string(id), 0, {{"x1", x1}, {"y1", y1}, {"x2", x2}, {"y2", y2}, {"prev", prev}, {"next", next}}};
    }

    inline MapNode rope(int id, int x, int top, int bottom, bool ladder = false)
    {
        return {std::to_string(id), 0, {{"x", x}, {"y1", top}, {"y2", bottom}, {"l", ladder}}};
    }

    // A temporary NX file holding a tree of integer leaves.
    class NxFixture
    {
    public:
        explicit NxFixture(MapNode root)
        {
            struct Record { MapNode node; uint32_t first = 0; };
            std::vector<Record> records{{std::move(root)}};
            for (size_t index = 0; index < records.size(); ++index)
            {
                auto children = records[index].node.children;
                std::sort(children.begin(), children.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
                records[index].first = static_cast<uint32_t>(records.size());
                for (const auto& child : children)
                    records.push_back({child});
            }
            const size_t string_table = 52 + records.size() * 20;
            std::vector<uint8_t> bytes(string_table + records.size() * 8);
            const auto put = [&](size_t offset, auto value) { std::memcpy(bytes.data() + offset, &value, sizeof(value)); };
            put(0, uint32_t(0x34474B50));
            put(4, static_cast<uint32_t>(records.size()));
            put(8, uint64_t(52));
            put(16, static_cast<uint32_t>(records.size()));
            put(20, static_cast<uint64_t>(string_table));
            for (size_t index = 0; index < records.size(); ++index)
            {
                const auto& record = records[index];
                put(52 + index * 20, static_cast<uint32_t>(index));
                put(56 + index * 20, record.first);
                put(60 + index * 20, static_cast<uint16_t>(record.node.children.size()));
                put(62 + index * 20, uint16_t(record.node.children.empty() ? 1 : 0));
                put(64 + index * 20, record.node.value);
                put(string_table + index * 8, static_cast<uint64_t>(bytes.size()));
                const size_t offset = bytes.size();
                bytes.resize(offset + 2 + record.node.name.size());
                put(offset, static_cast<uint16_t>(record.node.name.size()));
                std::memcpy(bytes.data() + offset + 2, record.node.name.data(), record.node.name.size());
            }
            path = std::filesystem::temp_directory_path() / ("kitty-map-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".fixture");
            std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            file = std::make_unique<nl::file>(path.string());
        }

        ~NxFixture() { file.reset(); std::filesystem::remove(path); }
        nl::node root() const { return file->root(); }

    private:
        std::filesystem::path path;
        std::unique_ptr<nl::file> file;
    };

    // A map's footholds (in one layer) and ropes.
    class MapFixture : public NxFixture
    {
    public:
        MapFixture(std::vector<MapNode> floors, std::vector<MapNode> ropes = {}, int layer = 0)
            : NxFixture({"", 0, {{"foothold", 0, {{std::to_string(layer), 0, {{"0", 0, std::move(floors)}}}}},
                {"ladderRope", 0, std::move(ropes)}}}) {}
    };
}
