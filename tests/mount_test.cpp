#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// Tests read the pending mount command and the loaded art.
#define private public
#include "client/Net/TypedField.h"
#include "client/Character/Morph.h"
#include "client/Character/Mount.h"
#undef private
#include "client/Constants.h"
#include "client/Gameplay/Stage.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/InventoryCommands.h"
#include "client/Net/Mounts.h"
#include "client/Net/SpecialItems.h"
#include "nlnx/file.hpp"
#include "nlnx/nx.hpp"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    constexpr int32_t OWNER = 7, OTHER = 8, GONE = 9, RIDING = 1004, HOG = 1902000, SADDLE = 1912000, SHIP = 1932000;

    std::vector<ClientEnvelope> commands;
    std::vector<std::pair<int16_t, int32_t>> used;
    std::vector<std::pair<Text::Color, std::string>> statuses;
    // Mount changes as (character, look); get_character records the character it returned.
    std::vector<std::pair<int32_t, MountLook>> rides;
    int32_t looked_up = 0;
    uint64_t next_sequence = 0;
    bool send_ok = true;

    // Texture draws as (origin, position, mirrored) and Morph action draws by their first frame's delay.
    std::vector<std::tuple<Point<int16_t>, Point<int16_t>, bool>> texture_draws;
    std::vector<uint16_t> animation_draws;
}

// The mount seam's real builders and results run against a doubled socket, status line, stage and art.
namespace jrc
{
    namespace game
    {
        TypedField& TypedField::get()
        {
            static TypedField field;
            return field;
        }

        uint64_t TypedField::send(ClientEnvelope& cmd)
        {
            commands.push_back(cmd);
            return send_ok ? ++next_sequence : 0;
        }

        void TypedField::use_item(int16_t slot, int32_t item_id) { used.emplace_back(slot, item_id); }
        void TypedField::move_item(InventoryType::Id, int16_t, InventoryType::Id, int16_t) {}
        void TypedField::drop_item(InventoryType::Id, int16_t, int32_t) {}
        void TypedField::arrange(InventoryType::Id, bool) {}
    }

    void special_items::throw_item(int32_t) {}
    void special_items::enhance(int16_t, InventoryType::Id, int16_t) {}

    void messaging::show_status(Text::Color color, const std::string& message) { statuses.emplace_back(color, message); }

    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }

    // Departed characters have no object; the mount double only records which one it was given.
    Optional<Char> Stage::get_character(int32_t cid)
    {
        alignas(Char) static unsigned char storage[sizeof(Char)];
        looked_up = cid;
        return cid == GONE ? Optional<Char>() : Optional<Char>(reinterpret_cast<Char*>(storage));
    }

    void Char::set_mount(const MountLook& ride) { rides.emplace_back(looked_up, ride); }

    Texture::Texture(nl::node src) : origin(src["origin"]) {}
    Texture::~Texture() {}
    void Texture::draw(const DrawArgument& args) const
    {
        texture_draws.emplace_back(origin, args.getpos(), args.get_xscale() < 0);
    }

    Animation::Animation(nl::node src) : delay(static_cast<uint16_t>(src["0"]["delay"].get_integer())) {}
    bool Animation::update() { return false; }
    void Animation::reset() {}
    void Animation::draw(const DrawArgument&, float) const { animation_draws.push_back(delay); }
}

namespace
{
    // A minimal NX (PKG4) writer: nodes named by slash paths, holding integers, strings, vectors or bitmaps.
    class NxWriter
    {
    public:
        void integer(const std::string& path, int64_t value) { set(path, 1, &value); }
        void text(const std::string& path, const std::string& value) { texts[path] = value; set(path, 3, nullptr); }
        void vector(const std::string& path, int32_t x, int32_t y)
        {
            const int32_t xy[2] = {x, y};
            set(path, 4, xy);
        }
        // A 16x16 bitmap layer with its origin, z layer and optional navel.
        void layer(const std::string& path, Point<int16_t> origin, const std::string& z, const Point<int16_t>* navel = nullptr)
        {
            const uint16_t size[4] = {0, 0, 16, 16};
            set(path, 5, size);
            vector(path + "/origin", origin.x(), origin.y());
            text(path + "/z", z);
            if (navel) vector(path + "/map/navel", navel->x(), navel->y());
        }

