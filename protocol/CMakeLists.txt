cmake_minimum_required(VERSION 3.16)
project(KittyGameProtocol LANGUAGES C CXX)

add_library(kitty_game_protocol STATIC
    DirectSession.cpp FieldTransfer.cpp
    nanopb/pb_common.c nanopb/pb_encode.c nanopb/pb_decode.c
    generated/game.pb.c generated/session.pb.c generated/field.pb.c generated/field_state.pb.c
    generated/movement.pb.c generated/monster.pb.c generated/combat.pb.c
    generated/notice.pb.c generated/interaction.pb.c generated/owner_inventory.pb.c generated/skills.pb.c
    generated/owner_quest.pb.c
    generated/field_chat.pb.c
    generated/field_loot.pb.c
    generated/field_character_find.pb.c
    generated/combat_attack.pb.c
    generated/field_reactor.pb.c
    generated/social_party.pb.c
    generated/owner_settings.pb.c
    generated/owner_social.pb.c
    generated/npc_shop_storage.pb.c
    generated/field_minigame.pb.c
    generated/field_channel_change.pb.c
    generated/social_guild.pb.c
    generated/owner_cash_shop.pb.c
    generated/field_market.pb.c
    generated/field_trade.pb.c
    generated/social_family.pb.c
    generated/social_wedding.pb.c
    generated/owner_mail.pb.c
    generated/field_player_info.pb.c
    generated/field_seating.pb.c
    generated/owner_special_item.pb.c
    generated/owner_title.pb.c
    generated/owner_monster_book.pb.c
    generated/field_report.pb.c
    generated/field_chat_command.pb.c
    generated/field_script_hint.pb.c
    generated/field_intro_scene.pb.c
    generated/owner_cash_shop_account.pb.c
    generated/field_actions.pb.c
    generated/field_item_effect.pb.c
    generated/field_mob_skill.pb.c
    generated/field_presentation.pb.c)
target_compile_features(kitty_game_protocol PUBLIC cxx_std_17)
target_include_directories(kitty_game_protocol PUBLIC . generated nanopb)
target_compile_definitions(kitty_game_protocol PUBLIC PB_ENABLE_MALLOC PB_FIELD_32BIT PB_VALIDATE_UTF8)
if(EMSCRIPTEN)
    target_sources(kitty_game_protocol PRIVATE BrowserConnection.cpp)
    target_link_options(kitty_game_protocol INTERFACE -lwebsocket.js)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(CTest)
    if(BUILD_TESTING)
        add_executable(direct_session_test ../tests/direct_session_test.cpp)
        target_link_libraries(direct_session_test PRIVATE kitty_game_protocol)
        add_test(NAME game.direct_session COMMAND direct_session_test)
        add_executable(field_transfer_test ../tests/field_transfer_test.cpp)
        target_link_libraries(field_transfer_test PRIVATE kitty_game_protocol)
        add_test(NAME game.field_transfer COMMAND field_transfer_test)
        add_executable(field_revision_test ../tests/field_revision_test.cpp)
        target_link_libraries(field_revision_test PRIVATE kitty_game_protocol)
        add_test(NAME game.field_revision COMMAND field_revision_test)
        if(EMSCRIPTEN)
            add_executable(browser_session_test ../tests/direct_browser_test.cpp)
            target_link_libraries(browser_session_test PRIVATE kitty_game_protocol)
        endif()
    endif()
endif()
