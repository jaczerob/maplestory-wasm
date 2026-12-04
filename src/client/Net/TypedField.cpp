#include "TypedField.h"
#include "TypedLogin.h"
#include "InventoryWire.h"
#include "PlayerCombat.h"
#include "Mounts.h"
#include "HeldSkills.h"
#include "Seating.h"
#include "SocialState.h"
#include "Trade.h"
#include "MiniRoom.h"
#include "PlayerShop.h"
#include "Mailbox.h"
#include "Pets.h"
#include "ActorStatePresenters.h"
#include "CombatStatus.h"
#include "FieldPresentation.h"
#include "FieldActions.h"

#include "../Audio/Audio.h"
#include "../Gameplay/CashShop.h"
#include "../Gameplay/Stage.h"
#include "../Graphics/GraphicsGL.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIItemInventory.h"
#include "../IO/UITypes/UIMailbox.h"
#include "../IO/UITypes/UIMerchantCollection.h"
#include "../IO/UITypes/UIPlayerShop.h"
#include "../IO/UITypes/UIShop.h"
#include "../IO/UITypes/UIStorage.h"
#include "FieldPresenters.h"
#include "Messaging.h"
#include "AccountSettings.h"
#include "../IO/UITypes/UIStatusBar.h"
#include "../IO/UITypes/UIQuestTracker.h"
#include "../Util/Misc.h"
#include "../IO/UITypes/UIBuffList.h"
#include "../IO/UITypes/UISkillBook.h"
#include "../IO/UITypes/UINpcTalk.h"
#include "DialogueStyle.h"
#include "../IO/Window.h"
#include "../Timer.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdio>
#include <limits>

namespace jrc::game {
namespace {
using Pose = kitty_game_v1_MotionPose;

Point<int16_t> point(const kitty_game_v1_MotionPosition& position)
{
    return {static_cast<int16_t>(position.x), static_cast<int16_t>(position.y)};
}

// Character states are even; the stance byte adds one when facing right.
uint8_t char_state(int pose)
{
    switch (pose) {
    case kitty_game_v1_MotionPose_MOTION_POSE_WALK: return Char::WALK;
    case kitty_game_v1_MotionPose_MOTION_POSE_FALL: return Char::FALL;
    case kitty_game_v1_MotionPose_MOTION_POSE_PRONE: return Char::PRONE;
    case kitty_game_v1_MotionPose_MOTION_POSE_SIT: return Char::SIT;
    case kitty_game_v1_MotionPose_MOTION_POSE_SWIM: return Char::SWIM;
    case kitty_game_v1_MotionPose_MOTION_POSE_LADDER: return Char::LADDER;
    case kitty_game_v1_MotionPose_MOTION_POSE_ROPE: return Char::ROPE;
    case kitty_game_v1_MotionPose_MOTION_POSE_DEAD: return Char::DIED;
    case kitty_game_v1_ActorPose_ACTOR_POSE_ALERT: return Char::ALERT;
    default: return Char::STAND;
    }
}

// Character names are 1-13 bytes without control characters.
bool valid_name(const std::string& name)
{
    return !name.empty() && name.size() <= 13 &&
           std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; });
}

Pose motion_pose(uint8_t state)
{
    switch (state) {
    case Char::WALK: return kitty_game_v1_MotionPose_MOTION_POSE_WALK;
    case Char::FALL: return kitty_game_v1_MotionPose_MOTION_POSE_FALL;
    case Char::PRONE: return kitty_game_v1_MotionPose_MOTION_POSE_PRONE;
    case Char::SIT: return kitty_game_v1_MotionPose_MOTION_POSE_SIT;
    case Char::SWIM: return kitty_game_v1_MotionPose_MOTION_POSE_SWIM;
    case Char::LADDER: return kitty_game_v1_MotionPose_MOTION_POSE_LADDER;
    case Char::ROPE: return kitty_game_v1_MotionPose_MOTION_POSE_ROPE;
    case Char::DIED: return kitty_game_v1_MotionPose_MOTION_POSE_DEAD;
    default: return kitty_game_v1_MotionPose_MOTION_POSE_STAND;
    }
}

std::vector<Movement> movements(const kitty_game_v1_MotionSample* samples, pb_size_t count)
{
    std::vector<Movement> result;
    for (pb_size_t i = 0; i < count; ++i) {
        const auto& s = samples[i];
        const auto at = point(s.state.position), from = point(s.previous_position);
        result.emplace_back(at.x(), at.y(), from.x(), from.y(),
                            Movement::stance_byte(char_state(s.state.pose), s.state.facing_right),
                            static_cast<int16_t>(s.duration_ms));
    }
    return result;
}

InventoryType::Id inventory_type(kitty_game_v1_InventoryKind kind)
{
    switch (kind) {
    case kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPPED: return InventoryType::EQUIPPED;
    case kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPMENT: return InventoryType::EQUIP;
    case kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE: return InventoryType::USE;
    case kitty_game_v1_InventoryKind_INVENTORY_KIND_SETUP: return InventoryType::SETUP;
    case kitty_game_v1_InventoryKind_INVENTORY_KIND_ETC: return InventoryType::ETC;
    case kitty_game_v1_InventoryKind_INVENTORY_KIND_CASH: return InventoryType::CASH;
    default: return InventoryType::NONE;
    }
}

// Equipped slots are negative on the wire and positive in the client inventory.
int16_t inventory_slot(const kitty_game_v1_InventoryEntry& entry)
{
    return static_cast<int16_t>(entry.inventory_kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPPED ? -entry.slot : entry.slot);
}

Keyboard::Quickslots quickslot_keys(const kitty_game_v1_Quickslots& quickslots)
{
    Keyboard::Quickslots keys;
    for (pb_size_t i = 0; i < quickslots.keys_count; ++i) keys.push_back(static_cast<uint8_t>(quickslots.keys[i]));
    return keys;
}

// Mirrors the v83 GAME_SETTINGS and EXTENDED_QUICKSLOTS load results; macros have no client UI, as in v83.
void settings_loaded(const kitty_game_v1_Settings& settings)
{
    if (settings.which_value == kitty_game_v1_Settings_game_options_tag) {
        const auto& o = settings.value.game_options;
        GameSettings loaded;
        loaded.percent = {static_cast<uint8_t>(o.bgm_volume_percent), static_cast<uint8_t>(o.sfx_volume_percent),
                          static_cast<uint8_t>(o.hp_warning_percent), static_cast<uint8_t>(o.mp_warning_percent)};
        loaded.bgm_muted = o.bgm_muted;
        loaded.sfx_muted = o.sfx_muted;
        game_settings_loaded(loaded);
    } else if (settings.which_value == kitty_game_v1_Settings_quickslots_tag) {
        quickslots_loaded(quickslot_keys(settings.value.quickslots));
    }
}

void settings_failed(kitty_game_v1_SettingsGroup group)
{
    if (group == kitty_game_v1_SettingsGroup_SETTINGS_GROUP_GAME_OPTIONS) game_settings_failed();
    else if (group == kitty_game_v1_SettingsGroup_SETTINGS_GROUP_QUICKSLOTS) quickslots_failed();
}

// Marks the views the v83 ModifyInventory handler refreshes for one changed slot.
void slot_changed(InventoryType::Id type, int16_t slot)
{
    if (auto shop = UI::get().get_element<UIShop>()) shop->modify(type);
    auto items = UI::get().get_element<UIItemInventory>();
    if (!items) return;
    if (type == InventoryType::EQUIPPED) items->get_equips().modify(slot, Inventory::ADD, 0);
    else items->modify(type, slot, Inventory::ADD, 0);
}

void add_item(Inventory& inventory, const kitty_game_v1_InventoryEntry& entry)
{
    const auto type = inventory_type(entry.inventory_kind);
    const auto slot = inventory_slot(entry);
    if (type == InventoryType::NONE || slot <= 0) return;
    const std::string owner = entry.owner_label ? entry.owner_label : "";
    if (entry.has_equipment) {
        const auto& e = entry.equipment;
        EnumMap<Equipstat::Id, uint16_t> stats;
        stats[Equipstat::STR] = e.strength; stats[Equipstat::DEX] = e.dexterity;
        stats[Equipstat::INT] = e.intelligence; stats[Equipstat::LUK] = e.luck;
        stats[Equipstat::HP] = e.hp; stats[Equipstat::MP] = e.mp;
        stats[Equipstat::WATK] = e.weapon_attack; stats[Equipstat::MAGIC] = e.magic_attack;
        stats[Equipstat::WDEF] = e.weapon_defense; stats[Equipstat::MDEF] = e.magic_defense;
        stats[Equipstat::ACC] = e.accuracy; stats[Equipstat::AVOID] = e.avoid;
        stats[Equipstat::HANDS] = e.hands; stats[Equipstat::SPEED] = e.speed; stats[Equipstat::JUMP] = e.jump;
        inventory.add_equip(type, slot, entry.item_id, entry.cash, entry.expiration, e.upgrade_slots, e.level,
                            stats, owner, entry.flags, e.item_level, e.item_exp, e.vicious);
    } else if (entry.pet_id) {
        inventory.add_pet(type, slot, entry.cash, pets::stats(entry));
    } else {
        inventory.add_item(type, slot, entry.item_id, entry.cash, entry.expiration, entry.quantity, owner, entry.flags);
    }
    if (entry.cash && entry.instance_id && *entry.instance_id)
        inventory.set_cash_identity(type, slot, TypedField::get().cash_id(entry.instance_id), entry.expiration);
}

kitty_game_v1_CashCurrency cash_currency(int32_t selector)
{
    switch (selector) {
    case 1: return kitty_game_v1_CashCurrency_CASH_CURRENCY_NX_CREDIT;
    case 2: return kitty_game_v1_CashCurrency_CASH_CURRENCY_MAPLE_POINT;
    case 4: return kitty_game_v1_CashCurrency_CASH_CURRENCY_NX_PREPAID;
    default: return kitty_game_v1_CashCurrency_CASH_CURRENCY_UNSPECIFIED;
    }
}

// The v83 Cash Shop error code whose text presents a refusal; zero shows the generic failure.
uint8_t cash_error_code(kitty_game_v1_CashShopRejection reason)
{
    switch (reason) {
    case kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_NOT_ENOUGH_CASH: return 0xA5;
    case kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_NO_SPACE: return 0xAB;
    case kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_OFFER_UNAVAILABLE: return 0xBF;
    case kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_RECIPIENT_UNAVAILABLE: return 0xA9;
    case kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_COUPON_UNAVAILABLE: return 0xB0;
    default: return 0;
    }
}

// The v83 progress string concatenates the per-target values.
std::string quest_progress(const kitty_game_v1_QuestState& quest)
{
    std::string data;
    for (pb_size_t i = 0; i < quest.progress_count; ++i)
        if (quest.progress[i].value) data += quest.progress[i].value;
    return data;
}

// The v83 log stores completion as a Windows FILETIME.
int64_t quest_completed(const kitty_game_v1_QuestState& quest)
{
    constexpr int64_t epoch = 116444736000000000LL;
    return quest.time_unix_seconds > 0 ? epoch + int64_t{quest.time_unix_seconds} * 10000000LL : -2;
}

void add_quest(Questlog& quests, const kitty_game_v1_QuestState& quest)
{
    if (quest.status == 1) quests.add_started(static_cast<int16_t>(quest.quest_id), quest_progress(quest));
    else if (quest.status == 2) quests.add_completed(static_cast<int16_t>(quest.quest_id), quest_completed(quest));
}

// Presents one patched quest record like the v83 SHOW_STATUS_INFO quest update.
void quest_changed(const kitty_game_v1_QuestChange& change)
{
    if (change.which_change != kitty_game_v1_QuestChange_upsert_tag) {
        quest_record_changed(static_cast<int16_t>(change.change.removed_quest_id), 0, {}, 0);
        return;
    }
    const auto& quest = change.change.upsert;
    quest_record_changed(static_cast<int16_t>(quest.quest_id), static_cast<int8_t>(quest.status), quest_progress(quest), quest_completed(quest));
}

void spawn_actor(const kitty_game_v1_FieldActor& actor)
{
    const auto entry = character_entry(actor.character);
    const auto stance = Movement::stance_byte(char_state(actor.pose), actor.facing_right);
    Stage::get().get_chars().spawn({entry.cid, entry.look, static_cast<uint8_t>(actor.character.level),
                                    static_cast<int16_t>(actor.character.job_id), entry.stats.name,
                                    static_cast<int8_t>(stance), point(actor.position), seating::chair_of(actor),
                                    mounts::look_of(actor)});
}

void spawn_npc(const kitty_game_v1_FieldNpc& npc)
{
    Stage::get().get_npcs().spawn({npc.object_id, npc.template_id, point(npc.position), npc.facing_left,
                                   static_cast<uint16_t>(npc.has_foothold_id ? npc.foothold_id : 0)});
}

// Mob stance bytes are pose * 2, plus one when facing left.
void spawn_mob(const kitty_game_v1_FieldMob& mob)
{
    const auto stance = static_cast<int8_t>(mob.pose * 2 + (mob.facing_right ? 0 : 1));
    Stage::get().get_mobs().spawn({mob.object_id, mob.template_id, 0, stance,
                                   static_cast<uint16_t>(mob.has_foothold_id ? mob.foothold_id : 0), false,
                                   static_cast<int8_t>(mob.team), point(mob.position),
                                   combat_status::mob_buffs(mob), mob.summon_effect});
}

Buffstat::Id buff_stat(kitty_game_v1_BuffStat stat)
{
    switch (stat) {
    case kitty_game_v1_BuffStat_BUFF_STAT_RECOVERY: return Buffstat::RECOVERY;
    case kitty_game_v1_BuffStat_BUFF_STAT_WEAPON_ATTACK: return Buffstat::WATK;
    case kitty_game_v1_BuffStat_BUFF_STAT_WEAPON_DEFENSE: return Buffstat::WDEF;
    case kitty_game_v1_BuffStat_BUFF_STAT_MAGIC_ATTACK: return Buffstat::MATK;
    case kitty_game_v1_BuffStat_BUFF_STAT_MAGIC_DEFENSE: return Buffstat::MDEF;
    case kitty_game_v1_BuffStat_BUFF_STAT_ACCURACY: return Buffstat::ACC;
    case kitty_game_v1_BuffStat_BUFF_STAT_AVOID: return Buffstat::AVOID;
    case kitty_game_v1_BuffStat_BUFF_STAT_SPEED: return Buffstat::SPEED;
    case kitty_game_v1_BuffStat_BUFF_STAT_JUMP: return Buffstat::JUMP;
    case kitty_game_v1_BuffStat_BUFF_STAT_MONSTER_RIDING: return Buffstat::MONSTER_RIDING;
    case kitty_game_v1_BuffStat_BUFF_STAT_PUPPET: return Buffstat::PUPPET;
    case kitty_game_v1_BuffStat_BUFF_STAT_SUMMON: return Buffstat::SUMMON;
    case kitty_game_v1_BuffStat_BUFF_STAT_MORPH: return Buffstat::MORPH;
    case kitty_game_v1_BuffStat_BUFF_STAT_COMBO: return Buffstat::COMBO;
    case kitty_game_v1_BuffStat_BUFF_STAT_ENERGY_CHARGE: return Buffstat::ENERGY_CHARGE;
    case kitty_game_v1_BuffStat_BUFF_STAT_PICKPOCKET: return Buffstat::PICKPOCKET;
    default: return Buffstat::NONE;
    }
}

