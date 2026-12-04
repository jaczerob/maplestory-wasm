#include <doctest/doctest.h>

#include "support/assets.h"

#include "client/Character/CharEffect.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

#include <string>

// Art the D06 and D07 presenters draw: heal numbers, the catch effect and cash item effects.
namespace
{
    // Frames an Animation would load from node: its numbered bitmap children.
    size_t frames(nl::node node)
    {
        size_t count = 0;
        for (nl::node child : node)
            count += child.data_type() == nl::node::type::bitmap;
        return count;
    }
}

TEST_CASE("Heal numbers have a digit set in both sizes")
{
    test_support::NxFile effect("Effect.nx", nl::nx::effect);
    for (const char* set : {"NoBlue0", "NoBlue1"})
    {
        CAPTURE(set);
        const nl::node digits = nl::nx::effect["BasicEff.img"][set];
        for (char digit = '0'; digit <= '9'; ++digit)
            CHECK(digits[std::string(1, digit)].data_type() == nl::node::type::bitmap);
    }
}

TEST_CASE("The catch effect is an animation")
{
    test_support::NxFile effect("Effect.nx", nl::nx::effect);
    CHECK(frames(nl::nx::effect["BasicEff.img"]["Catch"]["Success"]) > 0);
    CHECK(frames(nl::nx::effect["BasicEff.img"]["Catch"]["Missing"]) == 0);
}

TEST_CASE("Script item buffs play their ItemEff art or the basic buff effect")
{
    test_support::NxFile effect("Effect.nx", nl::nx::effect);
    CHECK(frames(jrc::CharEffect::item_buff(2022109)) > 0);
    CHECK(jrc::CharEffect::item_buff(2022109) != nl::nx::effect["BasicEff.img"]["Buff"]);
    CHECK(jrc::CharEffect::item_buff(2000000) == nl::nx::effect["BasicEff.img"]["Buff"]); // No ItemEff art.
    CHECK(jrc::CharEffect::item_buff(0) == nl::nx::effect["BasicEff.img"]["Buff"]);
    CHECK(frames(nl::nx::effect["BasicEff.img"]["Buff"]) > 0);
}

TEST_CASE("Cash effect items resolve to drawable art in each layout")
{
    test_support::NxFile item("Item.nx", nl::nx::item);
    CHECK(frames(jrc::CharEffect::item_effect(5010000)) > 0); // effect/default
    CHECK(frames(jrc::CharEffect::item_effect(5010021)) > 0); // empty default, effect/stand1
    CHECK(frames(jrc::CharEffect::item_effect(5010020)) > 0); // layered effect/0
    CHECK(frames(jrc::CharEffect::item_effect(5010008)) > 0); // frames directly under effect

    size_t drawn = 0, items = 0;
    for (nl::node entry : nl::nx::item["Cash"]["0501.img"])
    {
        ++items;
        drawn += frames(jrc::CharEffect::item_effect(std::stoi(entry.name()))) > 0;
    }
    CAPTURE(items);
    CHECK(drawn == items - 2); // 5010044 (spectrum) and 5010056 (walk1 only) have no standing art.
}

TEST_CASE("Unknown and non-effect items have no cash effect art")
{
    test_support::NxFile item("Item.nx", nl::nx::item);
    CHECK(frames(jrc::CharEffect::item_effect(5019999)) == 0);
    CHECK(frames(jrc::CharEffect::item_effect(5000000)) == 0);
    CHECK(frames(jrc::CharEffect::item_effect(0)) == 0);
    CHECK(frames(jrc::CharEffect::item_effect(-5010000)) == 0);
}