        void write(const std::filesystem::path& file) const
        {
            std::set<std::string> paths{""};
            for (const auto& value : values)
                for (size_t at = value.first.find('/'); ; at = value.first.find('/', at + 1)) {
                    paths.insert(value.first.substr(0, at));
                    if (at == std::string::npos) break;
                }
            std::map<std::string, std::vector<std::string>> children;
            for (const auto& path : paths)
                if (!path.empty()) children[parent(path)].push_back(path);
            for (auto& list : children)
                std::sort(list.second.begin(), list.second.end(), [](const std::string& a, const std::string& b) {
                    return leaf(a) < leaf(b);
                });

            std::vector<std::string> order{""};
            std::map<std::string, uint32_t> first;
            for (size_t i = 0; i < order.size(); ++i) {
                first[order[i]] = static_cast<uint32_t>(order.size());
                for (const auto& child : children[order[i]]) order.push_back(child);
            }
            std::vector<std::string> strings;
            std::map<std::string, uint32_t> string_ids;
            auto string_id = [&](const std::string& s) {
                auto found = string_ids.emplace(s, static_cast<uint32_t>(strings.size()));
                if (found.second) strings.push_back(s);
                return found.first->second;
            };

            const uint64_t node_offset = 52;
            std::vector<uint8_t> bytes(node_offset + 20 * order.size());
            for (size_t i = 0; i < order.size(); ++i) {
                const auto& path = order[i];
                const size_t at = node_offset + 20 * i;
                put<uint32_t>(bytes, at, string_id(leaf(path)));
                put<uint32_t>(bytes, at + 4, first[path]);
                put<uint16_t>(bytes, at + 8, static_cast<uint16_t>(children[path].size()));
                if (auto value = values.find(path); value != values.end()) {
                    put<uint16_t>(bytes, at + 10, value->second.first);
                    std::memcpy(bytes.data() + at + 12, value->second.second.data(), 8);
                    if (value->second.first == 3) put<uint32_t>(bytes, at + 12, string_id(texts.at(path)));
                }
            }
            const uint64_t string_offset = bytes.size();
            bytes.resize(bytes.size() + 8 * strings.size());
            for (size_t i = 0; i < strings.size(); ++i) {
                put<uint64_t>(bytes, string_offset + 8 * i, bytes.size());
                const size_t at = bytes.size();
                bytes.resize(at + 2 + strings[i].size());
                put<uint16_t>(bytes, at, static_cast<uint16_t>(strings[i].size()));
                std::memcpy(bytes.data() + at + 2, strings[i].data(), strings[i].size());
            }
            put<uint32_t>(bytes, 0, 0x34474B50);
            put<uint32_t>(bytes, 4, static_cast<uint32_t>(order.size()));
            put<uint64_t>(bytes, 8, node_offset);
            put<uint32_t>(bytes, 16, static_cast<uint32_t>(strings.size()));
            put<uint64_t>(bytes, 20, string_offset);
            put<uint64_t>(bytes, 32, bytes.size());
            put<uint64_t>(bytes, 44, bytes.size());
            std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }

    private:
        template <typename T>
        static void put(std::vector<uint8_t>& bytes, size_t at, T value) { std::memcpy(bytes.data() + at, &value, sizeof(value)); }
        static std::string parent(const std::string& path)
        {
            const size_t at = path.rfind('/');
            return at == std::string::npos ? "" : path.substr(0, at);
        }
        static std::string leaf(const std::string& path) { return path.substr(path.rfind('/') + 1); }

        void set(const std::string& path, uint16_t type, const void* data)
        {
            std::array<uint8_t, 8> raw{};
            if (data) std::memcpy(raw.data(), data, 8);
            values[path] = {type, raw};
        }

