#include "MapPrefetch.h"

#include "../../Graphics/Texture.h"
#include "../../Util/Misc.h"

#include "nlnx/bitmap.hpp"
#include "nlnx/nx.hpp"

#ifdef MS_PLATFORM_WASM
#include <emscripten.h>
#include <LazyFS/LazyFileBackend.h>
static_assert(jrc::MapPrefetch::CHUNK_SIZE == LazyFS::LazyFileBackend::CHUNK_SIZE);
#endif

#include <algorithm>

namespace jrc
{
    MapPrefetch::Range MapPrefetch::range(const nl::bitmap& bitmap)
    {
        return {bitmap.id() + 4, bitmap.length()};
    }

    std::vector<uint32_t> MapPrefetch::chunks(const std::vector<Range>& ranges, uint64_t chunk_size)
    {
        std::set<uint32_t> indices;
        for (const auto& [offset, length] : ranges)
            if (length > 0)
                for (uint64_t index = offset / chunk_size; index <= (offset + length - 1) / chunk_size; ++index)
                    indices.insert(static_cast<uint32_t>(index));
        return {indices.begin(), indices.end()};
    }

    void MapPrefetch::start(int32_t id)
    {
        if (id == mapid) return;
        *this = MapPrefetch();
        mapid = id;
#ifdef MS_PLATFORM_WASM
        EM_ASM({ if (Module.LazyFS.cancelPrefetch) Module.LazyFS.cancelPrefetch(); });
#endif
    }

    void MapPrefetch::begin()
    {
        started = true;
        name = NxHelper::Map::get_map_info_by_id(mapid).name;
        nl::node map = NxHelper::Map::get_map_node_name(mapid);
        const auto add = [this](const std::string& path) {
            if (seen.insert(path).second) pending.push_back(path);
        };
        for (nl::node back : map["back"])
            if (!back["bS"].get_string().empty())
                add("Back/" + back["bS"] + ".img/" + (back["ani"].get_bool() ? "ani/" : "back/") + back["no"].get_string());
        for (int layer = 0; layer < 8; ++layer)
        {
            nl::node src = map[std::to_string(layer)];
            const std::string tileset = src["info"]["tS"];
            for (nl::node tile : src["tile"])
                add("Tile/" + tileset + ".img/" + tile["u"].get_string() + "/" + tile["no"].get_string());
            for (nl::node obj : src["obj"])
                add("Obj/" + obj["oS"] + ".img/" + obj["l0"].get_string() + "/" + obj["l1"].get_string() + "/" +
                    obj["l2"].get_string());
        }
    }

    void MapPrefetch::walk(nl::node art)
    {
        if (art.data_type() == nl::node::type::bitmap)
            ranges.push_back(range(pixel_source(art).get_bitmap()));
        else
            for (nl::node child : art)
                walk(child);
    }

    void MapPrefetch::update()
    {
        if (mapid < 0) return;
        if (!started)
        {
            begin();
            return;
        }
        if (!pending.empty())
        {
            const size_t count = std::min(pending.size(), NODES_PER_UPDATE);
            for (size_t i = 0; i < count; ++i)
            {
                walk(nl::nx::map.resolve(pending.back()));
                pending.pop_back();
            }
            if (!pending.empty()) return;
            found = chunks(ranges);
#ifdef MS_PLATFORM_WASM
            EM_ASM({ Module.LazyFS.prefetch('Map.nx', Array.from(HEAPU32.subarray($0 >> 2, ($0 >> 2) + $1))); },
                found.data(), found.size());
#endif
        }
#ifdef MS_PLATFORM_WASM
        percent = EM_ASM_INT({ return Module.LazyFS.prefetchPercent(); });
#endif
    }
}