void spawn_drop(const kitty_game_v1_FieldDrop& drop, int32_t owner)
{
    pets::track_drop(drop);
    const bool meso = drop.meso > 0;
    // Mode 2 shows an existing drop at rest; mode 1 animates a fresh drop from its source.
    const int8_t mode = drop.age_ms ? 2 : 1;
    Stage::get().get_drops().spawn({drop.object_id, meso ? drop.meso : drop.item_id, meso, owner,
                                    point(drop.source_position), point(drop.position), 0, mode, false});
}

// Like RemoveLootHandler: mode 2 flies a looted drop to its looter, mode 0 fades it out.
void remove_drop(const kitty_game_v1_FieldObjectRemoved& removed)
{
    auto& stage = Stage::get();
    Optional<PhysicsObject> looter;
    if (removed.looter_actor_id) {
        if (auto character = stage.get_character(removed.looter_actor_id)) looter = character->get_phobj();
        Sound(Sound::PICKUP).play();
    }
    stage.get_drops().remove(removed.object_id, removed.looter_actor_id ? 2 : 0, looter.get());
    pets::forget_drop(removed.object_id);
}
}

TypedField& TypedField::get()
{
    static TypedField field;
    return field;
}

void TypedField::clear()
{
    const auto generation = generation_ + 1; // Fence any pending field fade.
    *this = TypedField{};
    generation_ = generation;
    pets::summoned() = {};
    Stage::get().get_guide().clear(); // The guide follows one session.
    SocialState::get().clear();
}

uint64_t TypedField::send(ClientEnvelope& cmd)
{
    cmd.field_epoch = transfer_.epoch();
    return session_ ? session_->send(cmd) : 0;
}

bool TypedField::receive(Received event, DirectSession& session, uint8_t channel)
{
    session_ = &session;
    channel_ = channel;
    const auto epoch = event->field_epoch;
    switch (event->which_body) {
    case kitty_game_v1_ServerEnvelope_snapshot_begin_tag:
        active_ = false;
        portal_ = melee_ = attack_ = revive_ = visit_ = mount_ = special_ = teleport_ = 0;
        hold_ = {};
        dialogue_.reset();
        controlled_.clear();
        mob_reports_.clear();
        mob_batches_.clear();
        inventory_.clear();
        quests_.clear();
        reactor_hits_.clear();
        cash_.clear();
        shop_.clear();
        if (auto shop = UI::get().get_element<UIPlayerShop>(); shop && shop->is_active()) shop->hide(); // No room survives.
        mail_.clear();
        market_.clear();
        if (auto mail = UI::get().get_element<UIMailbox>()) mail->cancel();
        if (auto fredrick = UI::get().get_element<UIMerchantCollection>(); fredrick && fredrick->is_active()) fredrick->hide();
        buffered_.clear();
        reports_.clear();
        samples_.clear();
        return transfer_.begin(epoch, event->body.snapshot_begin);
    case kitty_game_v1_ServerEnvelope_snapshot_part_tag:
        return transfer_.part(epoch, event->body.snapshot_part);
    case kitty_game_v1_ServerEnvelope_snapshot_end_tag:
        return transfer_.finish(epoch, event->body.snapshot_end) && ready(event->body.snapshot_end.snapshot_id);
    case kitty_game_v1_ServerEnvelope_field_activated_tag: {
        auto snapshot = transfer_.activate(epoch, event->body.field_activated);
        if (!snapshot) return false;
        activate(std::move(snapshot));
        return true;
    }
    default:
        if (epoch && epoch != transfer_.epoch()) return true; // Late event from a replaced field.
        if (loading_ || !buffered_.empty()) { // Preserve order behind events held during the fade.
            if (buffered_.size() >= max_buffered) return false;
            buffered_.push_back(std::move(event));
            return true;
        }
        return active_ && apply(*event);
    }
}

bool TypedField::ready(uint64_t snapshot_id)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_field_ready_tag;
    cmd.body.field_ready.snapshot_id = snapshot_id;
    return send(cmd) != 0;
}

void TypedField::activate(FieldSnapshot snapshot)
{
    loading_ = true;
    const auto generation = ++generation_;
    auto* staged = snapshot.release();
    GraphicsGL::get().lock();
    mini_game_drop();
    Stage::get().clear();
    Timer::get().start();
    Window::get().fadeout(0.025f, [this, generation, staged]() {
        FieldSnapshot owned(staged);
        if (generation != generation_) {
            GraphicsGL::get().unlock();
            return;
        }
        GraphicsGL::get().clear();
        populate(*owned);
        UI::get().enable();
        Timer::get().start();
        GraphicsGL::get().unlock();
    });
}

void TypedField::populate(const kitty_game_v1_FieldSnapshot& field)
{
    owner_ = field.owner_actor_id;
    gm_level_ = field.owner_gm_level;
    revision_.reset(field.field_revision);
    core_revision_ = field.owner_core.revision;
    drop_revision_ = field.owner_drops.revision;
    profile_revision_ = field.owner_profile.revision;
    stats_revision_ = field.owner_movement_stats.revision;
    motion_revision_ = field.owner_motion.movement_revision;
    next_report_ = 1;
    endpoint_ = point(field.owner_motion.state.position);
    last_state_ = field.owner_motion.state;

    for (pb_size_t i = 0; i < field.actors_count; ++i) {
        const auto& actor = field.actors[i];
        if (actor.character.character_id != owner_) continue;
        auto entry = character_entry(actor.character);
        const auto& core = field.owner_core;
        auto& stats = entry.stats.stats;
        stats[Maplestat::HP] = core.hp; stats[Maplestat::MAXHP] = core.max_hp;
        stats[Maplestat::MP] = core.mp; stats[Maplestat::MAXMP] = core.max_mp;
        stats[Maplestat::STR] = core.strength; stats[Maplestat::DEX] = core.dexterity;
        stats[Maplestat::INT] = core.intelligence; stats[Maplestat::LUK] = core.luck;
        stats[Maplestat::AP] = core.remaining_ap; stats[Maplestat::SP] = core.remaining_sp;
        stats[Maplestat::FAME] = core.fame;
        entry.stats.exp = core.experience;
        entry.stats.mapid = field.map.map_id;
        Stage::get().loadplayer(entry);
    }
    auto& player = Stage::get().get_player();
    auto& inventory = player.get_inventory();
    inventory.set_meso(field.owner_core.meso);
    const InventoryType::Id kinds[] = {InventoryType::EQUIP, InventoryType::USE, InventoryType::SETUP,
                                       InventoryType::ETC, InventoryType::CASH};
    for (pb_size_t i = 0; i < field.owner_core.inventory_capacities_count && i < 5; ++i)
        inventory.set_slotmax(kinds[i], static_cast<uint8_t>(field.owner_core.inventory_capacities[i]));
    for (pb_size_t i = 0; i < field.owner_profile.items_count; ++i) add_item(inventory, field.owner_profile.items[i]);
    for (pb_size_t i = 0; i < field.owner_profile.quests_count; ++i) add_quest(player.get_quests(), field.owner_profile.quests[i]);
    area_info(field.owner_area_info); // Absent clears the records.
    if (field.has_owner_controls) apply_controls(field.owner_controls);
    if (field.has_owner_social && !social_changed(field.owner_social)) failed_ = true;
    guild_invited(false);
    messenger_synced(false);
    family_synced(false);
    monster_book(field.owner_monster_book, false); // Absent (no book gateway) leaves it empty.
    skill_ids_.clear();
    cooldown_ids_.clear();
    buff_sources_.clear();
    buff_stats_.clear();
    skills_revision_ = 0;
    if (field.has_owner_skills && field.owner_skills.revision) {
        skills_revision_ = field.owner_skills.revision - 1;
        apply_skills(field.owner_skills);
    }
    player.refresh_equips();
    player.get_stats().set_channel(channel_);
    player.recalc_stats(true);

    Stage::get().load(field.map.map_id, endpoint_);
    pets_.clear();
    pets::forget_drops();
    field_skill_objects(field);
    for (pb_size_t i = 0; i < field.actors_count; ++i) {
        levels_[field.actors[i].character.character_id] = static_cast<uint16_t>(field.actors[i].character.level);
        if (field.actors[i].character.character_id != owner_) spawn_actor(field.actors[i]);
        apply_pets(field.actors[i]);
        seat(field.actors[i]);
        mount(field.actors[i].character.character_id, mounts::look_of(field.actors[i]));
        show_actor_state(field.actors[i]);
    }
    // Like SPAWN_SUMMON, only the owner's summons are tracked; the stage load has cleared the old ones.
    for (pb_size_t i = 0; i < field.summons_count; ++i)
        if (field.summons[i].owner_actor_id == owner_) player.add_summon(field.summons[i].object_id, field.summons[i].skill_id);
    for (pb_size_t i = 0; i < field.npcs_count; ++i) spawn_npc(field.npcs[i]);
    for (pb_size_t i = 0; i < field.mobs_count; ++i) {
        spawn_mob(field.mobs[i]);
        control(field.mobs[i]);
    }
    for (pb_size_t i = 0; i < field.reactors_count; ++i) {
        const auto& r = field.reactors[i];
        Stage::get().get_reactors().spawn({r.object_id, r.template_id, static_cast<int8_t>(r.state), point(r.position)});
    }
    for (pb_size_t i = 0; i < field.public_drops_count; ++i) spawn_drop(field.public_drops[i], 0);
    for (pb_size_t i = 0; i < field.owner_drops.drops_count; ++i) spawn_drop(field.owner_drops.drops[i], owner_);

    // First entry, or the return from the Cash Shop or market, presents like the v83 SET_FIELD.
    if (!entered_ || cash_shop_ || CashShop::get().trading) {
        entered_ = true;
        cash_shop_ = false;
        Sound(Sound::GAMESTART).play();
        CashShop::get().closed();
        UI::get().change_state(UI::GAME);
    }
    loading_ = false;
    active_ = true;
    reload_account_settings(); // v83 reloads on every SET_FIELD.
}

bool TypedField::update()
{
    while (active_ && !buffered_.empty()) {
        auto event = std::move(buffered_.front());
        buffered_.pop_front();
        if (!apply(*event)) {
            std::printf("Typed field rejected buffered body %u\n", static_cast<unsigned>(event->which_body));
            return false;
        }
    }
    return !failed_ && flush_mobs();
}

