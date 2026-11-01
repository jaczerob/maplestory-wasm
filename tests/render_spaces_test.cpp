#include <doctest/doctest.h>
#include "client/Graphics/RenderBatch.h"

#include <vector>

using jrc::RenderBatch::Batch;
using jrc::RenderBatch::Space;

namespace
{
    std::vector<Batch> plan(size_t world_end, size_t total, bool fade)
    {
        std::vector<Batch> batches;
        jrc::RenderBatch::each(world_end, total, fade, [&](Batch batch) { batches.push_back(batch); });
        return batches;
    }

    void check_coverage(const std::vector<Batch>& batches, size_t total)
    {
        size_t next = 0;
        for (const Batch& batch : batches)
        {
            CHECK(batch.first == next);
            CHECK(batch.count > 0);
            CHECK(batch.count <= jrc::RenderBatch::MAX_QUADS);
            next += batch.count;
        }
        CHECK(next == total);
    }
}

TEST_CASE("Render batches keep world, UI, and fade submission order")
{
    auto batches = plan(3, 8, true);
    REQUIRE(batches.size() == 3);
    CHECK(batches[0].first == 0);
    CHECK(batches[0].count == 3);
    CHECK(batches[0].space == Space::WORLD);
    CHECK(batches[1].first == 3);
    CHECK(batches[1].count == 4);
    CHECK(batches[1].space == Space::UI);
    CHECK(batches[2].first == 7);
    CHECK(batches[2].count == 1);
    CHECK(batches[2].space == Space::FADE);
    check_coverage(batches, 8);

    CHECK(plan(0, 0, false).empty());
    batches = plan(0, 3, true);
    REQUIRE(batches.size() == 2);
    CHECK(batches[0].space == Space::UI);
    CHECK(batches[1].space == Space::FADE);
    check_coverage(batches, 3);

    batches = plan(3, 3, false);
    REQUIRE(batches.size() == 1);
    CHECK(batches[0].space == Space::WORLD);
    check_coverage(batches, 3);
}

TEST_CASE("Render batches split at the index limit without gaps or overlap")
{
    constexpr size_t count = jrc::RenderBatch::MAX_QUADS + 1;
    auto batches = plan(count, count * 2 + 1, true);
    REQUIRE(batches.size() == 5);
    CHECK(batches[0].space == Space::WORLD);
    CHECK(batches[0].first == 0);
    CHECK(batches[0].count == jrc::RenderBatch::MAX_QUADS);
    CHECK(batches[1].space == Space::WORLD);
    CHECK(batches[1].first == jrc::RenderBatch::MAX_QUADS);
    CHECK(batches[1].count == 1);
    CHECK(batches[2].space == Space::UI);
    CHECK(batches[2].first == count);
    CHECK(batches[2].count == jrc::RenderBatch::MAX_QUADS);
    CHECK(batches[3].space == Space::UI);
    CHECK(batches[3].first == count + jrc::RenderBatch::MAX_QUADS);
    CHECK(batches[3].count == 1);
    CHECK(batches[4].space == Space::FADE);
    CHECK(batches[4].first == count * 2);
    CHECK(batches[4].count == 1);
    check_coverage(batches, count * 2 + 1);
}
