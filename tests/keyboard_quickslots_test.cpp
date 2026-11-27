#include <doctest/doctest.h>

#include "client/IO/Keyboard.h"

#include <GLFW/glfw3.h>

TEST_CASE("Quickslot layout defaults, changes, and reflects current mappings")
{
    jrc::Keyboard keyboard;
    const auto initial_revision = keyboard.get_quickslots_revision();

    CHECK(keyboard.get_quickslots() == jrc::Keyboard::DEFAULT_QUICKSLOTS);
    CHECK(keyboard.get_quickslots().size() == 12);
    CHECK(keyboard.get_quickslots() == (jrc::Keyboard::Quickslots{42, 82, 71, 73, 29, 83, 79, 81, 67, 68, 69, 70}));
    CHECK_FALSE(keyboard.set_quickslots(jrc::Keyboard::DEFAULT_QUICKSLOTS));

    jrc::Keyboard::Quickslots custom{ 30, 82, 71, 73, 29, 83, 79, 81 };
    CHECK(keyboard.set_quickslots(custom));
    CHECK(keyboard.get_quickslots_revision() == initial_revision + 1);
    CHECK(keyboard.get_quickslots() == custom);
    CHECK_FALSE(keyboard.set_quickslots(custom));

    for (const size_t count : {12u, 24u})
    {
        jrc::Keyboard::Quickslots expanded(count, 30);
        CHECK(keyboard.set_quickslots(expanded));
        CHECK(keyboard.get_quickslots().size() == count);
    }
    const auto before_invalid = keyboard.get_quickslots();
    CHECK_FALSE(keyboard.set_quickslots(jrc::Keyboard::Quickslots(25, 30)));
    CHECK_FALSE(keyboard.set_quickslots(jrc::Keyboard::Quickslots(7, 30)));
    CHECK(keyboard.get_quickslots() == before_invalid);
    const auto user_revision = keyboard.get_quickslots_revision();
    CHECK(keyboard.set_quickslots_from_server(jrc::Keyboard::DEFAULT_QUICKSLOTS));
    CHECK(keyboard.get_quickslots_revision() == user_revision);

    CHECK(keyboard.set_quickslots(custom));

    const auto key = keyboard.get_quickslots().front();
    CHECK(keyboard.get_maple_mapping(key) == jrc::Keyboard::Mapping{});

    keyboard.assign(key, static_cast<uint8_t>(jrc::KeyType::SKILL), 1001000);
    CHECK(keyboard.get_maple_mapping(key) == jrc::Keyboard::Mapping(jrc::KeyType::SKILL, 1001000));

    custom[0] = 255;
    CHECK(keyboard.set_quickslots(custom));
    CHECK(keyboard.get_quickslots().front() == 255);
    CHECK(keyboard.get_maple_mapping(255) == jrc::Keyboard::Mapping{});

    keyboard.assign(255, static_cast<uint8_t>(jrc::KeyType::SKILL), 2001000);
    keyboard.remove(255);
    CHECK(keyboard.get_maple_mapping(key) == jrc::Keyboard::Mapping(jrc::KeyType::SKILL, 1001000));
}

TEST_CASE("Quickslot save state retries failures and ignores stale acknowledgements")
{
    jrc::Keyboard keyboard;
    auto saved = keyboard.get_quickslots();
    saved[0] = 16;
    REQUIRE(keyboard.set_quickslots(saved));
    CHECK(keyboard.get_quickslots_needs_save());

    keyboard.acknowledge_quickslots(saved);
    CHECK_FALSE(keyboard.get_quickslots_needs_save());

    auto newer = saved;
    newer[0] = 17;
    REQUIRE(keyboard.set_quickslots(newer));
    keyboard.acknowledge_quickslots(saved);
    CHECK(keyboard.get_quickslots_needs_save());
    keyboard.acknowledge_quickslots(newer);
    CHECK_FALSE(keyboard.get_quickslots_needs_save());

    REQUIRE(keyboard.set_quickslots(saved));
    CHECK_FALSE(keyboard.set_quickslots_from_server(keyboard.get_quickslots()));
    CHECK_FALSE(keyboard.get_quickslots_needs_save());

    REQUIRE(keyboard.set_quickslots(newer));
    const auto current = keyboard.get_quickslots();
    CHECK_FALSE(keyboard.set_quickslots_from_server(jrc::Keyboard::Quickslots(25, 1)));
    CHECK(keyboard.get_quickslots() == current);
    CHECK(keyboard.get_quickslots_needs_save());
}