bool TypedField::apply(const ServerEnvelope& event)
{
    switch (event.which_body) {
    case kitty_game_v1_ServerEnvelope_field_delta_tag:
        return delta(event.body.field_delta);
    case kitty_game_v1_ServerEnvelope_actor_moved_tag: {
        const auto& moved = event.body.actor_moved;
        if (moved.actor_id != owner_)
            Stage::get().get_chars().send_movement(moved.actor_id, movements(moved.samples, moved.samples_count));
        return true;
    }
    case kitty_game_v1_ServerEnvelope_movement_accepted_tag:
        return reports_.erase(event.in_reply_to) == 1 && revision_.omit(event.body.movement_accepted.field_revision);
    case kitty_game_v1_ServerEnvelope_melee_attack_accepted_tag:
    case kitty_game_v1_ServerEnvelope_melee_attack_rejected_tag:
        if (event.in_reply_to != melee_) return false;
        std::printf("Typed melee %s\n", event.which_body == kitty_game_v1_ServerEnvelope_melee_attack_accepted_tag ? "accepted" : "rejected");
        melee_ = 0;
        return true;
    case kitty_game_v1_ServerEnvelope_attack_result_tag:
        if (event.in_reply_to != attack_) return false;
        attack_ = 0;
        return true;
    case kitty_game_v1_ServerEnvelope_held_skill_result_tag:
        held_result(event.in_reply_to, event.body.held_skill_result);
        return true;
    case kitty_game_v1_ServerEnvelope_revive_result_tag:
        if (event.in_reply_to != revive_) return false;
        revive_ = 0;
        if (!event.body.revive_result.accepted) revive_refused();
        return true;
    case kitty_game_v1_ServerEnvelope_attack_started_tag: {
        const auto& started = event.body.attack_started;
        const auto& action = started.action;
        // The owner predicted its own pose.
        if (action.actor_id != owner_ && action.action_name)
            Stage::get().get_combat().show_attack(action.actor_id, started.skill_id, static_cast<int8_t>(started.level),
                                                  static_cast<uint8_t>(action.attack_speed), action.action_name);
        return true;
    }
    case kitty_game_v1_ServerEnvelope_attack_flight_changed_tag:
        flight(event.body.attack_flight_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_mob_damaged_tag:
        std::printf("Typed mob %d damaged by %u lines\n", event.body.mob_damaged.object_id, static_cast<unsigned>(event.body.mob_damaged.lines_count));
        damaged(event.body.mob_damaged);
        return true;
    case kitty_game_v1_ServerEnvelope_mob_health_percent_tag: {
        const auto& hp = event.body.mob_health_percent;
        Stage::get().get_mobs().send_mobhp(hp.object_id, static_cast<int8_t>(hp.percent),
                                           Stage::get().get_player().get_stats().get_stat(Maplestat::LEVEL));
        return true;
    }
    case kitty_game_v1_ServerEnvelope_inventory_command_accepted_tag:
    case kitty_game_v1_ServerEnvelope_inventory_command_rejected_tag:
        inventory_result(event.in_reply_to, event.which_body == kitty_game_v1_ServerEnvelope_inventory_command_accepted_tag);
        return true;
    case kitty_game_v1_ServerEnvelope_quest_command_result_tag: {
        // Accepted records arrive as profile patches; refusals mirror the v83 EnableActions.
        const auto& result = event.body.quest_command_result;
        if (!quests_.erase(event.in_reply_to)) return true;
        if (!result.accepted) UI::get().enable();
        else if (result.has_next_quest_id) UIQuestTracker::open_journal(static_cast<int16_t>(result.next_quest_id));
        return true;
    }
    case kitty_game_v1_ServerEnvelope_shop_opened_tag:
        open_shop(event.body.shop_opened);
        return true;
    case kitty_game_v1_ServerEnvelope_shop_command_result_tag:
        return true; // The v83 client shows no shop transaction result.
    case kitty_game_v1_ServerEnvelope_storage_opened_tag:
        if (auto storage = UI::get().get_element<UIStorage>()) {
            const auto& opened = event.body.storage_opened;
            storage->open(opened.npc_template_id, static_cast<uint8_t>(opened.storage.slots), opened.storage.meso);
            show_storage(opened.storage);
        }
        UI::get().enable();
        return true;
    case kitty_game_v1_ServerEnvelope_storage_command_result_tag:
        storage_result(event.body.storage_command_result);
        return true;
    case kitty_game_v1_ServerEnvelope_cash_shop_command_result_tag:
        return cash_result(event.in_reply_to, event.body.cash_shop_command_result);
    case kitty_game_v1_ServerEnvelope_cash_wish_list_result_tag:
        return cash_wishlist_result(event.in_reply_to, event.body.cash_wish_list_result);
    case kitty_game_v1_ServerEnvelope_cash_balance_result_tag:
        return cash_balance_result(event.in_reply_to, event.body.cash_balance_result);
    case kitty_game_v1_ServerEnvelope_market_command_result_tag:
        market_result(event.in_reply_to, event.body.market_command_result);
        return true;
    case kitty_game_v1_ServerEnvelope_drop_picked_up_tag:
    case kitty_game_v1_ServerEnvelope_pickup_rejected_tag:
        // The removal delta animates the loot; profile and core deltas carry the gain.
        if (event.in_reply_to == pet_pickup_ && pet_pickup_) {
            pet_pickup_ = 0;
            return true;
        }
        if (event.in_reply_to != pickup_) return false;
        pickup_ = 0;
        return true;
    case kitty_game_v1_ServerEnvelope_pet_command_accepted_tag:
    case kitty_game_v1_ServerEnvelope_pet_command_rejected_tag:
        pet_result(event.in_reply_to, event.which_body == kitty_game_v1_ServerEnvelope_pet_command_accepted_tag);
        return true;
    case kitty_game_v1_ServerEnvelope_pet_acted_tag:
        pet_acted(event.body.pet_acted);
        return true;
    case kitty_game_v1_ServerEnvelope_reactor_command_accepted_tag:
    case kitty_game_v1_ServerEnvelope_reactor_command_rejected_tag:
        // v83 sends no reply; the reactor_updated delta animates an accepted hit.
        return reactor_hits_.erase(event.in_reply_to) == 1;
    case kitty_game_v1_ServerEnvelope_field_effect_shown_tag: {
        // Mirrors FieldEffectHandler (screen), v83 FIELD_EFFECT modes 4 and 6 (Sound/Field.img sound, music) and
        // ShowItemGainInChatHandler modes 18 and 23 (intro, info). OBJECT is not presented: no shipped script sends
        // it and MapTilesObjs has no object state API.
        const auto& effect = event.body.field_effect_shown;
        if (!effect.path) return true;
        switch (effect.kind) {
        case kitty_game_v1_FieldEffectKind_FIELD_EFFECT_KIND_INTRO: messaging::show_intro(effect.path); break;
        case kitty_game_v1_FieldEffectKind_FIELD_EFFECT_KIND_SCREEN:
        case kitty_game_v1_FieldEffectKind_FIELD_EFFECT_KIND_INFO: Stage::get().add_effect(effect.path); break;
        case kitty_game_v1_FieldEffectKind_FIELD_EFFECT_KIND_SOUND:
            Sound(nl::nx::sound["Field.img"].resolve(effect.path)).play();
            break;
        case kitty_game_v1_FieldEffectKind_FIELD_EFFECT_KIND_MUSIC:
            if (const auto path = bgm_path(effect.path); !path.empty()) Music(path).play();
            break;
        default: break;
        }
        return true;
    }
    case kitty_game_v1_ServerEnvelope_field_weather_changed_tag: {
        // v83 BLOW_WEATHER: the item's art falls across the screen and its message shows as a status toast.
        const auto& weather = event.body.field_weather_changed;
        Stage::get().set_weather(weather.active ? weather.item_id : 0);
        if (weather.active && weather.message && *weather.message) messaging::show_status(Text::WHITE, weather.message);
        return true;
    }
    case kitty_game_v1_ServerEnvelope_event_timer_changed_tag:
        // v83 CLOCK: the owner's event countdown; zero clears it.
        Stage::get().set_event_timer(event.body.event_timer_changed.remaining_seconds);
        return true;
    case kitty_game_v1_ServerEnvelope_key_bindings_changed_tag:
        apply_controls(event.body.key_bindings_changed.controls);
        return true;
    case kitty_game_v1_ServerEnvelope_settings_loaded_tag:
        if (settings_.erase(event.in_reply_to) && event.body.settings_loaded.has_settings) settings_loaded(event.body.settings_loaded.settings);
        return true;
    case kitty_game_v1_ServerEnvelope_settings_saved_tag: {
        // Option saves apply locally first, so only the quickslot acknowledgement matters, as in v83.
        const auto& saved = event.body.settings_saved;
        if (settings_.erase(event.in_reply_to) && saved.has_settings && saved.settings.which_value == kitty_game_v1_Settings_quickslots_tag)
            UI::get().get_keyboard().acknowledge_quickslots(quickslot_keys(saved.settings.value.quickslots));
        return true;
    }
    case kitty_game_v1_ServerEnvelope_settings_rejected_tag:
        if (settings_.erase(event.in_reply_to)) settings_failed(event.body.settings_rejected.group);
        return true;
    case kitty_game_v1_ServerEnvelope_owner_skills_changed_tag:
        return apply_skills(event.body.owner_skills_changed.skills);
    case kitty_game_v1_ServerEnvelope_skill_use_result_tag:
        teleport_result(event.in_reply_to);
        return true;
    case kitty_game_v1_ServerEnvelope_aran_combo_changed_tag:
        Stage::get().set_aran_combo(static_cast<int32_t>(event.body.aran_combo_changed.count));
        return true;
    case kitty_game_v1_ServerEnvelope_ability_point_result_tag:
    case kitty_game_v1_ServerEnvelope_skill_point_result_tag:
        if (event.in_reply_to != points_) return false;
        points_ = 0;
        UI::get().enable(); // v83 re-enables on the following stat or skill update.
        return true;
    case kitty_game_v1_ServerEnvelope_actor_effect_tag:
        effect(event.body.actor_effect);
        return true;
    case kitty_game_v1_ServerEnvelope_player_hit_tag:
        hit(event.body.player_hit);
        return true;
    case kitty_game_v1_ServerEnvelope_summon_changed_tag:
        summon(event.body.summon_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_player_area_changed_tag:
        area_changed(event.body.player_area_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_projectile_changed_tag:
        projectile_changed(event.body.projectile_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_mob_movement_batch_result_tag:
        return mob_results(event.in_reply_to, event.body.mob_movement_batch_result);
    case kitty_game_v1_ServerEnvelope_mob_skill_cast_tag:
        mob_skill_cast(event.body.mob_skill_cast);
        return true;
    case kitty_game_v1_ServerEnvelope_mob_healed_tag:
        mob_healed(event.body.mob_healed);
        return true;
    case kitty_game_v1_ServerEnvelope_guild_emblem_shown_tag:
        guild_emblem(event.body.guild_emblem_shown);
        return true;
    case kitty_game_v1_ServerEnvelope_area_info_changed_tag:
        area_info_changed(event.body.area_info_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_portal_rejected_tag:
        if (event.in_reply_to != portal_) return false;
        portal_ = 0;
        return true;
    case kitty_game_v1_ServerEnvelope_channel_change_rejected_tag:
        if (event.in_reply_to != channel_change_) return false;
        channel_rejected(event.body.channel_change_rejected.reason);
        return true;
    case kitty_game_v1_ServerEnvelope_character_info_result_tag:
        // Presentation only: a reply to a replaced request is ignored.
        if (event.in_reply_to && event.in_reply_to == info_) character_info(event.body.character_info_result);
        return true;
    case kitty_game_v1_ServerEnvelope_fame_result_tag:
        if (event.in_reply_to && event.in_reply_to == fame_) fame_result(event.body.fame_result);
        return true;
    case kitty_game_v1_ServerEnvelope_dialogue_opened_tag:
        if (!dialogue_.open(event.body.dialogue_opened.prompt)) return false;
        show();
        return true;
    case kitty_game_v1_ServerEnvelope_dialogue_changed_tag:
        if (!dialogue_.open(event.body.dialogue_changed.prompt)) return false;
        show();
        return true;
    case kitty_game_v1_ServerEnvelope_dialogue_closed_tag:
        if (dialogue_.close(event.body.dialogue_closed.dialogue_id)) UI::get().remove(UIElement::NPCTALK);
        UI::get().enable();
        return true;
    case kitty_game_v1_ServerEnvelope_dialogue_reply_rejected_tag: {
        // The server keeps the page open after a refused answer: show it again so it can be answered or ended.
        // A refused End Chat means the server no longer holds the conversation, so the page closes here.
        const auto rejection = dialogue_.rejected(event.in_reply_to);
        if (rejection == TypedDialogue::Rejection::Show) show();
        if (rejection == TypedDialogue::Rejection::Close) UI::get().remove(UIElement::NPCTALK);
        UI::get().enable();
        return true;
    }
    case kitty_game_v1_ServerEnvelope_npc_interaction_rejected_tag:
        UI::get().enable();
        return true;
    case kitty_game_v1_ServerEnvelope_chat_received_tag:
        chat(event.body.chat_received);
        return true;
    case kitty_game_v1_ServerEnvelope_chat_result_tag:
        chat_result(event.body.chat_result);
        return true;
    case kitty_game_v1_ServerEnvelope_find_character_result_tag:
        find_result(event.body.find_character_result);
        return true;
    case kitty_game_v1_ServerEnvelope_chat_command_result_tag:
        // Replies arrive as server-message notices; like the v83 @dispose EnableActions, unlock the UI.
        admin_result(event.in_reply_to, event.body.chat_command_result.outcome);
        UI::get().enable();
        return true;
    case kitty_game_v1_ServerEnvelope_report_result_tag:
        report_result(event.in_reply_to, event.body.report_result.outcome);
        return true;
    case kitty_game_v1_ServerEnvelope_expression_result_tag:
        return true;
    case kitty_game_v1_ServerEnvelope_actor_expression_tag: {
        const auto& e = event.body.actor_expression;
        if (e.actor_id != owner_)
            if (auto character = Stage::get().get_character(e.actor_id)) character->set_expression(e.expression);
        return true;
    }
    case kitty_game_v1_ServerEnvelope_gameplay_notice_tag:
        notice(event.body.gameplay_notice);
        return true;
    case kitty_game_v1_ServerEnvelope_script_hint_shown_tag:
        script_hint(event.body.script_hint_shown);
        return true;
    case kitty_game_v1_ServerEnvelope_title_earned_tag:
        // The paired status toast already shows the text; the chat log keeps the award.
        if (const char* text = event.body.title_earned.text)
            if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->send_chatline(text, UIChatbar::YELLOW);
        return true;
    case kitty_game_v1_ServerEnvelope_party_updated_tag:
        party(event.body.party_updated);
        return true;
    case kitty_game_v1_ServerEnvelope_party_notice_tag:
        party_notice(event.body.party_notice);
        return true;
    case kitty_game_v1_ServerEnvelope_party_command_result_tag:
        party_result(event.body.party_command_result.outcome);
        return true;
    case kitty_game_v1_ServerEnvelope_owner_social_changed_tag:
        if (!social_changed(event.body.owner_social_changed)) return false;
        guild_invited(true);
        messenger_synced(true);
        family_synced(true);
        return true;
    case kitty_game_v1_ServerEnvelope_trade_command_result_tag:
        trade_result(event.in_reply_to, event.body.trade_command_result.status);
        return true;
    case kitty_game_v1_ServerEnvelope_trade_notice_tag:
        trade_notice(event.body.trade_notice.kind);
        return true;
    case kitty_game_v1_ServerEnvelope_player_shop_balloon_changed_tag:
        shop_balloon(event.body.player_shop_balloon_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_mini_game_balloon_changed_tag:
        game_balloon(event.body.mini_game_balloon_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_player_shop_command_result_tag:
        visit_result(event.in_reply_to, mini_room::refusal_text(event.body.player_shop_command_result.status));
        shop_result(event.in_reply_to, event.body.player_shop_command_result.status, &event.body.player_shop_command_result);
        return true;
    case kitty_game_v1_ServerEnvelope_player_shop_changed_tag:
        shop_changed(event.body.player_shop_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_merchant_collection_opened_tag:
        player_shop::collection_opened(event.body.merchant_collection_opened);
        return true;
    case kitty_game_v1_ServerEnvelope_mini_game_command_result_tag:
        visit_result(event.in_reply_to, mini_room::refusal_text(event.body.mini_game_command_result.status));
        mini_game_result(event.in_reply_to, event.body.mini_game_command_result.status);
        return true;
    case kitty_game_v1_ServerEnvelope_mini_game_room_changed_tag:
        mini_game_changed(event.body.mini_game_room_changed);
        return true;
    case kitty_game_v1_ServerEnvelope_buddy_command_result_tag:
        buddy_result(event.in_reply_to, event.body.buddy_command_result.outcome);
        return true;
    case kitty_game_v1_ServerEnvelope_guild_command_result_tag:
        guild_result(event.in_reply_to, event.body.guild_command_result.outcome);
        return true;
    case kitty_game_v1_ServerEnvelope_guild_bbs_result_tag:
        guild_board(event.in_reply_to, event.body.guild_bbs_result);
        return true;
    case kitty_game_v1_ServerEnvelope_guild_notice_tag:
        guild_notice(event.body.guild_notice);
        return true;
    case kitty_game_v1_ServerEnvelope_guild_ranking_shown_tag:
        guild_ranking_shown(event.body.guild_ranking_shown);
        return true;
    case kitty_game_v1_ServerEnvelope_wedding_progressed_tag:
        wedding_progressed(event.body.wedding_progressed);
        return true;
    case kitty_game_v1_ServerEnvelope_messenger_invite_declined_tag:
        messenger_declined(event.body.messenger_invite_declined);
        return true;
    case kitty_game_v1_ServerEnvelope_seat_result_tag:
        seat_result(event.in_reply_to, event.body.seat_result.accepted);
        return true;
    case kitty_game_v1_ServerEnvelope_mount_command_result_tag:
        mount_result(event.in_reply_to, event.body.mount_command_result.accepted);
        return true;
    case kitty_game_v1_ServerEnvelope_special_item_result_tag:
        special_item_result(event.in_reply_to, event.body.special_item_result.outcome);
        return true;
    case kitty_game_v1_ServerEnvelope_actor_mount_stats_tag:
        mount_stats(event.body.actor_mount_stats);
        return true;
    case kitty_game_v1_ServerEnvelope_messenger_command_result_tag:
        messenger_result(event.in_reply_to, event.body.messenger_command_result.accepted);
        return true;
    case kitty_game_v1_ServerEnvelope_family_command_result_tag:
        family_result(event.in_reply_to, event.body.family_command_result.outcome);
        return true;
    case kitty_game_v1_ServerEnvelope_family_invite_answered_tag:
        family_answered(event.body.family_invite_answered);
        return true;
    case kitty_game_v1_ServerEnvelope_owner_monster_book_changed_tag:
        if (event.body.owner_monster_book_changed.has_book) monster_book(event.body.owner_monster_book_changed.book, true);
        return true;
    case kitty_game_v1_ServerEnvelope_monster_book_cover_result_tag:
        monster_book_cover_result(event.in_reply_to, event.body.monster_book_cover_result.accepted);
        return true;
    case kitty_game_v1_ServerEnvelope_mail_command_result_tag: {
        const auto& result = event.body.mail_command_result;
        mail_result(event.in_reply_to, result.reason, result.has_mailbox ? &result.mailbox : nullptr);
        return true;
    }
    case kitty_game_v1_ServerEnvelope_mail_arrived_tag:
        mailbox::arrived(event.body.mail_arrived);
        return true;
    case kitty_game_v1_ServerEnvelope_movement_reset_tag:
        if (event.in_reply_to && event.in_reply_to == portal_) portal_ = 0; // An in-map portal moved the owner.
        return reset(event.body.movement_reset, event.in_reply_to);
    case kitty_game_v1_ServerEnvelope_error_tag:
        std::printf("Typed field error %d: %s\n", static_cast<int>(event.body.error.code), event.body.error.safe_message ? event.body.error.safe_message : "");
        if (event.in_reply_to && event.in_reply_to == melee_) melee_ = 0;
        if (event.in_reply_to && event.in_reply_to == pickup_) pickup_ = 0;
        if (event.in_reply_to && event.in_reply_to == pet_pickup_) pet_pickup_ = 0;
        pet_result(event.in_reply_to, false);
        if (event.in_reply_to && event.in_reply_to == attack_) attack_ = 0;
        if (event.in_reply_to && event.in_reply_to == revive_) revive_refused();
        held_result(event.in_reply_to, {});
        teleport_result(event.in_reply_to);
        if (event.in_reply_to && event.in_reply_to == channel_change_)
            channel_rejected(kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_UNAVAILABLE);
        if (event.in_reply_to && event.in_reply_to == info_) character_info({});
        if (event.in_reply_to && event.in_reply_to == fame_) fame_result({});
        seat_result(event.in_reply_to, false);
        mount_result(event.in_reply_to, false);
        special_item_result(event.in_reply_to, kitty_game_v1_SpecialItemOutcome_SPECIAL_ITEM_OUTCOME_REFUSED);
        inventory_.erase(event.in_reply_to);
        reactor_hits_.erase(event.in_reply_to);
        buddy_result(event.in_reply_to, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_REJECTED);
        guild_result(event.in_reply_to, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_REJECTED);
        messenger_result(event.in_reply_to, false);
        family_result(event.in_reply_to, kitty_game_v1_FamilyOutcome_FAMILY_OUTCOME_REJECTED);
        monster_book_cover_result(event.in_reply_to, false);
        trade_result(event.in_reply_to, kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_REJECTED);
        visit_result(event.in_reply_to, mini_room::REFUSED);
        shop_result(event.in_reply_to, kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_REJECTED);
        mini_game_result(event.in_reply_to, kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_REJECTED);
        mail_result(event.in_reply_to, kitty_game_v1_MailRejection_MAIL_REJECTION_REFUSED, nullptr);
        if (quests_.erase(event.in_reply_to)) UI::get().enable();
        if (const auto pending = settings_.find(event.in_reply_to); pending != settings_.end()) {
            settings_failed(pending->second);
            settings_.erase(pending);
        }
        if (event.in_reply_to && event.in_reply_to == points_) {
            points_ = 0;
            UI::get().enable();
        }
        // A refused movement report leaves the server cursor behind ours.
        return reports_.count(event.in_reply_to) == 0;
    default:
        return true; // Families without a typed presenter yet.
    }
}

// Stores the present sections; a trade section also prompts its invitation and opens or hides the window.
bool TypedField::social_changed(const kitty_game_v1_OwnerSocial& social)
{
    const bool applied = SocialState::get().apply(social);
    if (social.has_trade) trade::sync(Stage::get().get_player().get_inventory());
    return applied;
}

void TypedField::shop_changed(const kitty_game_v1_PlayerShopChanged& change)
{
    player_shop::changed(change, Stage::get().get_player().get_inventory(), owner_);
}

bool TypedField::reset(const kitty_game_v1_MovementReset& reset, uint64_t request)
{
    const auto& baseline = reset.baseline;
    if (!reset.has_baseline || !baseline.has_state || baseline.movement_revision <= motion_revision_) return false;
    motion_revision_ = baseline.movement_revision;
    next_report_ = 1;
    reports_.clear();
    samples_.clear();
    endpoint_ = point(baseline.state.position);
    auto& player = Stage::get().get_player();
    // A server death freezes the player where it fell, as in v83; it reports nothing until revived.
    if (baseline.state.pose == kitty_game_v1_MotionPose_MOTION_POSE_DEAD) {
        player_combat::set_dead(player, true);
        return true;
    }
    player_combat::set_dead(player, false); // A revival in place closes the death prompt.
    if (teleported(request)) return true;
    player.respawn(endpoint_, player.is_underwater());
    // A server seat places the player like v83 Player::set_seat.
    if (baseline.state.pose == kitty_game_v1_MotionPose_MOTION_POSE_SIT) player.set_state(Char::SIT);
    return true;
}

bool TypedField::delta(const kitty_game_v1_FieldDelta& d)
{
    auto next = [](uint64_t& current, uint64_t revision) { return revision == current + 1 ? (current = revision, true) : false; };
    if (d.field_revision && !revision_.next(d.field_revision)) {
        std::printf("Typed field revision %llu after %llu (change %u)\n", static_cast<unsigned long long>(d.field_revision),
                    static_cast<unsigned long long>(revision_.current()), static_cast<unsigned>(d.which_change));
        return false;
    }
    auto& stage = Stage::get();
    switch (d.which_change) {
    case kitty_game_v1_FieldDelta_actor_added_tag:
        levels_[d.change.actor_added.character.character_id] = static_cast<uint16_t>(d.change.actor_added.character.level);
        if (d.change.actor_added.character.character_id != owner_) spawn_actor(d.change.actor_added);
        apply_pets(d.change.actor_added);
        seat(d.change.actor_added);
        mount(d.change.actor_added.character.character_id, mounts::look_of(d.change.actor_added));
        show_actor_state(d.change.actor_added);
        return true;
    case kitty_game_v1_FieldDelta_actor_updated_tag: {
        apply_pets(d.change.actor_updated);
        seat(d.change.actor_updated);
        mount(d.change.actor_updated.character.character_id, mounts::look_of(d.change.actor_updated));
        show_actor_state(d.change.actor_updated);
        const auto& summary = d.change.actor_updated.character;
        const auto level = static_cast<uint16_t>(summary.level);
        if (summary.character_id == owner_) {
            auto& player = stage.get_player();
            auto& stats = player.get_stats();
            if (level > stats.get_stat(Maplestat::LEVEL)) stage.show_character_effect(owner_, CharEffect::LEVELUP);
            stats.set_stat(Maplestat::LEVEL, level);
            if (summary.job_id != stats.get_stat(Maplestat::JOB)) player.change_job(static_cast<uint16_t>(summary.job_id));
            return true;
        }
        auto& known = levels_[summary.character_id];
        if (known && level > known) stage.show_character_effect(summary.character_id, CharEffect::LEVELUP);
        known = level;
        stage.get_chars().update_look(summary.character_id, character_entry(summary).look);
        return true;
    }
    case kitty_game_v1_FieldDelta_actor_removed_tag:
        pets_.erase(d.change.actor_removed.actor_id);
        stage.get_chars().remove(d.change.actor_removed.actor_id);
        return true;
    case kitty_game_v1_FieldDelta_actor_moved_tag: {
        const auto& moved = d.change.actor_moved;
        if (moved.actor_id != owner_)
            stage.get_chars().send_movement(moved.actor_id, movements(moved.samples, moved.samples_count));
        return true;
    }
    case kitty_game_v1_FieldDelta_npc_added_tag: spawn_npc(d.change.npc_added); return true;
    case kitty_game_v1_FieldDelta_npc_removed_tag: stage.get_npcs().remove(d.change.npc_removed.object_id); return true;
    case kitty_game_v1_FieldDelta_mob_added_tag:
        spawn_mob(d.change.mob_added);
        control(d.change.mob_added);
        return true;
    case kitty_game_v1_FieldDelta_mob_updated_tag: {
        const auto& mob = d.change.mob_updated;
        control(mob);
        stage.get_mobs().set_buffs(mob.object_id, combat_status::mob_buffs(mob));
        if (mob.controller_character_id != owner_) {
            const auto at = point(mob.position);
            const auto fh = static_cast<uint16_t>(mob.has_foothold_id ? mob.foothold_id : 0);
            stage.get_mobs().send_movement(mob.object_id, at, {Movement(Movement::_ABSOLUTE, 0, at.x(), at.y(), at.x(), at.y(), fh,
                static_cast<uint8_t>(mob.pose * 2 + (mob.facing_right ? 0 : 1)), 0)});
        }
        return true;
    }
    case kitty_game_v1_FieldDelta_mob_removed_tag:
        controlled_.erase(d.change.mob_removed.object_id);
        stage.get_mobs().remove(d.change.mob_removed.object_id,
                                d.change.mob_removed.mode == kitty_game_v1_MobRemovalMode_MOB_REMOVAL_MODE_DIE ? 1 : 0);
        return true;
    case kitty_game_v1_FieldDelta_reactor_added_tag: {
        const auto& r = d.change.reactor_added;
        stage.get_reactors().spawn({r.object_id, r.template_id, static_cast<int8_t>(r.state), point(r.position)});
        return true;
    }
    case kitty_game_v1_FieldDelta_reactor_updated_tag: {
        // TriggerReactorHandler animates the change; a destroyed reactor needs SpawnReactorHandler to reappear on reset.
        const auto& r = d.change.reactor_updated;
        auto& reactors = stage.get_reactors();
        if (r.broken || reactors.is_active(r.object_id))
            reactors.hit(r.object_id, static_cast<int8_t>(r.state), point(r.position), r.has_hit_stance && (r.hit_stance & 1));
        else
            reactors.spawn({r.object_id, r.template_id, static_cast<int8_t>(r.state), point(r.position)});
        return true;
    }
    case kitty_game_v1_FieldDelta_public_drop_added_tag: spawn_drop(d.change.public_drop_added, 0); return true;
    case kitty_game_v1_FieldDelta_public_drop_removed_tag:
        remove_drop(d.change.public_drop_removed);
        return true;
    case kitty_game_v1_FieldDelta_owner_core_tag: {
        const auto& core = d.change.owner_core;
        if (!next(core_revision_, core.revision)) return false;
        auto& stats = stage.get_player().get_stats();
        stats.set_stat(Maplestat::HP, core.hp); stats.set_stat(Maplestat::MAXHP, core.max_hp);
        stats.set_stat(Maplestat::MP, core.mp); stats.set_stat(Maplestat::MAXMP, core.max_mp);
        stats.set_stat(Maplestat::STR, core.strength); stats.set_stat(Maplestat::DEX, core.dexterity);
        stats.set_stat(Maplestat::INT, core.intelligence); stats.set_stat(Maplestat::LUK, core.luck);
        stats.set_stat(Maplestat::AP, core.remaining_ap); stats.set_stat(Maplestat::SP, core.remaining_sp);
        stats.set_stat(Maplestat::FAME, core.fame);
        stats.set_exp(core.experience);
        auto& inventory = stage.get_player().get_inventory();
        inventory.set_meso(core.meso);
        const InventoryType::Id kinds[] = {InventoryType::EQUIP, InventoryType::USE, InventoryType::SETUP,
                                           InventoryType::ETC, InventoryType::CASH};
        for (pb_size_t i = 0; i < core.inventory_capacities_count && i < 5; ++i)
            inventory.set_slotmax(kinds[i], static_cast<uint8_t>(core.inventory_capacities[i]));
        stage.get_player().recalc_stats(false);
        player_combat::apply_hp(stage.get_player());
        return true;
    }
    case kitty_game_v1_FieldDelta_owner_movement_stats_tag:
        return next(stats_revision_, d.change.owner_movement_stats.revision);
    case kitty_game_v1_FieldDelta_owner_drop_tag: {
        const auto& change = d.change.owner_drop;
        if (!next(drop_revision_, change.revision)) return false;
        if (change.which_change == kitty_game_v1_OwnerDropChange_added_tag) spawn_drop(change.change.added, owner_);
        else remove_drop(change.change.removed);
        return true;
    }
    case kitty_game_v1_FieldDelta_owner_profile_patch_tag: {
        const auto& patch = d.change.owner_profile_patch;
        if (patch.base_revision != profile_revision_ || patch.revision != profile_revision_ + 1) return false;
        profile_revision_ = patch.revision;
        auto& player = stage.get_player();
        for (pb_size_t i = 0; i < patch.inventory_changes_count; ++i) {
            const auto& change = patch.inventory_changes[i];
            const bool upsert = change.which_change == kitty_game_v1_InventoryChange_upsert_tag;
            kitty_game_v1_InventoryEntry entry{};
            if (upsert) {
                entry = change.change.upsert;
            } else {
                entry.inventory_kind = change.change.removed.inventory_kind;
                entry.slot = change.change.removed.slot;
            }
            const auto type = inventory_type(entry.inventory_kind);
            const auto slot = inventory_slot(entry);
            player.get_inventory().modify(type, slot, Inventory::REMOVE, 0, Inventory::MOVE_NONE);
            if (upsert) add_item(player.get_inventory(), entry);
            slot_changed(type, slot);
        }
        for (pb_size_t i = 0; i < patch.quest_changes_count; ++i) quest_changed(patch.quest_changes[i]);
        player.refresh_equips();
        if (patch.inventory_changes_count) inventory_changed();
        else player.recalc_stats(true);
        return true;
    }
    case kitty_game_v1_FieldDelta_melee_attack_started_tag: {
        const auto& action = d.change.melee_attack_started.action;
        if (action.actor_id != owner_ && action.action_name)
            if (auto other = stage.get_chars().get_char(action.actor_id)) other->attack(std::string(action.action_name));
        return true;
    }
    default:
        return true; // NPC updates belong to their family presenter.
    }
}

void TypedField::report(const PhysicsObject& body, uint8_t state, bool facing_right, uint32_t climbable, bool underwater)
{
    if (!active_ || failed_ || portal_ || state == Char::DIED) return; // A dead player cannot move.
    kitty_game_v1_MotionSample sample{};
    sample.has_state = sample.has_previous_position = true;
    auto& s = sample.state;
    s.has_position = true;
    s.position = {body.get_x(), body.get_y()};
    s.pose = motion_pose(state);
    s.facing_right = facing_right;
    s.grounded = body.onground;
    s.mode = climbable ? kitty_game_v1_MotionMode_MOTION_MODE_CLIMBING
           : underwater ? kitty_game_v1_MotionMode_MOTION_MODE_SWIMMING : kitty_game_v1_MotionMode_MOTION_MODE_NORMAL;
    s.has_foothold_id = body.onground && body.fhid;
    s.foothold_id = body.fhid;
    s.has_climbable_id = climbable != 0;
    s.climbable_id = climbable;
    const auto& last = samples_.empty() ? last_state_ : samples_.back().state;
    const Point<int16_t> at = point(s.position);
    if (at == endpoint_ && s.pose == last.pose && s.facing_right == last.facing_right && s.mode == last.mode) {
        // Physics can hold a position for a tick mid-motion; only a settled pause flushes the tail.
        if (++idle_ >= idle_flush && !samples_.empty() && !flush()) failed_ = true;
        return;
    }
    idle_ = 0;
    sample.previous_position = {endpoint_.x(), endpoint_.y()};
    sample.duration_ms = 8;
    endpoint_ = at;
    last_state_ = s;
    samples_.push_back(sample);
    if (samples_.size() >= report_samples && !flush()) failed_ = true;
}

bool TypedField::portal(const std::string& name)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_use_portal_tag;
    cmd.body.use_portal.portal_name = const_cast<char*>(name.c_str());
    return warp(cmd);
}

bool TypedField::complete_intro_scene()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_complete_intro_scene_tag;
    return warp(cmd);
}

// Sends one field-changing request; movement pauses until its snapshot, movement reset or refusal.
bool TypedField::warp(ClientEnvelope& cmd)
{
    if (!active_ || portal_ || (!samples_.empty() && !flush())) return false;
    portal_ = send(cmd);
    return portal_ != 0;
}

void TypedField::apply_controls(const kitty_game_v1_OwnerControls& controls)
{
    for (uint8_t key = 0; key < 90; ++key) UI::get().add_keymapping(key, 0, 0);
    pets::potions() = {};
    for (pb_size_t i = 0; i < controls.bindings_count; ++i) {
        const auto& b = controls.bindings[i];
        if (pets::bind_potion(b.key, b.type, b.action)) continue;
        UI::get().add_keymapping(static_cast<uint8_t>(b.key), static_cast<uint8_t>(b.type), b.action);
    }
}

void TypedField::change_keys(const std::vector<std::tuple<int32_t, uint8_t, int32_t>>& updates)
{
    if (!active_ || updates.empty() || updates.size() > 92) return;
    std::vector<kitty_game_v1_KeyBinding> bindings;
    for (const auto& [key, type, action] : updates) bindings.push_back({key, type, action});
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_change_key_bindings_tag;
    cmd.body.change_key_bindings.bindings = bindings.data();
    cmd.body.change_key_bindings.bindings_count = static_cast<pb_size_t>(bindings.size());
    send(cmd);
}

void TypedField::send_settings(ClientEnvelope& cmd, kitty_game_v1_SettingsGroup group)
{
    // An unsent request fails like a refused one so the UI does not wait for a reply.
    if (const auto sequence = active_ ? send(cmd) : 0) settings_[sequence] = group;
    else settings_failed(group);
}

void TypedField::load_settings(kitty_game_v1_SettingsGroup group)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_load_settings_tag;
    cmd.body.load_settings.group = group;
    send_settings(cmd, group);
}

void TypedField::save_options(const GameSettings& s)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_save_settings_tag;
    auto& save = cmd.body.save_settings;
    save.has_settings = true;
    save.settings.which_value = kitty_game_v1_Settings_game_options_tag;
    // Like the v83 packet, the client has no simple-minimap option and saves it off.
    save.settings.value.game_options = {s.percent[GameSettings::BGM], s.percent[GameSettings::SFX], s.bgm_muted, s.sfx_muted,
                                        s.percent[GameSettings::HP], s.percent[GameSettings::MP], false};
    send_settings(cmd, kitty_game_v1_SettingsGroup_SETTINGS_GROUP_GAME_OPTIONS);
}

void TypedField::save_quickslots(const std::vector<uint8_t>& keys)
{
    std::vector<uint32_t> wire(keys.begin(), keys.end());
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_save_settings_tag;
    auto& save = cmd.body.save_settings;
    save.has_settings = true;
    save.settings.which_value = kitty_game_v1_Settings_quickslots_tag;
    save.settings.value.quickslots = {static_cast<pb_size_t>(wire.size()), wire.data()};
    send_settings(cmd, kitty_game_v1_SettingsGroup_SETTINGS_GROUP_QUICKSLOTS);
}

// Mirrors the v83 UPDATE_SKILL, ADD_COOLDOWN, GIVE_BUFF and CANCEL_BUFF handlers from one full state.
bool TypedField::apply_skills(const kitty_game_v1_OwnerSkills& s)
{
    if (s.revision != skills_revision_ + 1) return false;
    skills_revision_ = s.revision;
    auto& player = Stage::get().get_player();
    auto& book = player.get_skills();
    auto skillbook = UI::get().get_element<UISkillbook>();
    std::unordered_set<int32_t> skills, cooling, sources;
    std::unordered_set<Buffstat::Id> stats;
    int32_t riding = 0;
    auto change_skill = [&](int32_t id, int32_t level, int32_t master, int64_t expires) {
        if (book.get_level(id) == level && book.get_masterlevel(id) == master) return;
        player.change_skill(id, level, master, expires);
        if (skillbook) skillbook->update_skills(id);
    };
    for (pb_size_t i = 0; i < s.skills_count; ++i) {
        const auto& skill = s.skills[i];
        skills.insert(skill.skill_id);
        change_skill(skill.skill_id, skill.level, skill.master_level, skill.expires_unix_ms);
    }
    for (const auto id : skill_ids_)
        if (!skills.count(id)) change_skill(id, 0, 0, 0);
    for (pb_size_t i = 0; i < s.cooldowns_count; ++i) {
        const auto& cooldown = s.cooldowns[i];
        cooling.insert(cooldown.skill_id);
        player.add_cooldown(cooldown.skill_id, static_cast<int32_t>((cooldown.remaining_ms + 999) / 1000));
    }
    for (const auto id : cooldown_ids_)
        if (!cooling.count(id)) player.add_cooldown(id, 0);
    auto bufflist = UI::get().get_element<UIBuffList>();
    for (pb_size_t i = 0; i < s.buffs_count; ++i) {
        const auto& buff = s.buffs[i];
        const auto remaining = static_cast<int32_t>(buff.remaining_ms);
        sources.insert(buff.source_id);
        for (pb_size_t j = 0; j < buff.stats_count; ++j) {
            const auto stat = buff_stat(buff.stats[j].stat);
            if (stat == Buffstat::NONE) continue;
            if (stat == Buffstat::MONSTER_RIDING) riding = buff.source_id;
            stats.insert(stat);
            player.give_buff({stat, static_cast<int16_t>(buff.stats[j].value), buff.source_id, remaining});
        }
        if (bufflist && !buff_sources_.count(buff.source_id)) bufflist->add_buff(buff.source_id, remaining);
    }
    for (const auto id : buff_sources_)
        if (bufflist && !sources.count(id)) bufflist->remove_buff(id); // Cancelled or replaced early.
    for (const auto stat : buff_stats_)
        if (!stats.count(stat)) player.cancel_buff(stat);
    skill_ids_ = std::move(skills);
    cooldown_ids_ = std::move(cooling);
    buff_sources_ = std::move(sources);
    buff_stats_ = std::move(stats);
    riding_skill_ = riding;
    owner_combat(s);
    player.recalc_stats(false);
    return true;
}

void TypedField::effect(const kitty_game_v1_ActorEffect& e)
{
    if (e.which_effect == kitty_game_v1_ActorEffect_enhancement_tag) return enhanced(e.actor_id, e.effect.enhancement);
    if (e.which_effect == kitty_game_v1_ActorEffect_mount_tag) return mount(e.actor_id, mounts::look_of(e.effect.mount));
    if (e.which_effect == kitty_game_v1_ActorEffect_ailments_tag) ailments(e.actor_id, e.effect.ailments); // The owner's new ailments animate.
    if (field_action_effect(e) || actor_status_effect(e) || presentation_effect(e)) return; // TypedFieldActions, ActorStatus, TypedPresentation
    if (e.which_effect == kitty_game_v1_ActorEffect_charged_skill_tag) {
        // Like a v83 attack broadcast, another actor's released charge shows its pose; a held one its prepare pose
        // (Net/ActorStatus.cpp). Continuous pulses arrive as skill casts.
        const auto& charged = e.effect.charged_skill;
        this->charged(e.actor_id, charged);
        if (e.actor_id != owner_ && charged.phase == kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_RELEASED &&
            !held_skills::continuous(charged.skill_id))
            Stage::get().get_combat().show_buff(e.actor_id, charged.skill_id, static_cast<int8_t>(charged.level));
        return;
    }
    // The v83 client presents only skill-use effects; attack actions own their pose.
    if (e.which_effect != kitty_game_v1_ActorEffect_skill_cast_tag || e.effect.skill_cast.action_id) return;
    const auto& cast = e.effect.skill_cast;
    auto& combat = Stage::get().get_combat();
    if (e.actor_id != owner_) combat.show_buff(e.actor_id, cast.skill_id, static_cast<int8_t>(cast.level));
    else if (cast.recovery_effect) combat.show_player_buff(cast.skill_id); // Own casts already played locally.
}

// Mirrors ScrollResultHandler.
void TypedField::enhanced(int32_t actor_id, kitty_game_v1_EnhancementOutcome outcome)
{
    const bool success = outcome == kitty_game_v1_EnhancementOutcome_ENHANCEMENT_OUTCOME_SUCCESS;
    Stage::get().show_character_effect(actor_id, success ? CharEffect::SCROLL_SUCCESS : CharEffect::SCROLL_FAILURE);
    if (actor_id != owner_) return;
    const auto message = success ? Messages::SCROLL_SUCCESS
        : outcome == kitty_game_v1_EnhancementOutcome_ENHANCEMENT_OUTCOME_DESTROYED ? Messages::SCROLL_DESTROYED : Messages::SCROLL_FAILURE;
    if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->display_message(message, UIChatbar::RED);
    UI::get().enable();
}

void TypedField::hit(const kitty_game_v1_PlayerHit& h)
{
    // Like v83, the owner already showed its predicted touch damage, which also starts its immunity.
    if (h.actor_id == owner_) return;
    if (auto other = Stage::get().get_chars().get_char(h.actor_id)) other->show_damage(h.damage);
}

void TypedField::summon(const kitty_game_v1_SummonChanged& change)
{
    if (!change.has_state) return;
    actor_state::change_summon(Stage::get().get_skill_objects().summons, change.state, change.action, change.removed,
        change.animated);
    summon_hits(change);
    // Like SPAWN_SUMMON and REMOVE_SUMMON, only the owner's summons are tracked for its buffs.
    if (change.state.owner_actor_id != owner_) return;
    auto& player = Stage::get().get_player();
    if (change.removed) player.remove_summon(change.state.object_id);
    else player.add_summon(change.state.object_id, change.state.skill_id);
}

void TypedField::use_skill(int32_t skill_id)
{
    if (!active_ || portal_ || (!samples_.empty() && !flush())) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_use_skill_tag;
    cmd.body.use_skill.skill_id = skill_id;
    send(cmd);
}

void TypedField::points(ClientEnvelope& cmd)
{
    points_ = active_ && !points_ ? send(cmd) : 0;
    if (!points_) UI::get().enable();
}

void TypedField::spend_ap(Maplestat::Id stat)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_spend_ability_point_tag;
    cmd.body.spend_ability_point.stat = field_actions::ability_stat(stat);
    if (cmd.body.spend_ability_point.stat == kitty_game_v1_AbilityStat_ABILITY_STAT_UNSPECIFIED) {
        UI::get().enable();
        return;
    }
    points(cmd);
}

void TypedField::spend_sp(int32_t skill_id)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_spend_skill_point_tag;
    cmd.body.spend_skill_point.skill_id = skill_id;
    points(cmd);
}

bool TypedField::melee()
{
    if (!active_ || portal_ || melee_ || attack_ || (!samples_.empty() && !flush())) return false;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_begin_melee_attack_tag;
    melee_ = send(cmd);
    std::printf("Typed melee requested %llu\n", static_cast<unsigned long long>(melee_));
    return melee_ != 0;
}

bool TypedField::attack(int32_t skill_id)
{
    if (!active_ || portal_ || melee_ || attack_ || (!samples_.empty() && !flush())) return false;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_begin_attack_tag;
    cmd.body.begin_attack.skill_id = skill_id;
    attack_ = send(cmd);
    return attack_ != 0;
}

void TypedField::contact(int32_t oid, int32_t mob_id, int32_t damage, bool from_left)
{
    if (!active_ || portal_ || (!samples_.empty() && !flush())) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_report_mob_contact_tag;
    auto& report = cmd.body.report_mob_contact;
    report.mob_object_id = oid;
    report.mob_template_id = mob_id;
    report.damage = std::max(damage, 0);
    report.from_left = from_left;
    send(cmd);
}

void TypedField::revive()
{
    if (!active_ || revive_) return; // Runs inside the prompt's OK handler; a failed send ends the session.
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_revive_tag;
    revive_ = send(cmd);
}

void TypedField::revive_refused()
{
    revive_ = 0;
    auto& player = Stage::get().get_player();
    if (player.is_dead()) player_combat::offer_revive(player);
}

void TypedField::flight(const kitty_game_v1_AttackFlightChanged& change)
{
    // Bullets end at their target, so removal needs no presenter.
    if (change.which_change != kitty_game_v1_AttackFlightChanged_launched_tag) return;
    const auto& f = change.change.launched;
    Stage::get().get_combat().show_flight(f.owner_actor_id, f.skill_id, f.projectile_id ? f.projectile_id : f.skill_id,
                                          f.target_object_id, point(f.start), point(f.end), !f.facing_right,
                                          static_cast<uint16_t>(f.bullet_count), static_cast<uint16_t>(f.spacing_ms));
}

void TypedField::damaged(const kitty_game_v1_MobDamaged& hit)
{
    std::vector<std::pair<int32_t, bool>> lines;
    for (pb_size_t i = 0; i < hit.lines_count; ++i) lines.emplace_back(hit.lines[i].amount, hit.lines[i].critical);
    auto attacker = owner_;
    bool toleft = false;
    int32_t skill = 0;
    if (hit.has_melee_impact) {
        attacker = hit.melee_impact.actor_id;
        toleft = !hit.melee_impact.facing_right;
    } else if (hit.has_attack_impact) {
        attacker = hit.attack_impact.actor_id;
        toleft = !hit.attack_impact.facing_right;
        skill = hit.attack_impact.skill_id;
    }
    Stage::get().get_combat().show_hit(attacker, hit.object_id, lines, toleft, skill);
}

void TypedField::control(const kitty_game_v1_FieldMob& mob)
{
    const bool mine = owner_ && mob.controller_character_id == owner_;
    auto it = controlled_.find(mob.object_id);
    if (mine && (it == controlled_.end() || it->second.generation != mob.control_generation))
        controlled_[mob.object_id] = {mob.control_generation, mob.movement_sequence + 1};
    else if (!mine && it != controlled_.end())
        controlled_.erase(it);
    Stage::get().get_mobs().set_control(mob.object_id, mine);
}

void TypedField::report_mob(int32_t oid, const PhysicsObject& body, uint8_t pose, bool facing_right)
{
    auto it = controlled_.find(oid);
    if (!active_ || portal_ || it == controlled_.end()) return;
    auto pending = std::find_if(mob_reports_.begin(), mob_reports_.end(), [oid](const auto& r) { return r.object_id == oid; });
    if (pending == mob_reports_.end()) {
        if (mob_reports_.size() >= max_samples) return; // The AI picks another transition shortly.
        mob_reports_.push_back({});
        pending = mob_reports_.end() - 1;
        pending->report_sequence = it->second.next++;
    }
    pending->object_id = oid;
    pending->control_generation = it->second.generation;
    pending->has_position = true;
    pending->position = {body.get_x(), body.get_y()};
    pending->pose = static_cast<kitty_game_v1_MobPose>(pose / 2);
    pending->facing_right = facing_right;
    pending->has_foothold_id = body.onground && body.fhid;
    pending->foothold_id = body.fhid;
    pending->last_foothold_id = body.fhid;
}

bool TypedField::flush_mobs()
{
    if (!active_ || mob_reports_.empty() || mob_batches_.size() >= max_reports) return true;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_report_mob_movement_batch_tag;
    cmd.body.report_mob_movement_batch.reports = mob_reports_.data();
    cmd.body.report_mob_movement_batch.reports_count = static_cast<pb_size_t>(mob_reports_.size());
    const auto sequence = send(cmd);
    if (!sequence) return false;
    mob_batches_.insert(sequence);
    mob_reports_.clear();
    return true;
}

bool TypedField::mob_results(uint64_t request, const kitty_game_v1_MobMovementBatchResult& result)
{
    if (!mob_batches_.erase(request)) return false;
    for (pb_size_t i = 0; i < result.results_count; ++i) {
        const auto& r = result.results[i];
        auto it = controlled_.find(r.object_id);
        if (it == controlled_.end() || it->second.generation != r.control_generation) continue;
        if (r.outcome == kitty_game_v1_MobMovementOutcome_MOB_MOVEMENT_OUTCOME_NOT_CONTROLLED) {
            controlled_.erase(it);
            Stage::get().get_mobs().set_control(r.object_id, false);
        } else if (r.outcome == kitty_game_v1_MobMovementOutcome_MOB_MOVEMENT_OUTCOME_STALE_SEQUENCE) {
            it->second.next = std::max(it->second.next, r.report_sequence + 1);
        }
    }
    return true;
}

void TypedField::show()
{
    const auto& p = dialogue_.prompt();
    UI::get().emplace<UINpcTalk>();
    UI::get().enable();
    auto talk = UI::get().get_element<UINpcTalk>();
    if (!talk) return;
    const std::string text = p.text ? p.text : "";
    const int8_t speaker = p.show_speaker ? 0 : 1;
    const int32_t npc = p.npc_template_id;
    // The v83 dialogue types drive the existing buttons and layout.
    switch (p.which_kind) {
    case kitty_game_v1_DialoguePrompt_text_prompt_tag: {
        const auto& nav = p.kind.text_prompt;
        talk->change_text(npc, 0, static_cast<int16_t>((nav.previous ? 0x0001 : 0) | (nav.next ? 0x0100 : 0)), true, speaker, text);
        break;
    }
    case kitty_game_v1_DialoguePrompt_confirmation_tag:
        talk->change_text(npc, p.kind.confirmation.kind == kitty_game_v1_DialogueConfirmationKind_DIALOGUE_CONFIRMATION_KIND_ACCEPT_DECLINE ? 12 : 2,
                          0, false, speaker, text);
        break;
    case kitty_game_v1_DialoguePrompt_menu_tag:
        talk->change_text(npc, 4, 0, false, speaker, text);
        break;
    case kitty_game_v1_DialoguePrompt_text_input_tag:
        talk->show_input_prompt(npc, speaker, text, std::nullopt);
        break;
    case kitty_game_v1_DialoguePrompt_number_input_tag: {
        const auto& n = p.kind.number_input;
        talk->show_input_prompt(npc, speaker, text, UINpcTalk::NumberPrompt{n.default_value, n.min_value, n.max_value});
        break;
    }
    case kitty_game_v1_DialoguePrompt_appearance_style_tag:
        talk->change_text(npc, 4, 0, false, speaker, text + dialogue_style::menu(p.kind.appearance_style));
        break;
    default:
        talk->change_text(npc, 0, 0, true, speaker, text);
        break;
    }
}

void TypedField::reply(ClientEnvelope& cmd)
{
    if (!dialogue_.id()) return;
    if (const auto sequence = send(cmd)) {
        dialogue_.sent(sequence, cmd.which_body == kitty_game_v1_ClientEnvelope_cancel_dialogue_tag);
        UI::get().disable();
    }
}

void TypedField::open_dialogue(ClientEnvelope& cmd)
{
    if (active_ && !dialogue_.id() && send(cmd)) UI::get().disable();
}

void TypedField::talk(int32_t oid)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_talk_to_npc_tag;
    cmd.body.talk_to_npc.npc_object_id = oid;
    open_dialogue(cmd);
}

void TypedField::open_quest_dialogue(int16_t qid, int32_t npcid)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_open_quest_dialogue_tag;
    cmd.body.open_quest_dialogue = {qid, npcid};
    open_dialogue(cmd);
}