        std::map<std::string, std::pair<uint16_t, std::array<uint8_t, 8>>> values;
        std::map<std::string, std::string> texts;
    };

    constexpr Point<int16_t> HOG_NAVEL{3, -51}, SHIP_NAVEL{6, -38}, BODY_ORIGIN{34, 50}, SADDLE_FRONT{16, 55},
        SADDLE_REAR{0, 60}, LADDER_ORIGIN{22, 74}, SHIP_FRONT{30, 48}, SHIP_REAR{36, 116};

    // Character and Morph art shaped like the v83 assets: a hog with a saddle, a saddle-less ship and morph 1000.
    struct Art
    {
        std::filesystem::path root = std::filesystem::temp_directory_path() /
            ("kitty-mount-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::unique_ptr<nl::file> character, morph;

        Art()
        {
            std::filesystem::create_directories(root / "shared");
            NxWriter c;
            const std::string hog = "TamingMob/01902000.img/", seat = "TamingMob/01912000.img/1902000/";
            for (int frame = 0; frame < 3; ++frame) {
                const std::string f = std::to_string(frame);
                c.layer(hog + "stand1/" + f + "/0", BODY_ORIGIN, "tamingMobMid", &HOG_NAVEL);
                c.integer(hog + "stand1/" + f + "/delay", 16 * (frame + 1));
                c.layer(seat + "stand1/" + f + "/0", SADDLE_FRONT, "saddleFront", &HOG_NAVEL);
                c.layer(seat + "stand1/" + f + "/1", SADDLE_REAR, "saddleRear", &HOG_NAVEL);
            }
            c.layer(hog + "walk1/0/0", BODY_ORIGIN, "tamingMobMid", &HOG_NAVEL); // No delay: 100 ms.
            c.layer(hog + "ladder/0/0", LADDER_ORIGIN, "backTamingMobMid");
            c.integer(hog + "ladder/0/delay", 0); // Zero delay: 100 ms.
            c.integer(hog + "info/tamingMob", 1);
            c.layer("TamingMob/01932000.img/stand1/0/0", SHIP_FRONT, "tamingMobFront", &SHIP_NAVEL);
            c.layer("TamingMob/01932000.img/stand1/0/1", SHIP_REAR, "tamingMobRear", &SHIP_NAVEL);
            c.write(root / "shared" / "Character.meta");

            NxWriter m;
            const std::pair<const char*, int> actions[] = {{"stand", 110}, {"walk", 120}, {"sit", 130}, {"ladder", 140}};
            for (const auto& action : actions) {
                m.layer(std::string("1000.img/") + action.first + "/0", {38, 115}, "");
                m.integer(std::string("1000.img/") + action.first + "/0/delay", action.second);
            }
            m.layer("0001.img/stand/0", {20, 40}, "");
            m.integer("0001.img/stand/0/delay", 150);
            m.write(root / "shared" / "Morph.meta");

            character = std::make_unique<nl::file>((root / "shared" / "Character.meta").string());
            morph = std::make_unique<nl::file>((root / "shared" / "Morph.meta").string());
            nl::nx::character = character->root();
            nl::nx::morph = morph->root();
            texture_draws.clear();
            animation_draws.clear();
        }

        ~Art()
        {
            nl::nx::character = {};
            nl::nx::morph = {};
            character.reset();
            morph.reset();
            std::filesystem::remove_all(root);
        }
    };

    struct Fixture
    {
        Fixture()
        {
            commands.clear();
            used.clear();
            statuses.clear();
            rides.clear();
            next_sequence = 0;
            send_ok = true;
            auto& field = TypedField::get();
            field.active_ = true;
            field.mount_ = 0;
            field.feeding_ = false;
            field.riding_skill_ = RIDING;
        }
    };

    bool sent_dismount(const ClientEnvelope& cmd) { return cmd.which_body == kitty_game_v1_ClientEnvelope_dismount_tag; }

