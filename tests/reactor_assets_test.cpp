#include "support/assets.h"
#include "support/render_capture.h"

#include <doctest/doctest.h>

#include "client/Graphics/GraphicsGL.h"
#include "client/Gameplay/MapleMap/Reactor.h"
#include "client/Gameplay/Physics/Physics.h"
#include "client/Gameplay/Spawn.h"
#include "nlnx/nx.hpp"
#include "support/map_fixture.h"

#include <set>

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
}

namespace
{
    uint64_t draw_reactor(jrc::Reactor& reactor)
    {
        test_support::draws.clear();
        reactor.draw(0, 0, 1);
        REQUIRE(test_support::draws.size() == 1);
        return test_support::draws.front().bitmap.id();
    }

    jrc::Rectangle<int16_t> draw_reactor_bounds(jrc::Reactor& reactor)
    {
        test_support::draws.clear();
        reactor.draw(0, 0, 1);
        REQUIRE(test_support::draws.size() == 1);
        return test_support::draws.front().bounds;
    }
}

TEST_CASE("Reactor hits animate through server states before terminal removal")
{
    test_support::NxFile assets("Reactor.nx", nl::nx::reactor);
    test_support::MapFixture map({test_support::foothold(1, 0, 220, 300, 220)}, {}, 3);
    const jrc::Physics physics(map.root()["foothold"]);
    const jrc::Point<int16_t> position(180, 200);
    jrc::ReactorSpawn spawn(1, 2001, 0, position);
    std::unique_ptr<jrc::MapObject> spawned = spawn.instantiate(physics);
    auto* reactor_ptr = dynamic_cast<jrc::Reactor*>(spawned.get());
    REQUIRE(reactor_ptr);
    jrc::Reactor& reactor = *reactor_ptr;
    CHECK(reactor.get_position() == position);
    CHECK(physics.get_y_below(position).y() == 219);
    reactor.update(physics);
    CHECK(reactor.get_position() == position);
    CHECK(reactor.get_layer() == 3);

    const uint64_t initial = draw_reactor(reactor);
    const auto bounds = reactor.get_bounds();
    const auto& drawn = test_support::draws.front().bounds;
    CHECK(bounds.l() == drawn.l());
    CHECK(bounds.r() == drawn.r());
    CHECK(bounds.t() == drawn.t());
    CHECK(bounds.b() == drawn.b());
    CHECK(reactor.is_attackable());

    nl::node templateData = assets.root()["0002001.img"];
    for (int8_t state = 1; state <= 3; ++state)
    {
        std::set<uint64_t> idleframes;
        for (nl::node frame : templateData[std::to_string(state)])
        {
            if (frame.data_type() == nl::node::type::bitmap)
                idleframes.insert(frame.get_bitmap().id());
        }
        REQUIRE_FALSE(idleframes.empty());

        reactor.hit(state, position);
        const uint64_t hit = draw_reactor(reactor);
        CHECK(hit != initial);
        const auto hit_bounds = reactor.get_bounds();
        const auto hit_drawn = test_support::draws.front().bounds;
        CHECK(hit_bounds.l() == hit_drawn.l());
        CHECK(hit_bounds.r() == hit_drawn.r());
        CHECK(hit_bounds.t() == hit_drawn.t());
        CHECK(hit_bounds.b() == hit_drawn.b());

        for (int tick = 0; tick < 1000 && !idleframes.count(draw_reactor(reactor)); ++tick)
        {
            reactor.update(physics);
            CHECK(reactor.get_position() == position);
            CHECK(reactor.get_layer() == 3);
            const auto current_bounds = reactor.get_bounds();
            const auto current_drawn = draw_reactor_bounds(reactor);
            CHECK(current_bounds.l() == current_drawn.l());
            CHECK(current_bounds.r() == current_drawn.r());
            CHECK(current_bounds.t() == current_drawn.t());
            CHECK(current_bounds.b() == current_drawn.b());
        }

        CHECK(idleframes.count(draw_reactor(reactor)) > 0);
        CHECK(reactor.is_active());
        CHECK(reactor.is_attackable());
    }

    reactor.hit(4, position);
    CHECK_FALSE(reactor.is_attackable());
    CHECK(reactor.is_active());
    CHECK(draw_reactor(reactor) != 0);

    for (int tick = 0; tick < 2000 && reactor.is_active(); ++tick)
    {
        reactor.update(physics);
        CHECK(reactor.get_position() == position);
    }

    CHECK_FALSE(reactor.is_active());

    jrc::Reactor terminal(2, 2001, 4, position);
    CHECK_FALSE(terminal.is_attackable());
    for (int tick = 0; tick < 2000 && terminal.is_active(); ++tick)
        terminal.update(physics);
    CHECK_FALSE(terminal.is_active());
}