void TypedField::send_quest(ClientEnvelope& cmd)
{
    if (!active_) return;
    if (const auto sequence = send(cmd)) quests_.insert(sequence);
}

void TypedField::start_quest(int16_t qid, int32_t npcid)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_start_quest_tag;
    cmd.body.start_quest = {qid, npcid};
    send_quest(cmd);
}

void TypedField::complete_quest(int16_t qid, int32_t npcid, int16_t selection)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_complete_quest_tag;
    cmd.body.complete_quest = {qid, npcid, selection >= 0, selection};
    send_quest(cmd);
}

void TypedField::forfeit_quest(int16_t qid)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_forfeit_quest_tag;
    cmd.body.forfeit_quest.quest_id = qid;
    send_quest(cmd);
}

void TypedField::advance(bool forward)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_advance_dialogue_tag;
    const auto direction = forward ? kitty_game_v1_DialogueDirection_DIALOGUE_DIRECTION_FORWARD
                                   : kitty_game_v1_DialogueDirection_DIALOGUE_DIRECTION_BACKWARD;
    cmd.body.advance_dialogue = {dialogue_.id(), dialogue_.step(), direction};
    reply(cmd);
}

void TypedField::answer(bool accepted)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_answer_dialogue_tag;
    cmd.body.answer_dialogue = {dialogue_.id(), dialogue_.step(), accepted};
    reply(cmd);
}