    bool sent_feed(const ClientEnvelope& cmd, int32_t slot, int32_t item_id)
    {
        return cmd.which_body == kitty_game_v1_ClientEnvelope_feed_mount_tag && cmd.body.feed_mount.slot == slot &&
               cmd.body.feed_mount.item_id == item_id;
    }

    kitty_game_v1_FieldActor actor(int32_t cid)
    {
        kitty_game_v1_FieldActor a{};
        a.has_character = true;
        a.character.character_id = cid;
        return a;
    }

    kitty_game_v1_FieldActor riding(int32_t cid, int32_t mount, int32_t saddle, int32_t morph)
    {
        auto a = actor(cid);
        a.has_mount = true;
        a.mount = {mount, saddle, morph};
        return a;
    }

    std::vector<bool> fronts(const Mount& m, Stance::Id stance, size_t frame)
    {
        std::vector<bool> result;
        for (const auto& layer : m.actions.at(stance)[frame].layers) result.push_back(layer.front);
        return result;
    }

    const std::pair<Text::Color, std::string> DISMOUNT_REFUSAL{Text::RED, mounts::DISMOUNT_REFUSED};
    const std::pair<Text::Color, std::string> FEED_REFUSAL{Text::RED, mounts::FEED_REFUSED};
}

TEST_CASE("Using the owner's riding skill sends Dismount; other skills and no ride fall through to the skill")
{
    Fixture fixture;
    auto& field = TypedField::get();
    for (int32_t skill : {0, 1001, 2001002, 5221006, -RIDING})
        CHECK_FALSE(mounts::dismount(skill));
    CHECK(commands.empty());

    CHECK(mounts::dismount(RIDING));
    REQUIRE(commands.size() == 1);
    CHECK(sent_dismount(commands[0]));
    CHECK(field.mount_ == 1);
    CHECK_FALSE(field.feeding_);

    field.mount_result(1, true);
    field.riding_skill_ = 0; // Not riding: the skill is cast as usual.
    CHECK_FALSE(mounts::dismount(RIDING));
    CHECK_FALSE(mounts::dismount(0));
    CHECK(commands.size() == 1);
    CHECK(statuses.empty());
}

TEST_CASE("Mount food from the Use path sends FeedMount; other Use items stay Use")
{
    Fixture fixture;
    inventory_commands::use(4, mounts::FOOD);
    inventory_commands::use(5, 2000000);
    inventory_commands::use(6, mounts::FOOD + 1);
    REQUIRE(commands.size() == 1);
    CHECK(sent_feed(commands[0], 4, mounts::FOOD));
    CHECK(TypedField::get().feeding_);
    const std::vector<std::pair<int16_t, int32_t>> expected{{5, 2000000}, {6, mounts::FOOD + 1}};
    CHECK(used == expected);
}

TEST_CASE("FeedMount needs a positive slot and mount food")
{
    Fixture fixture;
    auto& field = TypedField::get();
    for (int16_t slot : {0, -1, -32768})
        field.feed_mount(slot, mounts::FOOD);
    for (int32_t item : {0, -mounts::FOOD, 2000000, mounts::FOOD - 1, mounts::FOOD + 1})
        field.feed_mount(4, item);
    CHECK(commands.empty());
    CHECK(field.mount_ == 0);
    field.feed_mount(32767, mounts::FOOD);
    REQUIRE(commands.size() == 1);
    CHECK(sent_feed(commands[0], 32767, mounts::FOOD));
}

TEST_CASE("An inactive field consumes the riding skill but sends no mount command")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.active_ = false;
    CHECK(mounts::dismount(RIDING));
    field.feed_mount(4, mounts::FOOD);
    CHECK(commands.empty());
    CHECK(field.mount_ == 0);
}

