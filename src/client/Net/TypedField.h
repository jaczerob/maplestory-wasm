#pragma once
#include "DirectSession.h"
#include "FieldRevision.h"
#include "FieldTransfer.h"
#include "MiniGame.h"
#include "TypedDialogue.h"
#include "FieldActions.h"
#include "../Configuration.h"
#include "../Character/Inventory/InventoryType.h"
#include "../Character/Buff.h"
#include "../Character/MapleStat.h"
#include "../Gameplay/Physics/PhysicsObject.h"
#include <array>
#include <deque>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace jrc { struct MountLook; }

namespace jrc::game {
// Owns the active field: snapshot activation, ordered deltas and the owner's movement reports.
class TypedField {
public:
    static TypedField& get();
    // Applies one channel event; false means the field state is unrecoverable.
    bool receive(Received event, DirectSession& session, uint8_t channel);
    // Applies events buffered while the field loads; false after a movement send failure.
    bool update();
    void clear();
    void report(const PhysicsObject& body, uint8_t state, bool facing_right, uint32_t climbable, bool underwater);
    // Requests a portal; movement pauses until the next snapshot, an in-map movement reset or a refusal.
    bool portal(const std::string& name);
    // Requests the warp at the end of the intro scene the server showed; answered like a portal.
    bool complete_intro_scene();
    // NPC conversation commands; replies carry the held dialogue and step identity.
    // Requests a basic melee attack; the server selects the action and resolves hits.
    bool melee();
    // Requests a skill attack or a basic ranged attack (skill zero); the server resolves costs and hits.
    bool attack(int32_t skill_id);
    // Held skills (Net/HeldSkills.cpp), one hold at a time. hold is true when it fired a continuous pulse whose pose
    // the caller plays; pulse_due names the continuous skill to fire this update, or zero.
    bool hold(int32_t skill_id);
    void release_hold(int32_t skill_id);
    int32_t pulse_due();
    // Requests a teleport toward the held direction (each axis -1, 0 or 1), one at a time.
    void teleport(int32_t skill_id, int32_t horizontal, int32_t vertical);
    // Reports touch damage the client predicted from one mob; PlayerHit confirms a landed hit.
    void contact(int32_t oid, int32_t mob_id, int32_t damage, bool from_left);
    // Asks the server to return the dead owner to town.
    void revive();
    // Sends key slot changes already applied by the key configuration UI.
    void change_keys(const std::vector<std::tuple<int32_t, uint8_t, int32_t>>& updates);
    // Account settings commands; replies and refusals reach the v83 settings presenters.
    void load_settings(kitty_game_v1_SettingsGroup group);
    void save_options(const GameSettings& settings);
    void save_quickslots(const std::vector<uint8_t>& keys);
    // Skill family commands; the server resolves skill levels, costs and outcomes.
    void use_skill(int32_t skill_id);
    // Point commands re-enable the UI the caller disabled once answered.
    void spend_ap(Maplestat::Id stat);
    void spend_sp(int32_t skill_id);
    // D10 owner actions (Net/TypedFieldActions.cpp). Auto-Assign answers like spend_ap; false when unsent.
    // Buff and item effect commands are never retried; owner skills and actor effects carry their outcome.
    bool auto_assign_ap(const std::vector<field_actions::Grant>& grants);
    void cancel_buff(int32_t source);
    void set_item_effect(int32_t item_id);
    void talk(int32_t oid);
    void advance(bool forward);
    void answer(bool accepted);
    void select(int32_t option);
    void number(int32_t value);
    void text(const std::string& reply);
    void cancel_dialogue();
    // Quest commands; refusals re-enable the UI like the v83 EnableActions reply.
    void start_quest(int16_t qid, int32_t npcid);
    void complete_quest(int16_t qid, int32_t npcid, int16_t selection);
    void forfeit_quest(int16_t qid);
    // Runs the quest's server script as an NPC conversation.
    void open_quest_dialogue(int16_t qid, int32_t npcid);
    // Inventory commands in client slots (EQUIPPED positive); profile patches carry the results.
    void move_item(InventoryType::Id from, int16_t source, InventoryType::Id to, int16_t destination);
    void drop_item(InventoryType::Id type, int16_t slot, int32_t quantity);
    void use_item(int16_t slot, int32_t item_id);
    // Special item commands (Net/SpecialItems.cpp). A scroll's outcome arrives as an actor effect; one catch or
    // redemption is pending at a time.
    void enhance_equipment(int16_t scroll_slot, InventoryType::Id tab, int16_t target, bool white_scroll);
    void use_catch_item(int32_t item_id, int32_t oid);
    void redeem_gacha_exp();
    void arrange(InventoryType::Id type, bool sort);
    // Chat commands; the server echoes delivered lines and refuses text the wire would reject.
    void say(const std::string& text, kitty_game_v1_ChatChannel channel = kitty_game_v1_ChatChannel_CHAT_CHANNEL_FIELD);
    void whisper(const std::string& target, const std::string& text);
    void find_character(const std::string& name);
    void express(int32_t expression);
    // Seat commands (Net/Seating.cpp), one at a time; an accepted change arrives as a movement reset.
    void sit();
    void sit_chair(int32_t item_id);
    void stand();
    // Mount commands (Net/Mounts.cpp), one at a time. dismount is false unless skill_id is the riding skill.
    bool dismount(int32_t skill_id);
    void feed_mount(int16_t slot, int32_t item_id);
    // Party commands; PartyUpdated and PartyNotice present accepted changes, refusals print the v83 status line.
    void create_party();
    void leave_party();
    void invite_party(const std::string& name);
    void answer_party(int32_t party_id, bool accept);
    void expel_party(int32_t cid);
    void make_party_leader(int32_t cid);
    // Requests one drop pickup at a time; the removal delta and profile patches carry the result.
    void pick_up(int32_t oid);
    // Pet commands (Net/Pets.cpp); actor pets, profile patches and PetActed carry the results.
    void toggle_pet(int16_t slot, int32_t item_id, bool lead);
    void set_pet_ignored_items(int32_t pet_id, const std::vector<int32_t>& item_ids);
    // One pet pickup at a time, reported from the pet's drawn pose.
    void pet_pick_up(int32_t oid, int32_t pet_id, Point<int16_t> position, uint8_t stance, uint16_t foothold);
    // Commands each summoned pet whose WZ command words match the owner's chat line.
    void command_pets(const std::string& text);
    // Requests a reactor hit; reactor_updated deltas carry the outcome.
    void hit_reactor(int32_t oid, int16_t stance, int32_t skill);
    // NPC shop commands; profile patches and owner core carry the result, refusals change nothing. Buy and sell
    // carry a fresh operation ID; none is retried.
    void buy(int16_t offer, int32_t item_id, int32_t quantity);
    void sell(int16_t slot, int32_t item_id, int32_t quantity);
    void recharge(int16_t slot);
    void close_shop();
    // Storage commands with a fresh operation ID; accepted results replace the storage window.
    void withdraw(InventoryType::Id tab, uint8_t index);
    void deposit(int16_t slot, int32_t item_id, int32_t quantity);
    void transfer_meso(int32_t amount);
    void arrange_storage();
    void close_storage();
    // Cash Shop commands; currency is the v83 selector (1, 2 or 4). Mutations carry a fresh operation ID.
    void enter_cash_shop();
    void leave_cash_shop();
    void buy_cash(int32_t sn, int32_t currency, int32_t price);
    void gift_cash(int32_t sn, const std::string& recipient, const std::string& message, int32_t price);
    void move_cash(int64_t id, bool to_locker);
    void redeem_coupon(const std::string& code);
    void expand_cash(int32_t currency, uint8_t type);
    // Wish list and balance commands carry no operation ID; zero entries are empty slots.
    void save_cash_wishlist(const std::array<int32_t, 10>& entries);
    void refresh_cash_balance();
    // Client Cash Inventory identifier of a cash item instance, the v83 cash ID role.
    int64_t cash_id(const std::string& instance_id);
    // Maple Trading System commands (Net/Market.cpp); leaving answers with the field snapshot.
    void enter_market();
    void search_market(int32_t category, int32_t page, const std::string& seller = {});
    void leave_market();
    // Sends a listing action, recorded as pending; list, buy and claim carry a fresh operation ID.
    uint64_t market(ClientEnvelope& cmd);
    // Requests a move to a 1-based channel (Net/Channel.cpp); false while one is pending or the field is inactive.
    bool change_channel(int32_t channel_id);
    // Buddy commands (Net/Buddy.cpp): the request sequence, zero when nothing was sent.
    uint64_t add_buddy(const std::string& name, const std::string& group);
    uint64_t answer_buddy(int32_t cid, bool accept);
    uint64_t delete_buddy(int32_t cid);
    // Guild commands (Net/Guild.cpp): the request sequence, zero when nothing was sent.
    uint64_t create_guild(const std::string& name);
    uint64_t invite_guild(const std::string& name);
    uint64_t answer_guild(int32_t guild_id, bool accept);
    uint64_t leave_guild();
    uint64_t expel_guild(int32_t cid);
    uint64_t rank_guild(int32_t cid, int32_t rank);
    uint64_t edit_guild(kitty_game_v1_EditGuild& edit, std::string success);
    uint64_t disband_guild();
    // A board action; refusal is its text for a refused GuildBbsResult. Empty texts present nothing on success.
    uint64_t guild_bbs(kitty_game_v1_GuildBbsCommand& command, std::string success, std::string refusal);
    // Messenger commands (Net/Messenger.cpp): the request sequence, zero when nothing was sent.
    uint64_t create_messenger();
    uint64_t invite_messenger(const std::string& name);
    uint64_t answer_messenger(int32_t room_id, bool join);
    uint64_t leave_messenger();
    // The current room's chat lines, oldest first, and a count that grows whenever they change.
    const std::deque<std::string>& messenger_lines() const { return messenger_lines_; }
    uint64_t messenger_received() const { return messenger_received_; }
    // Family commands (Net/Family.cpp): the request sequence, zero when nothing was sent.
    uint64_t create_family();
    uint64_t invite_family(const std::string& name);
    uint64_t answer_family(int32_t senior_id, bool accept);
    uint64_t leave_family();
    uint64_t set_family_precepts(const std::string& precepts);
    uint64_t use_family_entitlement(int32_t id, const std::string& target);
    uint64_t answer_family_summon(int32_t inviter_id, bool accept);
    // Character inspection and fame (Net/PlayerInfo.cpp); false when nothing was sent.
    bool request_character_info(int32_t character_id);
    bool request_own_info();
    // One fame command at a time; never to the owner.
    bool give_fame(int32_t character_id, bool raise);
    // A trade command (Net/Trade.cpp): the request sequence, zero when nothing was sent.
    uint64_t trade(kitty_game_v1_TradeCommand& command);
    // Mini-room visits from a field balloon (Net/MiniRoom.cpp), one at a time; false when nothing was sent.
    bool visit_shop(int32_t owner_id, bool merchant, const std::string& password = {});
    bool visit_mini_game(int32_t owner_id, const std::string& password = {});
    // True when a visit could be sent now.
    bool can_visit() const { return active_ && !visit_; }
    // A game room command (Net/MiniGame.cpp): the request sequence, zero when nothing was sent.
    uint64_t mini_game(kitty_game_v1_MiniGameCommand& command);
    // The room the owner sits in and a count that grows with every room change.
    const std::optional<mini_game::Room>& mini_game_state() const { return mini_game_room_; }
    uint64_t mini_game_revision() const { return mini_game_revision_; }
    int32_t owner_id() const { return owner_; }
    // Monster book cover (Net/MonsterBook.cpp): the request sequence, zero when nothing was sent.
    uint64_t set_monster_book_cover(int32_t card_id);
    // A player shop or hired merchant command (Net/PlayerShop.cpp): the request sequence, zero when nothing was sent.
    uint64_t player_shop(kitty_game_v1_PlayerShopCommand& command);
    // A mail command (Net/Mailbox.cpp): the request sequence, zero when nothing was sent.
    uint64_t mail(ClientEnvelope& cmd);
    uint64_t merchant(kitty_game_v1_MerchantCommand& command);
    // Queues a controlled mob's AI transition for the next batch.
    void report_mob(int32_t oid, const PhysicsObject& body, uint8_t pose, bool facing_right);
    // Mob skills and Body Pressure (Net/MobSkills.cpp). Attaches a skill request to the mob's queued report.
    void request_mob_skill(int32_t oid, int32_t skill_id, int32_t level);
    // Reports the owner's Body Pressure touch of a mob, at most once a second per mob.
    void body_pressure(int32_t oid, int64_t now_ms);
    // Player report (Net/Report.cpp), one at a time: the request sequence, zero when nothing was sent.
    uint64_t report_player(const std::string& name, uint32_t reason, const std::string& description);
    // GM commands (Net/GmTools.cpp), one at a time and only at gm_tools::MIN_LEVEL: the request sequence, zero when
    // nothing was sent.
    uint64_t run_admin_command(const std::string& text);
    uint64_t send_admin_chat(kitty_game_v1_AdminChatScope scope, kitty_game_v1_ServerMessageStyle style,
        const std::string& text);
    // The owner's GM level from the field snapshot, for presentation only.
    int32_t gm_level() const { return gm_level_; }
    bool active() const { return active_; }
    // The owner's character ID in the active field.
    int32_t owner() const { return owner_; }

private:
    bool apply(const ServerEnvelope& event);
    bool ready(uint64_t snapshot_id);
    void activate(FieldSnapshot snapshot);
    void populate(const kitty_game_v1_FieldSnapshot& snapshot);
    bool delta(const kitty_game_v1_FieldDelta& delta);
    bool reset(const kitty_game_v1_MovementReset& reset, uint64_t request);
    void send_release();
    void held_result(uint64_t request, const kitty_game_v1_HeldSkillResult& result);
    bool teleported(uint64_t request);
    void teleport_result(uint64_t request);
    // Shows the open dialogue page.
    void show();
    void control(const kitty_game_v1_FieldMob& mob);
    bool mob_results(uint64_t request, const kitty_game_v1_MobMovementBatchResult& result);
    bool flush_mobs();
    void damaged(const kitty_game_v1_MobDamaged& hit);
    void mob_skill_cast(const kitty_game_v1_MobSkillCast& cast);
    void mob_healed(const kitty_game_v1_MobHealed& heal);
    // Presents the owner's new ailments.
    void ailments(int32_t actor_id, const kitty_game_v1_ActorAilments& list);
    // Applies the owner's ailments to input and stats and shows the Battleship's durability (D13).
    void owner_combat(const kitty_game_v1_OwnerSkills& skills);
    void apply_controls(const kitty_game_v1_OwnerControls& controls);
    void send_inventory(ClientEnvelope& cmd, kitty_game_v1_InventoryArrangement arrangement);
    void inventory_result(uint64_t request, bool accepted);
    bool apply_skills(const kitty_game_v1_OwnerSkills& skills);
    void effect(const kitty_game_v1_ActorEffect& effect);
    // D10: true when the effect was presented (Net/TypedFieldActions.cpp: hp_recovered, monster_caught, item_effect;
    // Net/ActorStatus.cpp: ailments, combo_skill, energy_charge).
    bool field_action_effect(const kitty_game_v1_ActorEffect& effect);
    bool actor_status_effect(const kitty_game_v1_ActorEffect& effect);
    // D14 presentation (Net/TypedPresentation.cpp): guild tags, item effects, card gains, item buffs, summon hits,
    // area records and Gachapon prizes.
    bool presentation_effect(const kitty_game_v1_ActorEffect& effect);
    void show_actor_tags(const kitty_game_v1_FieldActor& actor);
    void guild_emblem(const kitty_game_v1_GuildEmblemShown& shown);
    void summon_hits(const kitty_game_v1_SummonChanged& change);
    void area_info(const kitty_game_v1_OwnerAreaInfo& records);
    void area_info_changed(const kitty_game_v1_AreaInfoChanged& changed);
    void gachapon(const kitty_game_v1_GachaponNotice& notice);
    void enhanced(int32_t actor_id, kitty_game_v1_EnhancementOutcome outcome);
    void hit(const kitty_game_v1_PlayerHit& hit);
    void summon(const kitty_game_v1_SummonChanged& change);
    // D10 actor state (Net/ActorStatus.cpp): snapshot and spawned actors' status, areas, grenades and charges.
    void show_actor_state(const kitty_game_v1_FieldActor& actor);
    void field_skill_objects(const kitty_game_v1_FieldSnapshot& field);
    void area_changed(const kitty_game_v1_PlayerAreaChanged& change);
    void projectile_changed(const kitty_game_v1_ProjectileChanged& change);
    void charged(int32_t actor_id, const kitty_game_v1_ChargedSkill& charge);
    void apply_pets(const kitty_game_v1_FieldActor& actor);
    uint64_t send_pet(ClientEnvelope& cmd);
    void pet_result(uint64_t request, bool accepted);
    void pet_acted(const kitty_game_v1_PetActed& acted);
    void flight(const kitty_game_v1_AttackFlightChanged& change);
    void revive_refused();
    void points(ClientEnvelope& cmd);
    void chat(const kitty_game_v1_ChatReceived& line);
    void chat_result(const kitty_game_v1_ChatResult& result);
    void find_result(const kitty_game_v1_FindCharacterResult& result);
    void notice(const kitty_game_v1_GameplayNotice& notice);
    void script_hint(const kitty_game_v1_ScriptHintShown& hint);
    void party(const kitty_game_v1_PartyUpdated& update);
    void party_notice(const kitty_game_v1_PartyNotice& notice);
    void party_result(kitty_game_v1_PartyOutcome outcome);
    void send_party(ClientEnvelope& cmd);
    void open_shop(const kitty_game_v1_ShopOpened& shop);
    // Sends cmd with a fresh 16-byte operation ID: the request sequence, zero when nothing was sent.
    uint64_t send_operation(ClientEnvelope& cmd);
    void show_storage(const kitty_game_v1_OwnerStorage& storage);
    void storage_result(const kitty_game_v1_StorageCommandResult& result);
    bool send_cash(ClientEnvelope& cmd, bool durable, std::string success);
    void cash_command(ClientEnvelope& cmd, std::string success, bool durable = true);
    void load_cash_wishlist();
    bool cash_wishlist_result(uint64_t request, const kitty_game_v1_CashWishListResult& result);
    bool cash_balance_result(uint64_t request, const kitty_game_v1_CashBalanceResult& result);
    bool cash_result(uint64_t request, const kitty_game_v1_CashShopCommandResult& result);
    void open_cash_shop(const kitty_game_v1_CashShopState& state);
    void show_cash(const kitty_game_v1_CashShopState& state);
    void market_result(uint64_t request, const kitty_game_v1_MarketCommandResult& result);
    void channel_rejected(kitty_game_v1_ChannelChangeRefusal reason);
    uint64_t send_buddy(ClientEnvelope& cmd);
    void buddy_result(uint64_t request, kitty_game_v1_BuddyOutcome outcome);
    struct GuildCommand { std::string accepted, refused; };
    // An empty refused text presents the outcome's refusal text.
    uint64_t send_guild(ClientEnvelope& cmd, std::string success, std::string refusal = {});
    void guild_result(uint64_t request, kitty_game_v1_GuildOutcome outcome);
    void guild_board(uint64_t request, const kitty_game_v1_GuildBbsResult& result);
    void guild_invited(bool prompt);
    void guild_notice(const kitty_game_v1_GuildNotice& notice);
    struct MessengerCommand { std::string accepted, refused; };
    uint64_t send_messenger(ClientEnvelope& cmd, MessengerCommand texts);
    void messenger_result(uint64_t request, bool accepted);
    void messenger_chat(const std::string& sender, const std::string& text);
    void messenger_synced(bool prompt);
    struct FamilyCommand { std::string accepted, refused; };
    uint64_t send_family(ClientEnvelope& cmd, FamilyCommand texts);
    void family_result(uint64_t request, kitty_game_v1_FamilyOutcome outcome);
    // The invited junior answered the owner's family invitation.
    void family_answered(const kitty_game_v1_FamilyInviteAnswered& answered);
    void family_synced(bool prompt);
    // D10 social presenters: the messenger invitee's decline (Net/Messenger.cpp), an NPC's guild ranking board
    // (Net/Guild.cpp) and a wedding ceremony step (Net/Wedding.cpp).
    void messenger_declined(const kitty_game_v1_MessengerInviteDeclined& declined);
    void guild_ranking_shown(const kitty_game_v1_GuildRankingShown& shown);
    void wedding_progressed(const kitty_game_v1_WeddingProgressed& progressed);
    static FamilyCommand entitlement_texts(int32_t id, const std::string& target);
    void spouse_chat(const std::string& sender, const std::string& text);
    void spouse_result(kitty_game_v1_ChatOutcome outcome);
    void character_info(const kitty_game_v1_CharacterInfoResult& result);
    void fame_result(const kitty_game_v1_FameResult& result);
    void trade_result(uint64_t request, kitty_game_v1_TradeCommandStatus status);
    void trade_notice(kitty_game_v1_TradeNoticeKind kind);
    bool send_visit(ClientEnvelope& cmd);
    // Ends the pending visit; a nonempty refusal is a red status line.
    void visit_result(uint64_t request, const std::string& refusal);
    // Shows, replaces or removes an owner's balloon in Stage's mini-room layer.
    void shop_balloon(const kitty_game_v1_PlayerShopBalloonChanged& change);
    void game_balloon(const kitty_game_v1_MiniGameBalloonChanged& change);
    // Sends a shop or merchant envelope and records it as pending.
    uint64_t send_shop(ClientEnvelope& cmd, pb_size_t command);
    void shop_result(uint64_t request, kitty_game_v1_PlayerShopCommandStatus status,
        const kitty_game_v1_PlayerShopCommandResult* reply = nullptr);
    void shop_changed(const kitty_game_v1_PlayerShopChanged& change);
    void mini_game_result(uint64_t request, kitty_game_v1_MiniGameCommandStatus status);
    void mini_game_changed(const kitty_game_v1_MiniGameRoomChanged& change);
    // Forgets the room and hides its window.
    void mini_game_drop();
    // box is the accepted reply's mailbox, null on refusal.
    void mail_result(uint64_t request, kitty_game_v1_MailRejection reason, const kitty_game_v1_Mailbox* box);
    void send_seat(ClientEnvelope& cmd);
    void seat_result(uint64_t request, bool accepted);
    // Shows or clears the actor's portable chair.
    void seat(const kitty_game_v1_FieldActor& actor);
    void send_mount(ClientEnvelope& cmd);
    void mount_result(uint64_t request, bool accepted);
    void send_special(ClientEnvelope& cmd);
    void special_item_result(uint64_t request, kitty_game_v1_SpecialItemOutcome outcome);
    // Shows or clears the actor's mount and morph.
    void mount(int32_t actor_id, const MountLook& ride);
    // Presents mount growth (Net/PlayerInfo.cpp).
    void mount_stats(const kitty_game_v1_ActorMountStats& stats);
    bool social_changed(const kitty_game_v1_OwnerSocial& social);
    void monster_book(const kitty_game_v1_OwnerMonsterBook& book, bool notify);
    void monster_book_cover_result(uint64_t request, bool accepted);
    void report_result(uint64_t request, kitty_game_v1_ReportOutcome outcome);
    uint64_t send_admin(ClientEnvelope& cmd, bool notice);
    void admin_result(uint64_t request, kitty_game_v1_ChatCommandOutcome outcome);
    void reply(ClientEnvelope& cmd);
    void open_dialogue(ClientEnvelope& cmd);
    void send_quest(ClientEnvelope& cmd);
    void send_settings(ClientEnvelope& cmd, kitty_game_v1_SettingsGroup group);
    bool flush();
    uint64_t send(ClientEnvelope& cmd);
    bool warp(ClientEnvelope& cmd);