void TypedField::select(int32_t option)
{
    ClientEnvelope cmd{};
    if (dialogue_.style()) {
        if (option < 0) return;
        cmd.which_body = kitty_game_v1_ClientEnvelope_select_dialogue_style_tag;
        cmd.body.select_dialogue_style = {dialogue_.id(), dialogue_.step(), static_cast<uint32_t>(option)};
    } else {
        cmd.which_body = kitty_game_v1_ClientEnvelope_select_dialogue_option_tag;
        cmd.body.select_dialogue_option = {dialogue_.id(), dialogue_.step(), option};
    }
    reply(cmd);
}

void TypedField::number(int32_t value)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_submit_dialogue_number_tag;
    cmd.body.submit_dialogue_number = {dialogue_.id(), dialogue_.step(), value};
    reply(cmd);
}

void TypedField::text(const std::string& value)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_submit_dialogue_text_tag;
    cmd.body.submit_dialogue_text = {dialogue_.id(), dialogue_.step(), const_cast<char*>(value.c_str())};
    reply(cmd);
}

void TypedField::cancel_dialogue()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_cancel_dialogue_tag;
    cmd.body.cancel_dialogue = {dialogue_.id(), dialogue_.step()};
    reply(cmd);
}

void TypedField::send_inventory(ClientEnvelope& cmd, kitty_game_v1_InventoryArrangement arrangement)
{
    if (!active_) return;
    if (const auto sequence = send(cmd)) inventory_[sequence] = arrangement;
}