TEST_CASE("One mount command is pending at a time and its answer allows the next")
{
    Fixture fixture;
    auto& field = TypedField::get();
    CHECK(mounts::dismount(RIDING));
    CHECK(mounts::dismount(RIDING));
    field.feed_mount(4, mounts::FOOD);
    CHECK(commands.size() == 1);

    field.mount_result(2, false); // Another request's answer leaves this one pending.
    field.mount_result(0, false);
    CHECK(field.mount_ == 1);
    CHECK(statuses.empty());

    field.mount_result(1, true);
    field.feed_mount(4, mounts::FOOD);
    REQUIRE(commands.size() == 2);
    CHECK(sent_feed(commands[1], 4, mounts::FOOD));
    field.mount_result(1, false); // A repeated answer is ignored.
    CHECK(field.mount_ == 2);
    CHECK(statuses.empty());
}

TEST_CASE("An unsent mount command stays retryable")
{
    Fixture fixture;
    send_ok = false;
    CHECK(mounts::dismount(RIDING));
    CHECK(TypedField::get().mount_ == 0);
    send_ok = true;
    CHECK(mounts::dismount(RIDING));
    CHECK(commands.size() == 2);
    CHECK(TypedField::get().mount_ == 1);
}

TEST_CASE("Refusals show the command's red status line and allow the next command")
{
    Fixture fixture;
    auto& field = TypedField::get();
    mounts::dismount(RIDING);
    field.mount_result(1, false);
    REQUIRE(statuses.size() == 1);
    CHECK(statuses[0] == DISMOUNT_REFUSAL);
    CHECK(field.mount_ == 0);

    field.feed_mount(4, mounts::FOOD);
    field.mount_result(2, false);
    REQUIRE(statuses.size() == 2);
    CHECK(statuses[1] == FEED_REFUSAL);

    mounts::dismount(RIDING); // The refusal does not block the next attempt.
    CHECK_FALSE(field.feeding_);
    field.mount_result(3, true);
    CHECK(statuses.size() == 2);
}

TEST_CASE("A field actor's mount is its ActorMount, and an absent one shows nothing")
{
    CHECK(mounts::look_of(actor(OTHER)) == MountLook{});
    CHECK(mounts::look_of(riding(OTHER, HOG, SADDLE, 0)) == MountLook{HOG, SADDLE, 0});
    CHECK(mounts::look_of(riding(OTHER, SHIP, 0, 0)) == MountLook{SHIP, 0, 0});
    CHECK(mounts::look_of(riding(OTHER, 0, 0, 1000)) == MountLook{0, 0, 1000});
    auto stale = riding(OTHER, HOG, SADDLE, 1000);
    stale.has_mount = false; // Presence, not the stale fields, decides.
    CHECK(mounts::look_of(stale) == MountLook{});
}

TEST_CASE("Actor mounts show, change and clear on that character, and a departed one is skipped")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.mount(OTHER, {HOG, SADDLE, 0});
    field.mount(OWNER, {0, 0, 1000});
    field.mount(OTHER, {SHIP, 0, 0});
    field.mount(OWNER, {});
    field.mount(GONE, {HOG, SADDLE, 0});
    const std::vector<std::pair<int32_t, MountLook>> expected{
        {OTHER, {HOG, SADDLE, 0}}, {OWNER, {0, 0, 1000}}, {OTHER, {SHIP, 0, 0}}, {OWNER, {}}};
    CHECK(rides == expected);
    CHECK(commands.empty());
}

TEST_CASE("Mount layers above characterStart cover the rider and the rest are drawn behind it")
{
    for (const char* z : {"tamingMobFront", "tamingMobMid", "saddleFront", "saddleMid", "mobEquipFront", "mobEquipMid",
             "mobEquipUnderSaddle", "backSaddleFront"})
        CHECK(Mount::covers_rider(z));
    for (const char* z : {"tamingMobRear", "saddleRear", "backTamingMobMid", "backTamingMobFront", "backSaddle",
             "backMobEquipUnderSaddle", "mobEquipRear", "characterEnd", "", "body"})
        CHECK_FALSE(Mount::covers_rider(z));
}