TEST_CASE("GLFW key lookup excludes unsupported and empty table entries")
{
    const jrc::Keyboard keyboard;

    CHECK(keyboard.get_maple_key(GLFW_KEY_A) == 30);
    CHECK_FALSE(keyboard.get_maple_key(GLFW_KEY_LEFT).has_value());
    CHECK_FALSE(keyboard.get_maple_key(0).has_value());
    CHECK(jrc::Keyboard::is_bindable_key(30));
    CHECK_FALSE(jrc::Keyboard::is_bindable_key(0));
    CHECK_FALSE(jrc::Keyboard::is_bindable_key(14));
    CHECK_FALSE(jrc::Keyboard::is_bindable_key(255));
}

TEST_CASE("Maple key display names cover supported keys and reject unsupported codes")
{
    CHECK(jrc::Keyboard::display_name(30) == "A");
    CHECK(jrc::Keyboard::display_name(2) == "1");
    CHECK(jrc::Keyboard::display_name(59) == "F1");
    CHECK(jrc::Keyboard::display_name(67) == "F9");
    CHECK(jrc::Keyboard::display_name(68) == "F10");
    CHECK(jrc::Keyboard::display_name(69) == "F11");
    CHECK(jrc::Keyboard::display_name(70) == "F12");
    CHECK(jrc::Keyboard::display_name(73) == "PgUp");
    CHECK(jrc::Keyboard::display_name(29) == "Ctrl");
    CHECK(jrc::Keyboard::display_name(85) == "Ctrl");
    CHECK(jrc::Keyboard::display_name(86) == "Shift");
    CHECK(jrc::Keyboard::display_name(87) == "Alt");
    CHECK(jrc::Keyboard::display_name(88) == "ScrLk");
    CHECK(jrc::Keyboard::display_name(0).empty());
    CHECK(jrc::Keyboard::display_name(14).empty());
    CHECK(jrc::Keyboard::display_name(255).empty());
    for (int key = 1; key < 256; ++key)
    {
        const auto name = jrc::Keyboard::display_name(static_cast<uint8_t>(key));
        if (jrc::Keyboard::is_bindable_key(static_cast<uint8_t>(key)))
            CHECK_FALSE(name.empty());
        else
            CHECK(name.empty());
    }
}

TEST_CASE("Placing a quickslot key swaps with the slot using it, folds right modifiers, and ignores bad slots")
{
    jrc::Keyboard::Quickslots keys{42, 82, 71, 73, 29, 83, 79, 81};

    // A free key just replaces the slot's key.
    jrc::Keyboard::place_quickslot_key(keys, 0, 16);
    CHECK(keys == jrc::Keyboard::Quickslots{16, 82, 71, 73, 29, 83, 79, 81});
    // A key another slot uses moves here and that slot takes this slot's old key.
    jrc::Keyboard::place_quickslot_key(keys, 1, 29);
    CHECK(keys == jrc::Keyboard::Quickslots{16, 29, 71, 73, 82, 83, 79, 81});
    // Right Ctrl counts as left Ctrl, so it is the same key again.
    jrc::Keyboard::place_quickslot_key(keys, 1, 85);
    CHECK(keys == jrc::Keyboard::Quickslots{16, 29, 71, 73, 82, 83, 79, 81});
    jrc::Keyboard::place_quickslot_key(keys, 7, 86);
    CHECK(keys.back() == 42);
    // Out of range slots change nothing.
    const auto before = keys;
    jrc::Keyboard::place_quickslot_key(keys, keys.size(), 30);
    CHECK(keys == before);
}