// Mirrors the v83 refusal (EnableActions) and finished arrangement results.
void TypedField::inventory_result(uint64_t request, bool accepted)
{
    const auto it = inventory_.find(request);
    if (it == inventory_.end()) return;
    const auto arrangement = it->second;
    inventory_.erase(it);
    if (!accepted) {
        UI::get().enable();
        return;
    }
    auto items = UI::get().get_element<UIItemInventory>();
    if (!items) return;
    if (arrangement == kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_GATHER) items->enable_sort();
    else if (arrangement == kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_SORT) items->enable_gather();
}

void TypedField::move_item(InventoryType::Id from, int16_t source, InventoryType::Id to, int16_t destination)
{
    const auto item_id = Stage::get().get_player().get_inventory().get_item_id(from, source);
    if (!item_id || source <= 0 || destination <= 0 || (from == to && source == destination)) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_move_inventory_item_tag;
    auto& move = cmd.body.move_inventory_item;
    move.has_source = move.has_destination = true;
    move.source = wire_slot(from, source);
    move.destination = wire_slot(to, destination);
    move.item_id = item_id;
    send_inventory(cmd, kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_UNSPECIFIED);
}

void TypedField::drop_item(InventoryType::Id type, int16_t slot, int32_t quantity)
{
    const auto item_id = Stage::get().get_player().get_inventory().get_item_id(type, slot);
    if (!item_id || slot <= 0 || quantity <= 0 || type == InventoryType::EQUIPPED) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_drop_inventory_item_tag;
    cmd.body.drop_inventory_item = {true, wire_slot(type, slot), item_id, quantity};
    send_inventory(cmd, kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_UNSPECIFIED);
}

void TypedField::use_item(int16_t slot, int32_t item_id)
{
    if (slot <= 0 || item_id <= 0) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_use_inventory_item_tag;
    cmd.body.use_inventory_item = {slot, item_id};
    send_inventory(cmd, kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_UNSPECIFIED);
}

void TypedField::arrange(InventoryType::Id type, bool sort)
{
    if (type == InventoryType::EQUIPPED || inventory_kind(type) == kitty_game_v1_InventoryKind_INVENTORY_KIND_UNSPECIFIED) return;
    const auto arrangement = sort ? kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_SORT
                                  : kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_GATHER;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_arrange_inventory_tag;
    cmd.body.arrange_inventory = {inventory_kind(type), arrangement};
    send_inventory(cmd, arrangement);
}

void TypedField::say(const std::string& text, kitty_game_v1_ChatChannel channel)
{
    if (!active_ || text.empty() || text.size() > 512 || text[0] == '/') return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_send_chat_tag;
    cmd.body.send_chat.channel = channel;
    cmd.body.send_chat.text = const_cast<char*>(text.c_str());
    if (send(cmd) && channel == kitty_game_v1_ChatChannel_CHAT_CHANNEL_FIELD) command_pets(text);
}

void TypedField::whisper(const std::string& target, const std::string& text)
{
    if (!active_ || !valid_name(target) || text.empty() || text.size() > 512 || text[0] == '/') return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_send_chat_tag;
    cmd.body.send_chat.channel = kitty_game_v1_ChatChannel_CHAT_CHANNEL_WHISPER;
    cmd.body.send_chat.text = const_cast<char*>(text.c_str());
    cmd.body.send_chat.target_name = const_cast<char*>(target.c_str());
    send(cmd);
}

void TypedField::find_character(const std::string& name)
{
    if (!active_ || !valid_name(name)) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_find_character_tag;
    cmd.body.find_character.name = const_cast<char*>(name.c_str());
    send(cmd);
}

void TypedField::express(int32_t expression)
{
    if (!active_ || expression < 1 || expression > 22) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_change_expression_tag;
    cmd.body.change_expression.expression = expression;
    send(cmd);
}

void TypedField::send_party(ClientEnvelope& cmd)
{
    if (active_) send(cmd);
}

void TypedField::create_party()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_create_party_tag;
    send_party(cmd);
}

void TypedField::leave_party()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_leave_party_tag;
    send_party(cmd);
}

void TypedField::invite_party(const std::string& name)
{
    if (!valid_name(name)) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_invite_to_party_tag;
    cmd.body.invite_to_party.name = const_cast<char*>(name.c_str());
    send_party(cmd);
}