    static constexpr size_t report_samples = 6, idle_flush = 4, max_samples = 32, max_reports = 4, max_buffered = 1024;
    FieldTransfer transfer_;
    DirectSession* session_ = nullptr;
    uint8_t channel_ = 0;
    FieldRevision revision_;
    uint64_t core_revision_ = 0, drop_revision_ = 0, profile_revision_ = 0, stats_revision_ = 0;
    uint64_t motion_revision_ = 0, next_report_ = 1, generation_ = 0, portal_ = 0, melee_ = 0;
    TypedDialogue dialogue_;
    uint64_t skills_revision_ = 0, points_ = 0, pickup_ = 0, attack_ = 0, revive_ = 0, channel_change_ = 0;
    uint64_t info_ = 0, fame_ = 0, seat_ = 0, visit_ = 0, mount_ = 0, special_ = 0;
    // The owner's MONSTER_RIDING buff source, or zero while not riding.
    int32_t owner_ = 0, riding_skill_ = 0;
    // The mob that last cast Seduce (MobSkill 128), which a seduced owner walks toward.
    int32_t seducer_ = 0;
    size_t idle_ = 0;
    bool active_ = false, loading_ = false, failed_ = false, entered_ = false, standing_ = false, feeding_ = false;
    bool catching_ = false;
    // The open hold: its begin and release requests, server nonce, key release and updates until the next pulse.
    struct Hold { int32_t skill = 0; uint64_t begin = 0, release = 0, nonce = 0; bool released = false; int wait = 0; };
    Hold hold_;
    // The pending teleport request and its skill.
    uint64_t teleport_ = 0;
    int32_t teleport_skill_ = 0;
    Point<int16_t> endpoint_;
    kitty_game_v1_MotionState last_state_{};
    std::unordered_set<uint64_t> reports_;
    std::vector<kitty_game_v1_MotionSample> samples_;
    std::deque<Received> buffered_;
    struct MobControl { uint64_t generation, next; };
    std::unordered_map<int32_t, MobControl> controlled_;
    std::unordered_map<int32_t, uint16_t> levels_;
    // Owner state last applied from OwnerSkills; absent entries are cleared on the next revision.
    std::unordered_set<int32_t> skill_ids_, cooldown_ids_, buff_sources_;
    std::unordered_set<Buffstat::Id> buff_stats_;
    std::vector<kitty_game_v1_MobMovementReport> mob_reports_;
    // Last Body Pressure report per mob, and the owner's ailment kinds already presented.
    std::unordered_map<int32_t, int64_t> body_pressure_;
    std::unordered_set<int32_t> ailments_;
    std::unordered_set<uint64_t> mob_batches_;
    std::unordered_map<uint64_t, kitty_game_v1_InventoryArrangement> inventory_;
    std::unordered_set<uint64_t> quests_, reactor_hits_, buddy_;
    // Pending trade commands by sequence, with the TradeCommand tag their refusal text names.
    std::unordered_map<uint64_t, pb_size_t> trade_;
    // Pending player shop and merchant commands by sequence, with the command tag their refusal text names.
    std::unordered_map<uint64_t, pb_size_t> shop_;
    // Pending mail commands by sequence, with the ClientEnvelope tag their result text names.
    std::unordered_map<uint64_t, pb_size_t> mail_;
    // Pending market listing actions by sequence, with the ClientEnvelope tag their result text names.
    std::unordered_map<uint64_t, pb_size_t> market_;
    // Pending settings requests by sequence; kept across snapshots so late replies still present.
    std::unordered_map<uint64_t, kitty_game_v1_SettingsGroup> settings_;
    // Pet IDs last shown per actor slot.
    std::unordered_map<int32_t, std::array<int32_t, 3>> pets_;
    // Pending pet commands, the ignore list changes among them, and the pending pet pickup.
    std::unordered_set<uint64_t> pet_commands_, pet_ignores_;
    uint64_t pet_pickup_ = 0;
    // Wire slot and item of each shown storage entry, per tab, from the last OwnerStorage.
    struct Stored { int32_t slot, item_id; };
    std::array<std::vector<Stored>, InventoryType::LENGTH> stored_;
    // Pending Cash Shop commands by sequence with the v83 success text; cash IDs both ways.
    struct CashCommand { pb_size_t body; std::string success; };
    std::unordered_map<uint64_t, CashCommand> cash_;
    std::unordered_map<std::string, int64_t> cash_ids_;
    std::unordered_map<int64_t, std::string> cash_instances_;
    bool cash_shop_ = false;
    // Result texts of each pending guild or board command; the guild and inviter last prompted.
    std::unordered_map<uint64_t, GuildCommand> guild_;
    std::pair<int32_t, int32_t> guild_invite_{};
    // Result texts of each pending messenger command; the room and inviter last prompted; the room's chat lines.
    std::unordered_map<uint64_t, MessengerCommand> messenger_;
    std::pair<int32_t, int32_t> messenger_invite_{};
    int32_t messenger_room_ = 0;
    std::deque<std::string> messenger_lines_;
    uint64_t messenger_received_ = 0;
    // Result texts of each pending family command; the senior and summoner last prompted.
    std::unordered_map<uint64_t, FamilyCommand> family_;
    int32_t family_invite_ = 0, family_summon_ = 0;
    // Pending game room commands by sequence with their MiniGameCommand tag; the room the owner sits in.
    std::unordered_map<uint64_t, pb_size_t> mini_game_;
    std::optional<mini_game::Room> mini_game_room_;
    uint64_t mini_game_revision_ = 0;
    // The pending cover command and the card it selects.
    uint64_t book_cover_ = 0;
    int32_t book_cover_card_ = 0;
    // The pending report and GM command, whether that command is a notice, and the owner's GM level.
    uint64_t player_report_ = 0, admin_ = 0;
    bool admin_notice_ = false;
    int32_t gm_level_ = 0;
};
}