TEST_CASE("Riders sit on the mount unless they climb")
{
    for (const auto stance : {Stance::STAND1, Stance::WALK1, Stance::JUMP, Stance::PRONE, Stance::FLY, Stance::ALERT,
             Stance::SIT, Stance::DEAD})
        CHECK(Mount::rider(stance) == Stance::SIT);
    CHECK(Mount::rider(Stance::LADDER) == Stance::LADDER);
    CHECK(Mount::rider(Stance::ROPE) == Stance::ROPE);
}

TEST_CASE("The rider's navel moves onto the mount's navel, mirrored when flipped")
{
    CHECK(Mount::offset(HOG_NAVEL, {-2, -17}, false) == Point<int16_t>(5, -34));
    CHECK(Mount::offset(HOG_NAVEL, {-2, -17}, true) == Point<int16_t>(-5, -34));
    CHECK(Mount::offset({}, {}, true) == Point<int16_t>());
    CHECK(Mount::offset({-4, 0}, {0, 10}, false) == Point<int16_t>(-4, -10));
}

TEST_CASE("A hog loads its stances with the saddle's layers, navels and delays")
{
    Art art;
    Mount hog(HOG, SADDLE);
    REQUIRE(hog);
    CHECK(hog.get_mount_id() == HOG);
    CHECK(hog.get_saddle_id() == SADDLE);
    CHECK(hog.actions.size() == 3);
    REQUIRE(hog.actions.count(Stance::STAND1));
    REQUIRE(hog.actions.at(Stance::STAND1).size() == 3);
    CHECK(hog.actions.count(Stance::WALK1));
    CHECK(hog.actions.count(Stance::LADDER));
    CHECK_FALSE(hog.actions.count(Stance::JUMP));
    for (size_t frame = 0; frame < 3; ++frame) {
        const auto& f = hog.actions.at(Stance::STAND1)[frame];
        CHECK(static_cast<int>(f.delay) == 16 * static_cast<int>(frame + 1));
        CHECK(f.has_navel);
        CHECK(f.navel == HOG_NAVEL);
        CHECK(fronts(hog, Stance::STAND1, frame) == std::vector<bool>{true, true, false});
    }
    CHECK(hog.actions.at(Stance::WALK1)[0].delay == 100);
    CHECK(hog.actions.at(Stance::LADDER)[0].delay == 100);
    CHECK_FALSE(hog.actions.at(Stance::LADDER)[0].has_navel);
    CHECK(fronts(hog, Stance::LADDER, 0) == std::vector<bool>{false}); // No saddle art on the ladder.
}

TEST_CASE("Stances without art play stand1, a new stance restarts and the same one keeps its frame")
{
    Art art;
    Mount hog(HOG, SADDLE);
    hog.update();
    hog.update();
    CHECK(hog.frame == 1);
    for (const auto stance : {Stance::JUMP, Stance::SIT, Stance::DEAD, Stance::STAND1})
        hog.set_stance(stance);
    CHECK(hog.stance == Stance::STAND1);
    CHECK(hog.frame == 1);
    hog.set_stance(Stance::LADDER);
    CHECK(hog.stance == Stance::LADDER);
    CHECK(hog.frame == 0);
    CHECK(hog.seat({-2, -17}, false) == Point<int16_t>()); // The ladder frame has no navel.
    hog.set_stance(Stance::FLY);
    CHECK(hog.stance == Stance::STAND1);
    CHECK(hog.frame == 0);
}

TEST_CASE("Frames advance by their own delays and wrap")
{
    Art art;
    Mount hog(HOG, SADDLE);
    std::vector<size_t> frames;
    for (int tick = 0; tick < 12; ++tick) {
        hog.update();
        frames.push_back(hog.frame);
    }
    // Delays 16, 32 and 48 ms at 8 ms per update.
    CHECK(frames == std::vector<size_t>{0, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 0});
}