void TypedField::answer_party(int32_t party_id, bool accept)
{
    if (party_id <= 0) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_answer_party_invite_tag;
    cmd.body.answer_party_invite.party_id = party_id;
    cmd.body.answer_party_invite.accept = accept;
    send_party(cmd);
}

void TypedField::expel_party(int32_t cid)
{
    if (cid <= 0) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_expel_party_member_tag;
    cmd.body.expel_party_member.character_id = cid;
    send_party(cmd);
}

void TypedField::make_party_leader(int32_t cid)
{
    if (cid <= 0) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_change_party_leader_tag;
    cmd.body.change_party_leader.character_id = cid;
    send_party(cmd);
}

// Replays the v83 roster, member HP and invite presentation from the owner's whole party view.
void TypedField::party(const kitty_game_v1_PartyUpdated& update)
{
    auto statusbar = UI::get().get_element<UIStatusbar>();
    if (update.has_party) {
        const auto& roster = update.party;
        std::vector<UIChatbar::PartyMember> members;
        for (pb_size_t i = 0; i < roster.members_count; ++i) {
            const auto& m = roster.members[i];
            UIChatbar::PartyMember member;
            member.id = m.character_id;
            member.name = m.name ? m.name : "";
            member.job_id = m.job_id;
            member.level = m.level;
            // v83 rosters carry zero-based channels, -2 offline, and maps on this channel only.
            member.channel = m.online ? m.channel_id - 1 : -2;
            member.map_id = member.channel == channel_ ? m.map_id : 0;
            members.push_back(member);
        }
        messaging::show_party(roster.party_id, roster.leader_id, members);
        for (pb_size_t i = 0; i < roster.members_count; ++i) {
            const auto& m = roster.members[i];
            if (m.has_hp && m.has_max_hp) messaging::show_party_member_hp(m.character_id, m.hp, m.max_hp);
        }
    } else if (statusbar && statusbar->get_party_id() > 0) {
        messaging::clear_party();
    }
    if (!statusbar) return;
    if (!update.has_invite) {
        if (statusbar->get_pending_party_invite_id() > 0) statusbar->clear_pending_party_invite();
        return;
    }
    const std::string inviter = update.invite.inviter_name ? update.invite.inviter_name : "";
    if (statusbar->get_pending_party_invite_id() != update.invite.party_id || statusbar->get_pending_party_inviter() != inviter)
        messaging::show_party_invite(update.invite.party_id, inviter);
}

// Mirrors the v83 PARTY_OPERATION chat lines for joins, departures and leader changes.
void TypedField::party_notice(const kitty_game_v1_PartyNotice& n)
{
    const std::string name = n.character_name ? n.character_name : "";
    switch (n.kind) {
    case kitty_game_v1_PartyNoticeKind_PARTY_NOTICE_KIND_CREATED: messaging::show_party_line("[Party] Party created."); return;
    case kitty_game_v1_PartyNoticeKind_PARTY_NOTICE_KIND_JOINED: messaging::show_party_line("[Party] " + name + " joined the party."); return;
    case kitty_game_v1_PartyNoticeKind_PARTY_NOTICE_KIND_LEFT: messaging::show_party_line("[Party] " + name + " left the party."); return;
    case kitty_game_v1_PartyNoticeKind_PARTY_NOTICE_KIND_EXPELLED: messaging::show_party_line("[Party] " + name + " was expelled from the party."); return;
    case kitty_game_v1_PartyNoticeKind_PARTY_NOTICE_KIND_DISBANDED: messaging::show_party_line("[Party] Party disbanded."); return;
    case kitty_game_v1_PartyNoticeKind_PARTY_NOTICE_KIND_LEADER_CHANGED: messaging::show_party_line("[Party] Party leader changed."); return;
    case kitty_game_v1_PartyNoticeKind_PARTY_NOTICE_KIND_INVITE_DECLINED: messaging::show_party_line(messaging::party_status_message(23, name)); return;
    default: return;
    }
}

// Refusals print the status line the v83 server sends for the same rule; v83 shows nothing for the rest.
void TypedField::party_result(kitty_game_v1_PartyOutcome outcome)
{
    int8_t mode = 0;
    switch (outcome) {
    case kitty_game_v1_PartyOutcome_PARTY_OUTCOME_NOT_IN_PARTY: mode = 13; break;
    case kitty_game_v1_PartyOutcome_PARTY_OUTCOME_ALREADY_IN_PARTY: mode = 16; break;
    case kitty_game_v1_PartyOutcome_PARTY_OUTCOME_PARTY_FULL: mode = 17; break;
    case kitty_game_v1_PartyOutcome_PARTY_OUTCOME_CHARACTER_NOT_FOUND: mode = 19; break;
    case kitty_game_v1_PartyOutcome_PARTY_OUTCOME_INVITE_NOT_FOUND:
    case kitty_game_v1_PartyOutcome_PARTY_OUTCOME_UNAVAILABLE: mode = 1; break;
    default: return;
    }
    messaging::show_party_line(messaging::party_status_message(mode, {}));
}

// Field chat replays CHAT_RECEIVED; group channels replay MULTI_CHAT; whispers print a targeted line; messenger
// lines go to the Messenger window.
void TypedField::chat(const kitty_game_v1_ChatReceived& line)
{
    const std::string text = line.text ? line.text : "", sender = line.sender_name ? line.sender_name : "";
    switch (line.channel) {
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_FIELD:
        messaging::show_chat(line.sender_id, text, UIChatbar::WHITE, line.balloon_only);
        return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_WHISPER:
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(presentation::whisper_line(sender, line.recipient_name ? line.recipient_name : "",
                line.sender_channel_id, text), UIChatbar::BLUE);
        return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_BUDDY: messaging::show_multi_chat(0, sender, text); return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_PARTY: messaging::show_multi_chat(1, sender, text); return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_GUILD: messaging::show_multi_chat(2, sender, text); return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_ALLIANCE: messaging::show_multi_chat(3, sender, text); return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_MESSENGER: messenger_chat(sender, text); return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_SPOUSE: spouse_chat(sender, text); return;
    case kitty_game_v1_ChatChannel_CHAT_CHANNEL_PLAYER_SHOP: player_shop::chat_line(sender, text); return;
    default: messaging::show_multi_chat(-1, sender, text); return;
    }
}

void TypedField::chat_result(const kitty_game_v1_ChatResult& result)
{
    if (result.channel == kitty_game_v1_ChatChannel_CHAT_CHANNEL_SPOUSE) return spouse_result(result.outcome);
    if (result.channel == kitty_game_v1_ChatChannel_CHAT_CHANNEL_PLAYER_SHOP && result.outcome == kitty_game_v1_ChatOutcome_CHAT_OUTCOME_REJECTED)
        return messaging::show_status(Text::RED, "You can only chat inside a shop.");
    if (result.outcome != kitty_game_v1_ChatOutcome_CHAT_OUTCOME_RECIPIENT_NOT_FOUND) return;
    if (auto statusbar = UI::get().get_element<UIStatusbar>())
        statusbar->send_chatline("Unable to find " + std::string(result.target_name ? result.target_name : "") + ".", UIChatbar::RED);
}

// Prints a /find result: the map on this channel, the channel elsewhere, or not found.
void TypedField::find_result(const kitty_game_v1_FindCharacterResult& result)
{
    auto statusbar = UI::get().get_element<UIStatusbar>();
    if (!statusbar) return;
    const std::string name = result.name ? result.name : "";
    switch (result.outcome) {
    case kitty_game_v1_FindCharacterOutcome_FIND_CHARACTER_OUTCOME_SAME_CHANNEL:
        statusbar->send_chatline(presentation::find_line(name, NxHelper::Map::get_map_info_by_id(result.map_id).full_name,
            result.x, result.y), UIChatbar::YELLOW);
        return;
    case kitty_game_v1_FindCharacterOutcome_FIND_CHARACTER_OUTCOME_OTHER_CHANNEL:
        statusbar->send_chatline(name + " is in channel " + std::to_string(result.channel_id) + ".", UIChatbar::YELLOW);
        return;
    default:
        statusbar->send_chatline("Unable to find " + name + ".", UIChatbar::RED);
    }
}

// Mirrors SHOW_STATUS_INFO gains and SERVER_MESSAGE; v83 shows nothing for a full inventory.
void TypedField::notice(const kitty_game_v1_GameplayNotice& n)
{
    switch (n.which_notice) {
    case kitty_game_v1_GameplayNotice_item_quantity_tag: {
        const auto& item = n.notice.item_quantity;
        if (item.in_chat) messaging::show_item_gain_in_chat(item.item_id, item.amount);
        else messaging::show_item_gain(item.item_id, item.amount);
        break;
    }
    case kitty_game_v1_GameplayNotice_meso_change_tag:
        messaging::show_meso_gain(n.notice.meso_change.amount);
        break;
    case kitty_game_v1_GameplayNotice_experience_tag:
        messaging::show_exp_gain(n.notice.experience.white, n.notice.experience.amount, 0);
        break;
    case kitty_game_v1_GameplayNotice_server_message_tag: {
        const auto& message = n.notice.server_message;
        messaging::show_server_message(static_cast<int8_t>(message.style - 1), message.text ? message.text : "");
        break;
    }
    case kitty_game_v1_GameplayNotice_script_message_tag:
        // Progress (v83 top-center text) and status text both become status toasts.
        if (n.notice.script_message.text) messaging::show_status(Text::WHITE, n.notice.script_message.text);
        break;
    case kitty_game_v1_GameplayNotice_gachapon_tag:
        gachapon(n.notice.gachapon);
        break;
    default:
        break;
    }
}

// PLAYER_HINT speaks over the owner; TALK_GUIDE and SPAWN_GUIDE drive the guide; DISABLE_UI locks input.
void TypedField::script_hint(const kitty_game_v1_ScriptHintShown& h)
{
    auto& guide = Stage::get().get_guide();
    switch (h.which_hint) {
    case kitty_game_v1_ScriptHintShown_instruction_tag:
        // Height (5 by default) is not a pixel size; the text sets the balloon height.
        if (const auto& hint = h.hint.instruction; hint.text)
            Stage::get().get_player().speak(hint.text, static_cast<uint16_t>(hint.width));
        return;
    case kitty_game_v1_ScriptHintShown_guide_hint_id_tag: guide.hint(h.hint.guide_hint_id); return;
    case kitty_game_v1_ScriptHintShown_guide_text_tag:
        if (h.hint.guide_text) guide.talk(h.hint.guide_text);
        return;
    case kitty_game_v1_ScriptHintShown_guide_visible_tag: guide.spawn(h.hint.guide_visible); return;
    case kitty_game_v1_ScriptHintShown_ui_locked_tag:
        if (h.hint.ui_locked) UI::get().disable();
        else UI::get().enable();
        return;
    case kitty_game_v1_ScriptHintShown_portal_sound_tag: Sound(Sound::PORTAL).play(); return;
    default: return; // open_ui_id: no shipped script opens a window.
    }
}

void TypedField::pick_up(int32_t oid)
{
    if (!active_ || pickup_ || oid <= 0) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_pick_up_drop_tag;
    cmd.body.pick_up_drop.object_id = oid;
    pickup_ = send(cmd);
}

void TypedField::hit_reactor(int32_t oid, int16_t stance, int32_t skill)
{
    if (!active_ || oid <= 0 || stance < 0 || stance > 255 || skill < 0) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_hit_reactor_tag;
    cmd.body.hit_reactor = {oid, skill, static_cast<uint32_t>(stance)};
    if (const auto sequence = send(cmd)) reactor_hits_.insert(sequence);
}

// Mirrors SpawnPetHandler for each slot whose summoned pet changed.
void TypedField::apply_pets(const kitty_game_v1_FieldActor& actor)
{
    const auto id = actor.character.character_id;
    auto character = Stage::get().get_character(id);
    if (!character) return;
    auto& known = pets_[id];
    std::array<int32_t, 3> next{};
    for (pb_size_t i = 0; i < actor.pets_count; ++i) {
        const auto& pet = actor.pets[i];
        if (pet.slot > 2) continue;
        next[pet.slot] = pet.pet_id;
        if (known[pet.slot] != pet.pet_id)
            character->add_pet(static_cast<uint8_t>(pet.slot), pet.item_id, pet.name ? pet.name : "", pet.pet_id,
                               point(actor.position), 0, 0);
        if (auto look = character->get_pet(static_cast<uint8_t>(pet.slot)))
            look->set_equipment(pet.accessory_item_id, pet.label_ring, pet.quote_ring);
    }
    for (uint8_t slot = 0; slot < 3; ++slot)
        if (known[slot] && !next[slot]) character->remove_pet(slot, false);
    known = next;
    if (id == owner_) pets::summoned() = next;
}

bool TypedField::flush()
{
    if (reports_.size() >= max_reports) return samples_.size() < max_samples;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_report_movement_tag;
    auto& report = cmd.body.report_movement;
    report.report_sequence = next_report_;
    report.movement_revision = motion_revision_;
    report.samples = samples_.data();
    report.samples_count = static_cast<pb_size_t>(samples_.size());
    const auto sequence = send(cmd);
    if (!sequence) return false;
    reports_.insert(sequence);
    ++next_report_;
    samples_.clear();
    return true;
}

// Mirrors OpenNpcShopHandler; the buy limit is the stack size for rechargeable offers.
void TypedField::open_shop(const kitty_game_v1_ShopOpened& opened)
{
    auto shop = UI::get().get_element<UIShop>();
    if (!shop) return;
    shop->reset(opened.npc_template_id);
    for (pb_size_t i = 0; i < opened.offers_count; ++i) {
        const auto& offer = opened.offers[i];
        shop->add_item(offer.item_id, offer.price, offer.pitch, 0, static_cast<int16_t>(offer.max_quantity));
    }
}

void TypedField::buy(int16_t offer, int32_t item_id, int32_t quantity)
{
    if (!active_ || offer < 0 || item_id <= 0 || quantity <= 0) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_buy_shop_item_tag;
    cmd.body.buy_shop_item = {offer, item_id, quantity};
    send_operation(cmd);
}

void TypedField::sell(int16_t slot, int32_t item_id, int32_t quantity)
{
    const auto type = InventoryType::by_item_id(item_id);
    if (!active_ || slot <= 0 || quantity <= 0 || type == InventoryType::NONE || type == InventoryType::EQUIPPED) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_sell_shop_item_tag;
    cmd.body.sell_shop_item = {true, wire_slot(type, slot), item_id, quantity};
    send_operation(cmd);
}

