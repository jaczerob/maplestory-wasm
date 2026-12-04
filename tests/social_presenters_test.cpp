#include <doctest/doctest.h>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests swap the UI state and call the private wedding presenter.
#define private public
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Net/Appearance.h"
#include "client/Net/Wedding.h"

using namespace jrc;
using game::TypedField;

namespace
{
    std::vector<std::pair<std::string, UIChatbar::LineType>> lines;
    bool statusbar_present = true;

    // The status bar is an inert stand-in whose chat lines the test records.
    class TestState : public UIStateNull
    {
        UIElement* get(UIElement::Type type) override
        {
            alignas(UIStatusbar) static unsigned char storage[sizeof(UIStatusbar)];
            return type == UIElement::STATUSBAR && statusbar_present ? reinterpret_cast<UIStatusbar*>(storage) : nullptr;
        }
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            UI::get().state = std::make_unique<TestState>();
            lines.clear();
            statusbar_present = true;
        }
        ~Fixture() { UI::get().state = std::make_unique<UIStateNull>(); }
    };

    void progress(uint32_t step, bool ended = false)
    {
        TypedField::get().wedding_progressed({step, 7, 8, ended});
    }

    using Lines = std::vector<std::pair<std::string, UIChatbar::LineType>>;
}

namespace jrc
{
    namespace game
    {
        TypedField& TypedField::get()
        {
            static TypedField field;
            return field;
        }
    }

    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType type) { lines.emplace_back(line, type); }
}

TEST_CASE("An appearance becomes a look: gender, skin, face, hair and the equipped slots")
{
    kitty_game_v1_EquippedItem items[] = {{1040002, -5}, {1302000, -11}, {1060002, -6}};
    const auto look = game::look_entry({1, 2, 21000, 31000, 3, items});
    CHECK(look.female);
    CHECK(look.skin == 2);
    CHECK(look.faceid == 21000);
    CHECK(look.hairid == 31000);
    CHECK(look.equips == std::map<int8_t, int32_t>{{5, 1040002}, {6, 1060002}, {11, 1302000}});
    CHECK(look.maskedequips.empty());
}

TEST_CASE("A cash item covers the regular item in its slot, which stays masked, other slots are ignored")
{
    kitty_game_v1_EquippedItem items[] = {{1702000, -111}, {1302000, -11}, {1002000, -101}, {4000000, 1}, {1,  -100},
        {2, -200}, {3, 0}};
    const auto look = game::look_entry({0, 0, 20000, 30000, 7, items});
    CHECK_FALSE(look.female);
    CHECK(look.equips == std::map<int8_t, int32_t>{{1, 1002000}, {11, 1702000}});
    CHECK(look.maskedequips == std::map<int8_t, int32_t>{{11, 1302000}});
}

TEST_CASE("An empty appearance is a bare look")
{
    const auto look = game::look_entry({});
    CHECK_FALSE(look.female);
    CHECK(look.faceid == 0);
    CHECK(look.equips.empty());
    CHECK(look.maskedequips.empty());
}

TEST_CASE("Wedding steps read as the officiator's lines, the ceremony end and unknown steps say nothing")
{
    CHECK(wedding::step_text(0, false) == "The wedding ceremony has begun.");
    CHECK(wedding::step_text(1, false) == "Guests may now bless the couple.");
    CHECK(wedding::step_text(4, false) == "The couple are now married. Congratulations!");
    for (const uint32_t step : {2u, 3u, 5u, 255u, 256u})
    {
        CAPTURE(step);
        CHECK(wedding::step_text(step, false).empty());
    }
    for (const uint32_t step : {0u, 1u, 3u, 4u}) CHECK(wedding::step_text(step, true).empty());
}

TEST_CASE("WeddingProgressed prints one yellow line per known step and nothing otherwise")
{
    Fixture fixture;
    progress(0);
    progress(3, true);
    progress(1);
    progress(2);
    progress(4);
    CHECK(lines == Lines{{"The wedding ceremony has begun.", UIChatbar::YELLOW},
        {"Guests may now bless the couple.", UIChatbar::YELLOW},
        {"The couple are now married. Congratulations!", UIChatbar::YELLOW}});

    statusbar_present = false;
    lines.clear();
    progress(0);
    CHECK(lines.empty());
}