TEST_CASE("The mount draws behind and over the rider at its feet, mirrored when flipped")
{
    Art art;
    Mount hog(HOG, SADDLE);
    const Point<int16_t> feet{100, 200};
    hog.draw(false, feet, false);
    using Draw = std::tuple<Point<int16_t>, Point<int16_t>, bool>;
    CHECK(texture_draws == std::vector<Draw>{{SADDLE_REAR, feet, false}});
    texture_draws.clear();
    hog.draw(true, feet, true);
    CHECK(texture_draws == std::vector<Draw>{{BODY_ORIGIN, feet, true}, {SADDLE_FRONT, feet, true}});
    CHECK(hog.seat({-2, -17}, true) == Point<int16_t>(-5, -34));
}

TEST_CASE("A saddle-less mount draws only its own layers")
{
    Art art;
    Mount ship(SHIP, 0);
    REQUIRE(ship);
    CHECK(ship.actions.size() == 1);
    CHECK(fronts(ship, Stance::STAND1, 0) == std::vector<bool>{true, false});
    CHECK(ship.actions.at(Stance::STAND1)[0].navel == SHIP_NAVEL);
    Mount wrong_saddle(SHIP, SADDLE); // The saddle has no layers for this mount.
    CHECK(fronts(wrong_saddle, Stance::STAND1, 0) == std::vector<bool>{true, false});
}

TEST_CASE("A mount without art draws nothing and leaves the rider in place")
{
    Art art;
    for (const auto& ride : {std::pair<int32_t, int32_t>{1902001, SADDLE}, {0, 0}, {-HOG, 0}}) {
        Mount none(ride.first, ride.second);
        CHECK_FALSE(none);
        none.set_stance(Stance::WALK1);
        none.update();
        CHECK(none.seat({-2, -17}, false) == Point<int16_t>());
        none.draw(false, {1, 1}, false);
        none.draw(true, {1, 1}, false);
    }
    CHECK(texture_draws.empty());
    Mount unloaded;
    CHECK_FALSE(unloaded);
    CHECK(unloaded.get_mount_id() == 0);
}

TEST_CASE("Morph images pad the ID to four digits and actions drop the stance's 1")
{
    CHECK(Morph::image(1) == "0001.img");
    CHECK(Morph::image(49) == "0049.img");
    CHECK(Morph::image(1000) == "1000.img");
    CHECK(Morph::image(1103) == "1103.img");
    CHECK(Morph::image(12345) == "12345.img");
    CHECK(Morph::action(Stance::STAND1) == "stand");
    CHECK(Morph::action(Stance::WALK1) == "walk");
    for (const auto stance : {Stance::JUMP, Stance::ALERT, Stance::PRONE, Stance::FLY, Stance::LADDER, Stance::ROPE,
             Stance::SIT})
        CHECK(Morph::action(stance) == Stance::names[stance]);
}

TEST_CASE("A morph plays the character's stance, falling back to stand")
{
    Art art;
    Morph morph(1000);
    REQUIRE(morph);
    CHECK(morph.get_id() == 1000);
    CHECK(morph.actions.size() == 4);
    const std::pair<Stance::Id, uint16_t> plays[] = {{Stance::STAND1, 110}, {Stance::WALK1, 120}, {Stance::SIT, 130},
        {Stance::LADDER, 140}, {Stance::JUMP, 110}, {Stance::ROPE, 110}, {Stance::DEAD, 110}};
    for (const auto& play : plays) {
        morph.set_stance(play.first);
        morph.draw({}, 1.0f);
    }
    CHECK(animation_draws == std::vector<uint16_t>{110, 120, 130, 140, 110, 110, 110});

    Morph item(1);
    REQUIRE(item);
    CHECK(item.actions.size() == 1);
}

TEST_CASE("A morph without art draws nothing")
{
    Art art;
    for (const int32_t id : {1001, 0, -1000}) {
        Morph none(id);
        CHECK_FALSE(none);
        none.set_stance(Stance::WALK1);
        none.update();
        none.draw({}, 1.0f);
    }
    CHECK(animation_draws.empty());
    CHECK_FALSE(Morph());
}