void TypedField::recharge(int16_t slot)
{
    const auto item_id = Stage::get().get_player().get_inventory().get_item_id(InventoryType::USE, slot);
    if (!active_ || slot <= 0 || !item_id) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_recharge_shop_item_tag;
    cmd.body.recharge_shop_item = {slot, item_id};
    send(cmd);
}

void TypedField::close_shop()
{
    if (!active_) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_close_shop_tag;
    send(cmd);
}

// Replaces the storage window's slots, meso and tabs, as each v83 StorageHandler mode does.
void TypedField::show_storage(const kitty_game_v1_OwnerStorage& s)
{
    auto storage = UI::get().get_element<UIStorage>();
    if (!storage) return;
    EnumMap<InventoryType::Id, std::vector<UIStorage::ItemEntry>> items;
    for (auto& tab : stored_) tab.clear();
    for (pb_size_t i = 0; i < s.items_count; ++i) {
        const auto& entry = s.items[i];
        const auto type = inventory_type(entry.inventory_kind);
        if (type == InventoryType::NONE || type == InventoryType::EQUIPPED) continue;
        items[type].push_back({entry.item_id, entry.quantity});
        stored_[type].push_back({entry.slot, entry.item_id});
    }
    storage->set_slots(static_cast<uint8_t>(s.slots));
    storage->set_meso(s.meso);
    storage->set_items_for_all(items);
}

// Refusals show the v83 storage message; every result re-enables the UI like StorageHandler.
void TypedField::storage_result(const kitty_game_v1_StorageCommandResult& result)
{
    switch (result.reason) {
    case kitty_game_v1_StorageRejection_STORAGE_REJECTION_INVENTORY_FULL: show_storage_error(0x0A); break;
    case kitty_game_v1_StorageRejection_STORAGE_REJECTION_NOT_ENOUGH_MESO: show_storage_error(0x0B); break;
    case kitty_game_v1_StorageRejection_STORAGE_REJECTION_STORAGE_FULL: show_storage_error(0x11); break;
    default:
        if (result.has_storage) show_storage(result.storage);
    }
    UI::get().enable();
}

uint64_t TypedField::send_operation(ClientEnvelope& cmd)
{
    PB_BYTES_ARRAY_T(16) operation{};
    operation.size = 16;
    if (!active_ || !random_operation_id(operation.bytes)) return 0;
    cmd.operation_id = reinterpret_cast<pb_bytes_array_t*>(&operation);
    return send(cmd);
}

void TypedField::withdraw(InventoryType::Id tab, uint8_t index)
{
    if (tab <= InventoryType::NONE || tab >= InventoryType::EQUIPPED || index >= stored_[tab].size()) return;
    const auto stored = stored_[tab][index];
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_withdraw_storage_item_tag;
    cmd.body.withdraw_storage_item = {true, {inventory_kind(tab), stored.slot}, stored.item_id};
    send_operation(cmd);
}

void TypedField::deposit(int16_t slot, int32_t item_id, int32_t quantity)
{
    const auto type = InventoryType::by_item_id(item_id);
    if (slot <= 0 || quantity <= 0 || type == InventoryType::NONE || type == InventoryType::EQUIPPED) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_deposit_storage_item_tag;
    cmd.body.deposit_storage_item = {true, wire_slot(type, slot), item_id, quantity};
    send_operation(cmd);
}

void TypedField::transfer_meso(int32_t amount)
{
    if (amount == 0 || amount == std::numeric_limits<int32_t>::min()) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_transfer_storage_meso_tag;
    cmd.body.transfer_storage_meso.amount = amount;
    send_operation(cmd);
}

void TypedField::arrange_storage()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_arrange_storage_tag;
    send_operation(cmd);
}

void TypedField::close_storage()
{
    if (!active_) return;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_close_storage_tag;
    send(cmd);
}

int64_t TypedField::cash_id(const std::string& instance_id)
{
    const auto [it, added] = cash_ids_.try_emplace(instance_id, static_cast<int64_t>(cash_ids_.size() + 1));
    if (added) cash_instances_[it->second] = instance_id;
    return it->second;
}

// Sends a Cash Shop command and keeps the v83 text its accepted result shows.
bool TypedField::send_cash(ClientEnvelope& cmd, bool durable, std::string success)
{
    PB_BYTES_ARRAY_T(16) operation{};
    if (durable) {
        operation.size = 16;
        if (!random_operation_id(operation.bytes)) return false;
        cmd.operation_id = reinterpret_cast<pb_bytes_array_t*>(&operation);
    }
    const auto request = send(cmd);
    if (request) cash_[request] = {cmd.which_body, std::move(success)};
    return request != 0;
}

void TypedField::cash_command(ClientEnvelope& cmd, std::string success, bool durable)
{
    if (!cash_shop_ || !send_cash(cmd, durable, std::move(success)))
        CashShop::get().failed("Cash Shop could not send the request.");
}

void TypedField::enter_cash_shop()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_enter_cash_shop_tag;
    if (!active_ || cash_shop_ || !send_cash(cmd, false, {})) CashShop::get().entry_rejected();
}

// The reply is the next field snapshot; activation closes the Cash Shop.
void TypedField::leave_cash_shop()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_leave_cash_shop_tag;
    if (cash_shop_ && send_cash(cmd, false, {})) return;
    auto& shop = CashShop::get();
    shop.state = CashShop::State::OPEN;
    shop.failed("Unable to return to the channel. Please try Exit again.");
}

void TypedField::buy_cash(int32_t sn, int32_t currency, int32_t price)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_buy_cash_item_tag;
    cmd.body.buy_cash_item = {sn, cash_currency(currency), price};
    cash_command(cmd, "Purchase complete. Your items are in Cash Inventory.");
}

// v83 gifts spend NX Prepaid.
void TypedField::gift_cash(int32_t sn, const std::string& recipient, const std::string& message, int32_t price)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_gift_cash_item_tag;
    cmd.body.gift_cash_item = {sn, kitty_game_v1_CashCurrency_CASH_CURRENCY_NX_PREPAID, price,
                               const_cast<char*>(recipient.c_str()), const_cast<char*>(message.c_str())};
    cash_command(cmd, "Gift sent to " + recipient + ".");
}

void TypedField::move_cash(int64_t id, bool to_locker)
{
    const auto instance = cash_instances_.find(id);
    if (instance == cash_instances_.end()) {
        CashShop::get().failed("This item has no transferable Cash Inventory identifier.");
        return;
    }
    ClientEnvelope cmd{};
    auto* instance_id = const_cast<char*>(instance->second.c_str());
    if (to_locker) {
        cmd.which_body = kitty_game_v1_ClientEnvelope_store_cash_item_tag;
        cmd.body.store_cash_item.instance_id = instance_id;
    } else {
        cmd.which_body = kitty_game_v1_ClientEnvelope_take_cash_item_tag;
        cmd.body.take_cash_item.instance_id = instance_id;
    }
    cash_command(cmd, to_locker ? "Item moved to Cash Inventory." : "Item moved to your character's inventory.");
}

void TypedField::redeem_coupon(const std::string& code)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_redeem_cash_coupon_tag;
    cmd.body.redeem_cash_coupon.code = const_cast<char*>(code.c_str());
    cash_command(cmd, "Coupon redeemed.");
}

// Type 0 buys four storage slots, 1-4 four slots in that inventory tab.
void TypedField::expand_cash(int32_t currency, uint8_t type)
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_expand_cash_capacity_tag;
    auto& expand = cmd.body.expand_cash_capacity;
    expand.currency = cash_currency(currency);
    expand.target = type ? kitty_game_v1_CashCapacityTarget_CASH_CAPACITY_TARGET_INVENTORY
                         : kitty_game_v1_CashCapacityTarget_CASH_CAPACITY_TARGET_STORAGE;
    if (type) expand.inventory_kind = inventory_kind(static_cast<InventoryType::Id>(type));
    cash_command(cmd, type ? "Inventory expanded." : "Storage expanded.");
}

// v83 sends the wish list after the Cash Shop opens; the typed client asks for it.
void TypedField::load_cash_wishlist()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_load_cash_wish_list_tag;
    if (!send_cash(cmd, false, {})) CashShop::get().notify("The Wish List is unavailable.");
}

void TypedField::save_cash_wishlist(const std::array<int32_t, 10>& entries)
{
    std::array<int32_t, 10> serials{};
    pb_size_t count = 0;
    for (const auto sn : entries)
        if (sn) serials[count++] = sn;
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_save_cash_wish_list_tag;
    cmd.body.save_cash_wish_list = {count, serials.data()};
    cash_command(cmd, "Wish List updated.", false);
}

void TypedField::refresh_cash_balance()
{
    ClientEnvelope cmd{};
    cmd.which_body = kitty_game_v1_ClientEnvelope_refresh_cash_balance_tag;
    cash_command(cmd, {}, false);
}

// Mirrors the v83 wish list results 0x4F (load) and 0x55 (save).
bool TypedField::cash_wishlist_result(uint64_t request, const kitty_game_v1_CashWishListResult& result)
{
    const auto found = cash_.find(request);
    if (found == cash_.end()) return false;
    const auto command = std::move(found->second);
    cash_.erase(found);
    auto& shop = CashShop::get();
    const bool saving = command.body == kitty_game_v1_ClientEnvelope_save_cash_wish_list_tag;
    if (result.reason != kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_UNSPECIFIED) {
        if (saving) shop.failed(cash_shop_error(cash_error_code(result.reason)));
        else shop.notify("The Wish List is unavailable.");
        return true;
    }
    shop.wishlist.fill(0);
    std::copy_n(result.serial_numbers, std::min<size_t>(result.serial_numbers_count, shop.wishlist.size()), shop.wishlist.begin());
    if (saving) shop.succeeded(command.success);
    return true;
}

// Mirrors CashBalanceHandler; a refusal shows the v83 Cash Shop error text.
bool TypedField::cash_balance_result(uint64_t request, const kitty_game_v1_CashBalanceResult& result)
{
    if (!cash_.erase(request)) return false;
    auto& shop = CashShop::get();
    if (result.reason != kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_UNSPECIFIED || !result.has_wallet)
        shop.failed(cash_shop_error(cash_error_code(result.reason)));
    else
        shop.receive_balance({result.wallet.nx_credit, result.wallet.maple_point, result.wallet.nx_prepaid});
    return true;
}

// Presents a result with the calls of the v83 CashOperation handler; refusals show its error text.
bool TypedField::cash_result(uint64_t request, const kitty_game_v1_CashShopCommandResult& result)
{
    const auto found = cash_.find(request);
    if (found == cash_.end()) return false;
    const auto command = std::move(found->second);
    cash_.erase(found);
    auto& shop = CashShop::get();
    const bool entering = command.body == kitty_game_v1_ClientEnvelope_enter_cash_shop_tag;
    if (result.reason != kitty_game_v1_CashShopRejection_CASH_SHOP_REJECTION_UNSPECIFIED || !result.has_state) {
        if (entering) shop.entry_rejected();
        else shop.failed(cash_shop_error(cash_error_code(result.reason)));
        return true;
    }
    if (entering) {
        open_cash_shop(result.state);
        load_cash_wishlist();
        return true;
    }
    show_cash(result.state);
    auto& inventory = Stage::get().get_player().get_inventory();
    if (command.body == kitty_game_v1_ClientEnvelope_store_cash_item_tag &&
        inventory.get_cash_id(shop.pending_type, shop.pending_slot) == shop.pending_id)
        inventory.modify(shop.pending_type, shop.pending_slot, Inventory::REMOVE, 0, Inventory::MOVE_NONE);
    for (pb_size_t i = 0; i < result.placed_count; ++i) add_item(inventory, result.placed[i]);
    const auto& wallet = result.state.wallet;
    shop.succeeded(command.success, true);
    shop.receive_balance({wallet.nx_credit, wallet.maple_point, wallet.nx_prepaid});
    return true;
}

// Mirrors SetCashShopHandler and the locker, gift and balance packets that follow it.
void TypedField::open_cash_shop(const kitty_game_v1_CashShopState& s)
{
    cash_shop_ = true;
    controlled_.clear();
    mob_reports_.clear();
    samples_.clear();
    reports_.clear();
    auto& shop = CashShop::get();
    shop.opened();
    shop.modifiers.clear();
    decltype(shop.bestsellers) bestsellers{};
    const auto featured = std::min<pb_size_t>(s.featured_serial_numbers_count, 5);
    for (size_t category = 1; category < bestsellers.size(); ++category)
        for (auto& row : bestsellers[category]) std::copy_n(s.featured_serial_numbers, featured, row.begin());
    shop.bestsellers = bestsellers;
    Stage::get().clear();
    UI::get().change_state(UI::CASHSHOP);
    UI::get().enable();
    Music("BgmUI.img/CashShop").play();
    show_cash(s);
    for (pb_size_t i = 0; i < s.locker_count; ++i) {
        const auto& gift = s.locker[i];
        if (gift.gift_from && *gift.gift_from)
            shop.notify(std::string("Gift from ") + gift.gift_from + ": " + (gift.gift_message ? gift.gift_message : ""));
    }
    shop.receive_balance({s.wallet.nx_credit, s.wallet.maple_point, s.wallet.nx_prepaid});
}

// Replaces the Cash Inventory, slot counts, bag capacities and meso like the v83 locker and capacity results.
void TypedField::show_cash(const kitty_game_v1_CashShopState& s)
{
    constexpr int64_t filetime_epoch = 116444736000000000LL; // The Unix epoch in 100 ns FILETIME ticks.
    auto& shop = CashShop::get();
    std::map<int64_t, CashItem> locker;
    for (pb_size_t i = 0; i < s.locker_count; ++i) {
        const auto& entry = s.locker[i];
        CashItem item;
        item.id = cash_id(entry.instance_id ? entry.instance_id : "");
        item.item_id = entry.item_id;
        item.sn = entry.serial_number;
        item.count = static_cast<uint16_t>(entry.quantity);
        item.sender = entry.gift_from ? entry.gift_from : "";
        item.expiration = entry.expires_unix_ms > 0 ? filetime_epoch + entry.expires_unix_ms * 10000 : 0;
        locker[item.id] = std::move(item);
    }
    shop.locker = std::move(locker);
    shop.storage_slots = static_cast<uint16_t>(s.storage_slots);
    shop.character_slots = static_cast<uint16_t>(s.character_slots);
    auto& inventory = Stage::get().get_player().get_inventory();
    for (pb_size_t i = 0; i < s.inventory_capacities_count && i < 4; ++i)
        inventory.set_slotmax(static_cast<InventoryType::Id>(InventoryType::EQUIP + i), static_cast<uint8_t>(s.inventory_capacities[i]));
    inventory.set_meso(s.meso);
}
}
