cmake_minimum_required(VERSION 3.21)
project(JourneyClientTests LANGUAGES C CXX)

if(EMSCRIPTEN)
    message(FATAL_ERROR "These tests use the native compiler. Build WASM with scripts/build_wasm.sh.")
endif()

enable_testing()

add_subdirectory("../protocol" game-protocol)
add_executable(direct_session_test direct_session_test.cpp)
target_link_libraries(direct_session_test PRIVATE kitty_game_protocol)
add_test(NAME unit.direct_session COMMAND direct_session_test)
add_executable(field_transfer_test field_transfer_test.cpp)
target_link_libraries(field_transfer_test PRIVATE kitty_game_protocol)
add_test(NAME unit.field_transfer COMMAND field_transfer_test)
add_executable(field_revision_test field_revision_test.cpp)
target_link_libraries(field_revision_test PRIVATE kitty_game_protocol)
add_test(NAME unit.field_revision COMMAND field_revision_test)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(TEST_ASSETS "Build tests that read the local NX assets" OFF)
option(TEST_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
get_filename_component(REPO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(TEST_ASSET_DIR "${REPO_DIR}/assets" CACHE PATH "Read-only NX asset directory")

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(doctest
    URL https://codeload.github.com/doctest/doctest/tar.gz/refs/tags/v2.4.11
    URL_HASH SHA256=632ed2c05a7f53fa961381497bf8069093f0d6628c5f26286161fbd32a560186
    # Only the header and discovery script are needed, not upstream's project.
    SOURCE_SUBDIR doctest
)
FetchContent_MakeAvailable(doctest)
add_library(doctest INTERFACE)
add_library(doctest::doctest ALIAS doctest)
target_include_directories(doctest SYSTEM INTERFACE "${doctest_SOURCE_DIR}")
include("${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake")

add_library(test_options INTERFACE)
find_package(glfw3 REQUIRED)
# Client sources speak kitty.game.v1, so every test sees the generated contract.
target_link_libraries(test_options INTERFACE glfw kitty_game_protocol)
target_include_directories(test_options INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${REPO_DIR}/src" "${REPO_DIR}/src/client/includes")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    # Match the client's existing allowances for legacy headers. Keep warnings fatal.
    target_compile_options(test_options INTERFACE -Werror -Wno-deprecated-declarations
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-narrowing> -ffunction-sections -fdata-sections
        # doctest CAPTURE takes structured bindings by reference, which GCC accepts and Clang flags as C++20.
        $<$<CXX_COMPILER_ID:Clang>:-Wno-c++20-extensions>)
    # Some production translation units contain unrelated graphics entrypoints.
    # Discard those unused functions instead of supplying fake implementations.
    if(APPLE)
        target_link_options(test_options INTERFACE -Wl,-dead_strip)
    else()
        target_link_options(test_options INTERFACE -Wl,--gc-sections)
    endif()
endif()
if(TEST_SANITIZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        message(FATAL_ERROR "TEST_SANITIZERS requires Clang or GCC")
    endif()
    target_compile_options(test_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_options INTERFACE -fsanitize=address,undefined)
endif()

add_library(test_main STATIC support/main.cpp)
target_link_libraries(test_main PUBLIC test_options doctest::doctest)

set(CLIENT "${REPO_DIR}/src/client")
add_library(test_core STATIC
    "${CLIENT}/Character/Inventory/Inventory.cpp"
    "${CLIENT}/Character/Inventory/InventoryType.cpp"
    "${CLIENT}/Character/Inventory/Equip.cpp"
    "${CLIENT}/Character/Inventory/Item.cpp"
    "${CLIENT}/Character/Job.cpp"
    "${CLIENT}/IO/UIWindow.cpp"
    "${CLIENT}/IO/Components/NpcMenu.cpp"
)
target_link_libraries(test_core PUBLIC test_options)

function(client_test name suite)
    add_executable(${name} "${name}.cpp")
    target_link_libraries(${name} PRIVATE ${ARGN} test_main test_core)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/work/${name}")
    # Each case runs in its own process; legacy client singletons cannot leak
    # state between cases, and different executables cannot collide on output.
    doctest_discover_tests(${name}
        TEST_PREFIX "${suite}.${name}."
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/work/${name}"
        PROPERTIES LABELS "${suite}" TIMEOUT 120
    )
endfunction()

client_test(reactor_test unit)
client_test(cash_shop_test unit)
client_test(pet_rules_test unit)
target_sources(pet_rules_test PRIVATE "${CLIENT}/Net/PetRules.cpp")
client_test(ui_window_test unit)
client_test(keyboard_quickslots_test unit)
target_sources(keyboard_quickslots_test PRIVATE "${CLIENT}/IO/Keyboard.cpp")
client_test(textfield_test unit)
target_sources(textfield_test PRIVATE "${CLIENT}/IO/Components/Textfield.cpp")
client_test(ui_login_order_test unit)
target_sources(ui_login_order_test PRIVATE "${CLIENT}/IO/UIStateLogin.cpp" "${CLIENT}/IO/Components/Textfield.cpp")
# The entry screens' typed login commands, recorded by a double.
add_library(test_typed_login OBJECT support/typed_login_double.cpp)
target_link_libraries(test_typed_login PUBLIC test_options)
client_test(login_flow_test unit test_typed_login)
target_sources(login_flow_test PRIVATE "${CLIENT}/Net/LoginChannels.cpp" "${CLIENT}/Configuration.cpp")
client_test(job_requirements_test unit)
client_test(npc_menu_test unit)
client_test(facing_protocol_test unit)
client_test(viewport_test unit)
client_test(input_queue_test unit)

# Boundary replacements must be linked even when callers are extracted from
# a later archive; otherwise ELF linkers can select the production backend.
add_library(test_inventory_stub OBJECT support/inventory_stub.cpp)
target_link_libraries(test_inventory_stub PUBLIC test_options)
add_library(test_hud_doubles OBJECT support/hud_doubles.cpp)
target_link_libraries(test_hud_doubles PUBLIC test_options)
set(HUD_MODEL_SOURCES "${CLIENT}/IO/Components/QuickslotModel.cpp" "${CLIENT}/IO/Components/UIStyle.cpp"
    "${CLIENT}/IO/Keyboard.cpp")
client_test(unified_hud_layout_test unit)
client_test(ui_style_test unit test_hud_doubles test_inventory_stub)
target_sources(ui_style_test PRIVATE ${HUD_MODEL_SOURCES})
client_test(quickslot_model_test unit test_hud_doubles test_inventory_stub)
target_sources(quickslot_model_test PRIVATE ${HUD_MODEL_SOURCES})
client_test(touch_controls_test unit test_hud_doubles test_inventory_stub)
target_sources(touch_controls_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/IO/UITypes/UITouchControls.cpp")
client_test(action_bar_test unit test_hud_doubles test_inventory_stub)
target_sources(action_bar_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/IO/UITypes/UIActionBar.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/MapleButton.cpp" "${CLIENT}/IO/Components/Button.cpp"
    "${CLIENT}/Character/SkillBook.cpp")
client_test(player_status_test unit test_hud_doubles test_inventory_stub)
target_sources(player_status_test PRIVATE "${CLIENT}/IO/Keyboard.cpp" "${CLIENT}/IO/UITypes/UIPlayerStatus.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp"
    "${CLIENT}/IO/Components/UIStyle.cpp" "${CLIENT}/Character/ExpTable.cpp"
    "${CLIENT}/Character/CharStats.cpp" "${CLIENT}/Character/MapleStat.cpp" "${CLIENT}/Util/Misc.cpp")
client_test(hud_buttons_test unit test_hud_doubles test_inventory_stub)
target_sources(hud_buttons_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/IO/UITypes/UIHudButtons.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/MapleButton.cpp" "${CLIENT}/IO/Components/Button.cpp")
client_test(status_toast_test unit test_hud_doubles test_inventory_stub)
target_sources(status_toast_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/IO/UITypes/UIStatusMessenger.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Button.cpp")
client_test(chat_test unit test_hud_doubles test_inventory_stub)
target_sources(chat_test PRIVATE "${CLIENT}/IO/UITypes/UIChatBar.cpp" "${CLIENT}/IO/Components/Textfield.cpp"
    "${CLIENT}/IO/Components/UIStyle.cpp" "${CLIENT}/IO/Keyboard.cpp" "${CLIENT}/IO/UIElement.cpp"
    "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Button.cpp")
client_test(render_spaces_test unit)
client_test(text_density_test unit)
client_test(camera_test unit)
target_sources(camera_test PRIVATE "${CLIENT}/Gameplay/Camera.cpp")

add_library(test_nx STATIC
    "${REPO_DIR}/src/nlnx/nx.cpp" "${REPO_DIR}/src/nlnx/node.cpp"
    "${REPO_DIR}/src/nlnx/file.cpp" "${REPO_DIR}/src/nlnx/audio.cpp"
    "${REPO_DIR}/src/nlnx/bitmap.cpp" "${CLIENT}/includes/lz4.c")
target_link_libraries(test_nx PUBLIC test_options)
client_test(nx_split_test unit test_nx)
# Entry screens: character select and creation layouts, creation options, town rotation and placement,
# map prefetch chunks, and Settings.
client_test(entry_screens_test unit test_nx)
target_sources(entry_screens_test PRIVATE "${CLIENT}/IO/Components/TownBackdrop.cpp"
    "${CLIENT}/IO/Components/MapPrefetch.cpp" "${CLIENT}/IO/Components/CharCreateOptions.cpp"
    "${CLIENT}/Configuration.cpp" "${CLIENT}/Util/Misc.cpp")
client_test(navigation_test unit test_nx)
target_sources(navigation_test PRIVATE "${CLIENT}/Gameplay/Physics/Navigation.cpp"
    "${CLIENT}/Gameplay/Physics/Physics.cpp" "${CLIENT}/Gameplay/Physics/FootholdTree.cpp"
    "${CLIENT}/Gameplay/Physics/Foothold.cpp" "${CLIENT}/Gameplay/MapleMap/MapInfo.cpp")

if(TEST_ASSETS)
    foreach(asset Character Etc Item Map Mob Npc Quest Reactor Skill String UI UI_83)
        if(NOT EXISTS "${TEST_ASSET_DIR}/shared/${asset}.meta")
            message(FATAL_ERROR "Asset tests require ${TEST_ASSET_DIR}/shared/${asset}.meta. Set TEST_ASSET_DIR to an asset root, or configure with TEST_ASSETS=OFF.")
        endif()
    endforeach()
    find_package(Freetype REQUIRED)
    add_library(test_graphics_headers INTERFACE)
    target_link_libraries(test_graphics_headers INTERFACE Freetype::Freetype)
    client_test(font_glyph_test assets test_graphics_headers)
    target_sources(font_glyph_test PRIVATE "${CLIENT}/IO/Keyboard.cpp" "${CLIENT}/Graphics/TextLayout.cpp"
        "${CLIENT}/Graphics/Text.cpp")
    target_compile_definitions(font_glyph_test PRIVATE TEST_FONT_PATH="${CLIENT}/fonts/Arial/Arial.ttf"
        TEST_BOLD_FONT_PATH="${CLIENT}/fonts/Arial/Arial-Bold.ttf")
    # The WASM GLEW shim needs native GL declarations when capturing draw calls.
    if(APPLE)
        target_compile_options(test_graphics_headers INTERFACE -include OpenGL/gl3.h)
    else()
        find_package(OpenGL REQUIRED)
        target_include_directories(test_graphics_headers INTERFACE ${OPENGL_INCLUDE_DIR})
        target_compile_options(test_graphics_headers INTERFACE -include GL/gl.h)
    endif()

    add_library(test_asset_support STATIC support/assets.cpp support/render_capture.cpp)
    target_compile_definitions(test_asset_support PRIVATE TEST_ASSET_DIR="${TEST_ASSET_DIR}")
    target_link_libraries(test_asset_support PUBLIC test_main test_nx)

    add_library(test_asset_client STATIC
        "${CLIENT}/Data/CashShopCatalog.cpp" "${CLIENT}/Data/ItemData.cpp"
        "${CLIENT}/Data/EquipData.cpp" "${CLIENT}/Data/WeaponData.cpp" "${CLIENT}/Data/QuestData.cpp"
        "${CLIENT}/Character/CharStats.cpp" "${CLIENT}/Character/MapleStat.cpp"
        "${CLIENT}/Character/QuestLog.cpp" "${CLIENT}/Character/Inventory/Weapon.cpp"
        "${CLIENT}/Character/Look/CharLook.cpp" "${CLIENT}/Character/Look/CharEquips.cpp"
        "${CLIENT}/Character/Look/Clothing.cpp" "${CLIENT}/Character/Look/Face.cpp"
        "${CLIENT}/Character/Look/Hair.cpp" "${CLIENT}/Character/Look/Body.cpp"
        "${CLIENT}/Character/Look/BodyDrawInfo.cpp" "${CLIENT}/Character/Look/Stance.cpp"
        "${CLIENT}/Gameplay/QuestConversation.cpp" "${CLIENT}/Gameplay/MapleMap/Npc.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapObject.cpp"
        "${CLIENT}/Gameplay/MapleMap/Reactor.cpp"
        "${CLIENT}/Gameplay/Physics/Foothold.cpp"
        "${CLIENT}/IO/Components/EquipInventoryLayout.cpp" "${CLIENT}/IO/Components/Icon.cpp"
        "${CLIENT}/IO/Components/Charset.cpp" "${CLIENT}/IO/Components/Button.cpp"
        "${CLIENT}/IO/Components/MapleButton.cpp" "${CLIENT}/IO/Components/TwoSpriteButton.cpp"
        "${CLIENT}/IO/Components/Slider.cpp" "${CLIENT}/IO/Components/NpcText.cpp"
        "${CLIENT}/IO/Components/QuestText.cpp" "${CLIENT}/IO/UIElement.cpp"
        "${CLIENT}/IO/UITypes/UIStatsInfo.cpp" "${CLIENT}/Net/PlayerSkills.cpp" "${CLIENT}/Net/PlayerInfo.cpp"
        "${CLIENT}/Net/FieldActions.cpp"
        "${CLIENT}/Net/SpecialItems.cpp" "${CLIENT}/Net/PetRules.cpp"
        "${CLIENT}/Graphics/Texture.cpp" "${CLIENT}/Graphics/Text.cpp"
        "${CLIENT}/Graphics/Sprite.cpp" "${CLIENT}/Graphics/Animation.cpp"
        "${CLIENT}/Util/Misc.cpp")
    target_link_libraries(test_asset_client PUBLIC test_core test_nx test_graphics_headers)

    add_library(test_texture_capture OBJECT support/texture_capture.cpp)
    target_link_libraries(test_texture_capture PUBLIC test_asset_support)

    foreach(name cash_shop_assets equip_requirements npc_buttons npc_dialog quest_ui quest_quiz)
        client_test(${name}_test assets test_asset_client test_asset_support)
    endforeach()
    foreach(name quest_rules quest_conversation npc_quest_markers)
        client_test(${name}_test assets test_inventory_stub test_asset_client test_asset_support)
    endforeach()
    foreach(name face_accessory)
        client_test(${name}_test assets test_texture_capture test_asset_client test_asset_support)
    endforeach()
    client_test(reactor_assets_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(reactor_assets_test PRIVATE "${CLIENT}/Gameplay/Spawn.cpp"
        "${CLIENT}/Gameplay/Physics/Physics.cpp" "${CLIENT}/Gameplay/Physics/FootholdTree.cpp")
    client_test(map_drops_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(map_drops_test PRIVATE "${CLIENT}/Gameplay/Spawn.cpp" "${CLIENT}/Gameplay/MapleMap/MapDrops.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapObjects.cpp" "${CLIENT}/Gameplay/MapleMap/Drop.cpp"
        "${CLIENT}/Gameplay/MapleMap/ItemDrop.cpp" "${CLIENT}/Gameplay/MapleMap/MesoDrop.cpp"
        "${CLIENT}/Gameplay/Physics/Physics.cpp" "${CLIENT}/Gameplay/Physics/FootholdTree.cpp")
    client_test(mob_animation_assets_test assets test_texture_capture test_asset_client test_asset_support)
    client_test(mob_lifecycle_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(mob_lifecycle_test PRIVATE "${CLIENT}/Gameplay/MapleMap/Mob.cpp" "${CLIENT}/Gameplay/MapleMap/MobSkillBook.cpp"
        "${CLIENT}/Gameplay/MapleMap/MobBuffs.cpp"
        "${CLIENT}/Graphics/EffectLayer.cpp" "${CLIENT}/Gameplay/Physics/Physics.cpp"
        "${CLIENT}/Gameplay/Physics/FootholdTree.cpp")
    client_test(icon_mapping_test assets test_texture_capture test_asset_client test_asset_support)
    client_test(quickslot_ui_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(quickslot_ui_test PRIVATE "${CLIENT}/IO/UITypes/UIQuickSlot.cpp" "${CLIENT}/IO/Keyboard.cpp")
    client_test(quickslot_binding_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(quickslot_binding_test PRIVATE "${CLIENT}/IO/UITypes/UIKeyConfig.cpp" "${CLIENT}/Net/AccountSettings.cpp" "${CLIENT}/IO/Keyboard.cpp" "${CLIENT}/Data/SkillData.cpp"
        "${CLIENT}/Net/PetRules.cpp")
    client_test(mob_foothold_assets_test assets test_asset_client test_asset_support)
    client_test(autobattle_test assets test_texture_capture test_asset_client test_asset_support)
    file(GLOB AUTOBATTLE_COMBAT_SOURCES "${CLIENT}/Gameplay/Combat/*.cpp")
    target_sources(autobattle_test PRIVATE ${AUTOBATTLE_COMBAT_SOURCES}
        "${CLIENT}/Gameplay/AutoBattle.cpp" "${CLIENT}/Gameplay/Physics/Navigation.cpp"
        "${CLIENT}/Gameplay/Physics/Physics.cpp" "${CLIENT}/Gameplay/Physics/FootholdTree.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapInfo.cpp" "${CLIENT}/Gameplay/MapleMap/MapMobs.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapObjects.cpp" "${CLIENT}/Gameplay/MapleMap/MapChars.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapReactors.cpp" "${CLIENT}/Gameplay/MapleMap/Mob.cpp"
        "${CLIENT}/Gameplay/MapleMap/MobSkillBook.cpp" "${CLIENT}/Gameplay/MapleMap/MobBuffs.cpp" "${CLIENT}/Gameplay/Spawn.cpp"
        "${CLIENT}/Character/Player.cpp" "${CLIENT}/Character/PlayerStates.cpp" "${CLIENT}/Character/Char.cpp"
        "${CLIENT}/Character/Chair.cpp" "${CLIENT}/Character/Mount.cpp" "${CLIENT}/Character/Morph.cpp"
        "${CLIENT}/Character/OtherChar.cpp" "${CLIENT}/Character/SkillBook.cpp"
        "${CLIENT}/Character/MonsterBook.cpp" "${CLIENT}/Character/CharEffect.cpp" "${CLIENT}/IO/Components/GuildMark.cpp"
        "${CLIENT}/Character/ActiveBuffs.cpp" "${CLIENT}/Character/PassiveBuffs.cpp" "${CLIENT}/Character/Buff.cpp"
        "${CLIENT}/Character/Look/Afterimage.cpp" "${CLIENT}/Character/Look/PetLook.cpp"
        "${CLIENT}/Graphics/EffectLayer.cpp" "${CLIENT}/Graphics/Geometry.cpp"
        "${CLIENT}/IO/Components/ChatBalloon.cpp" "${CLIENT}/IO/Components/Charset.cpp"
        "${CLIENT}/IO/Keyboard.cpp" "${CLIENT}/Data/SkillData.cpp" "${CLIENT}/Data/BulletData.cpp"
        "${CLIENT}/Configuration.cpp" "${CLIENT}/IO/Components/MapleFrame.cpp")
    target_sources(mob_foothold_assets_test PRIVATE "${CLIENT}/Gameplay/Physics/Physics.cpp" "${CLIENT}/Gameplay/Physics/FootholdTree.cpp")
    add_library(test_rgba_stub OBJECT support/rgba_stub.cpp)
    target_link_libraries(test_rgba_stub PUBLIC test_options)
    client_test(hud_menu_test assets test_texture_capture test_asset_client test_asset_support test_rgba_stub)
    target_sources(hud_menu_test PRIVATE "${CLIENT}/IO/Components/UIStyle.cpp")
    target_sources(hud_menu_test PRIVATE "${CLIENT}/IO/UITypes/UIHudMenus.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp"
        "${CLIENT}/IO/UITypes/UIChannel.cpp" "${CLIENT}/IO/UITypes/UIGmTools.cpp")
    target_sources(hud_menu_test PRIVATE "${CLIENT}/IO/UITypes/UIGameOptions.cpp" "${CLIENT}/Net/AccountSettings.cpp")
    target_sources(hud_menu_test PRIVATE "${CLIENT}/IO/UITypes/UIMiniMap.cpp")
    target_sources(hud_menu_test PRIVATE "${CLIENT}/IO/UITypes/UIQuestTracker.cpp")
    target_sources(hud_menu_test PRIVATE "${CLIENT}/IO/Components/AreaButton.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapObjects.cpp")
    target_sources(hud_menu_test PRIVATE "${CLIENT}/Net/PlayerCombat.cpp")
    target_sources(hud_menu_test PRIVATE "${CLIENT}/Configuration.cpp" "${CLIENT}/IO/Components/Textfield.cpp")
    client_test(npc_chat_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(npc_chat_test PRIVATE "${CLIENT}/IO/Components/Textfield.cpp")
    target_sources(npc_chat_test PRIVATE "${CLIENT}/IO/UITypes/UINpcTalk.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapNpcs.cpp" "${CLIENT}/Gameplay/MapleMap/MapObjects.cpp")
    client_test(login_layout_test assets test_typed_login test_texture_capture test_asset_client test_asset_support test_rgba_stub)
    target_sources(login_layout_test PRIVATE
        "${CLIENT}/Configuration.cpp" "${CLIENT}/Graphics/Geometry.cpp"
        "${CLIENT}/IO/Components/Textfield.cpp"
        "${CLIENT}/IO/UITypes/UILogin.cpp" "${CLIENT}/IO/UITypes/UILoginWait.cpp"
        "${CLIENT}/IO/Components/TownBackdrop.cpp" "${CLIENT}/IO/Components/MapPrefetch.cpp"
        "${CLIENT}/IO/UITypes/UILoginNotice.cpp" "${CLIENT}/IO/UITypes/UISoftKey.cpp"
        "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
        "${CLIENT}/IO/Components/UIStyle.cpp" "${CLIENT}/IO/Components/UIIcons.cpp"
        "${CLIENT}/IO/Components/KeyboardBar.cpp")
    client_test(edge_hud_test assets test_texture_capture test_asset_client test_asset_support test_rgba_stub)
    target_sources(edge_hud_test PRIVATE
        "${CLIENT}/IO/UITypes/UIBuffList.cpp" "${CLIENT}/IO/Components/UIStyle.cpp"
        "${CLIENT}/Data/SkillData.cpp")
    client_test(tooltip_layout_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(tooltip_layout_test PRIVATE
        "${CLIENT}/IO/Components/TextTooltip.cpp" "${CLIENT}/IO/Components/MapTooltip.cpp"
        "${CLIENT}/IO/Components/ItemTooltip.cpp"
        "${CLIENT}/IO/Components/SkillTooltip.cpp" "${CLIENT}/IO/Components/MapleFrame.cpp"
        "${CLIENT}/Graphics/Geometry.cpp" "${CLIENT}/Data/SkillData.cpp")
    client_test(shop_layout_test assets test_texture_capture test_asset_client test_asset_support)
    client_test(npc_shop_storage_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(npc_shop_storage_test PRIVATE
        "${CLIENT}/Graphics/Geometry.cpp"
        "${CLIENT}/IO/Components/AreaButton.cpp"
        "${CLIENT}/IO/Components/Textfield.cpp"
        "${CLIENT}/IO/UITypes/UINotice.cpp"
        "${CLIENT}/IO/UITypes/UIShop.cpp"
        "${CLIENT}/IO/UITypes/UIStorage.cpp"
        "${CLIENT}/IO/Components/BagPane.cpp")
    target_sources(shop_layout_test PRIVATE
        "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Textfield.cpp"
        "${CLIENT}/Graphics/Geometry.cpp" "${CLIENT}/IO/UITypes/UICashShopDialog.cpp")
    client_test(character_layout_test assets test_typed_login test_texture_capture test_asset_client test_asset_support test_rgba_stub)
    target_sources(character_layout_test PRIVATE
        "${CLIENT}/Configuration.cpp" "${CLIENT}/Graphics/Geometry.cpp"
        "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Nametag.cpp"
        "${CLIENT}/IO/Components/Textfield.cpp"
        "${CLIENT}/IO/UITypes/UICharSelect.cpp" "${CLIENT}/IO/UITypes/UICharCreation.cpp"
        "${CLIENT}/IO/Components/CharCreateOptions.cpp" "${CLIENT}/IO/Components/KeyboardBar.cpp"
        "${CLIENT}/IO/UITypes/UISoftKey.cpp" "${CLIENT}/IO/UITypes/UILoginNotice.cpp"
        "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/Net/LoginChannels.cpp"
        "${CLIENT}/IO/Components/TownBackdrop.cpp" "${CLIENT}/IO/Components/MapPrefetch.cpp"
        "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/PanelControls.cpp"
        "${CLIENT}/IO/Components/UIStyle.cpp" "${CLIENT}/IO/Components/UIIcons.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapBackgrounds.cpp" "${CLIENT}/Gameplay/MapleMap/MapTilesObjs.cpp"
        "${CLIENT}/Gameplay/MapleMap/Tile.cpp" "${CLIENT}/Gameplay/MapleMap/Obj.cpp")
endif()

# Slice 6a: panel shell, Menu grid, and the first shell adopters.
client_test(panel_shell_test unit test_hud_doubles test_inventory_stub)
target_sources(panel_shell_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")
if(TEST_ASSETS)
    target_sources(hud_menu_test PRIVATE "${CLIENT}/IO/Components/PanelShell.cpp"
        "${CLIENT}/IO/Components/ActionButton.cpp" "${CLIENT}/IO/UITypes/UIQuickSlot.cpp")
    target_sources(quickslot_ui_test PRIVATE "${CLIENT}/IO/Components/PanelShell.cpp"
        "${CLIENT}/IO/Components/UIStyle.cpp")
endif()

# Visual polish: code-drawn glyphs for round HUD and menu buttons.
set(UI_ICONS_SOURCE "${CLIENT}/IO/Components/UIIcons.cpp")
client_test(ui_icons_test unit test_hud_doubles test_inventory_stub)
target_sources(ui_icons_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/IO/Components/Button.cpp")
foreach(name touch_controls_test action_bar_test hud_buttons_test chat_test)
    target_sources(${name} PRIVATE ${UI_ICONS_SOURCE})
endforeach()
target_sources(action_bar_test PRIVATE "${CLIENT}/IO/Components/PanelControls.cpp")
target_sources(hud_buttons_test PRIVATE "${CLIENT}/IO/Components/PanelControls.cpp")
if(TEST_ASSETS)
    target_sources(hud_menu_test PRIVATE ${UI_ICONS_SOURCE})
endif()

# Slice 6b: Character (stats, equipment) and Inventory panels on the shell.
if(TEST_ASSETS)
    add_library(test_panel_doubles OBJECT support/panel_doubles.cpp)
    target_link_libraries(test_panel_doubles PUBLIC test_asset_support test_graphics_headers)
    set(PANEL_SHELL_SOURCES "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/UIStyle.cpp"
        "${CLIENT}/IO/Components/ActionButton.cpp" "${CLIENT}/Graphics/Geometry.cpp")
    foreach(name character_stats item_inventory)
        client_test(${name}_test assets test_core test_panel_doubles test_texture_capture test_asset_client test_asset_support)
        target_sources(${name}_test PRIVATE ${PANEL_SHELL_SOURCES})
    endforeach()
    target_sources(character_stats_test PRIVATE "${CLIENT}/IO/Components/PanelControls.cpp")
    target_sources(item_inventory_test PRIVATE "${CLIENT}/IO/UITypes/UIItemInventory.cpp"
        "${CLIENT}/IO/UITypes/UIEquipInventory.cpp" "${CLIENT}/IO/Components/ItemCard.cpp"
        "${CLIENT}/IO/Components/PanelControls.cpp"
        "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp")
endif()

# Skills and Key Config panels.
if(TEST_ASSETS)
    client_test(skill_key_panels_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(skill_key_panels_test PRIVATE
        "${CLIENT}/IO/UITypes/UISkillBook.cpp" "${CLIENT}/IO/UITypes/UIKeyConfig.cpp" "${CLIENT}/Net/KeyBindings.cpp"
        "${CLIENT}/Net/PetRules.cpp"
        "${CLIENT}/Net/AccountSettings.cpp"
        "${CLIENT}/IO/UITypes/UIQuickSlot.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp"
        "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/UIStyle.cpp"
        "${CLIENT}/IO/Components/ActionButton.cpp"
        "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/Keyboard.cpp"
        "${CLIENT}/Data/SkillData.cpp" "${CLIENT}/Data/JobData.cpp" "${CLIENT}/Character/SkillBook.cpp"
        "${CLIENT}/IO/Components/PanelList.cpp" "${CLIENT}/IO/Components/PanelControls.cpp"
        "${CLIENT}/IO/Components/QuickslotModel.cpp")
endif()

# Slice 7: shop, storage, NPC dialogue, and notices. The shell's close button is a UIIcons glyph.
target_sources(panel_shell_test PRIVATE ${UI_ICONS_SOURCE})

# Channel selector: the panel with a channel::change double, and the refusal texts from the contract.
client_test(channel_selector_test unit test_hud_doubles test_inventory_stub)
target_sources(channel_selector_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/IO/UITypes/UIChannel.cpp"
    "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Chairs: the seat seam's envelopes and results against a TypedField send double, and actor chairs.
client_test(chair_test unit)
target_sources(chair_test PRIVATE "${CLIENT}/Net/Seating.cpp")

# Held skills and teleport: hold, pulse, release and teleport envelopes and their results against a
# TypedField send double.
client_test(held_skill_test unit)
target_sources(held_skill_test PRIVATE "${CLIENT}/Net/HeldSkills.cpp")

# Mob skills: the WZ skill book and the AI's choice, the skill request on a queued mob report, Body Pressure
# touches and their throttle, and cast, heal and owner ailment presenters, against a TypedField send double.
client_test(mob_skill_test unit test_nx)
target_sources(mob_skill_test PRIVATE "${CLIENT}/Net/MobSkills.cpp" "${CLIENT}/Gameplay/MapleMap/MobSkillBook.cpp")
client_test(combat_status_test unit test_nx)
target_sources(combat_status_test PRIVATE "${CLIENT}/Net/CombatStatus.cpp" "${CLIENT}/Gameplay/MapleMap/MobBuffs.cpp"
    "${CLIENT}/Gameplay/MapleMap/MobSkillBook.cpp")

# Mounts and morphs: the mount seam's envelopes and results against a TypedField send double, actor
# mounts, and the mount and morph art read from a synthetic NX tree.
client_test(mount_test unit test_nx)
target_sources(mount_test PRIVATE "${CLIENT}/Net/Mounts.cpp" "${CLIENT}/Net/InventoryCommands.cpp"
    "${CLIENT}/Character/Mount.cpp" "${CLIENT}/Character/Morph.cpp" "${CLIENT}/Character/Look/Stance.cpp")

# Appearance style menus: option order, duplicates, skin names and the ID fallback.
client_test(dialogue_style_test unit test_nx)
target_sources(dialogue_style_test PRIVATE "${CLIENT}/Net/DialogueStyle.cpp")

# Held NPC dialogue: a rejected reply shows the open page again; stale rejections show nothing.
client_test(typed_dialogue_test unit)
target_sources(typed_dialogue_test PRIVATE "${CLIENT}/Net/TypedDialogue.cpp" "${CLIENT}/Net/SocialState.cpp")

# Special items, against a TypedField send double: catch-item routing and target choice, the White
# Scroll question and scroll envelopes, stored EXP redemption, and catch and redeem results.
client_test(special_items_test unit test_hud_doubles test_inventory_stub)
target_sources(special_items_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/SpecialItems.cpp"
    "${CLIENT}/Net/InventoryCommands.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp"
    "${CLIENT}/IO/Components/Button.cpp")
# D10 owner actions: Auto-Assign, buff cancel and item effect envelopes against a TypedField send double, the
# heal, catch and item effect presenters, and the Aran combo counter.
client_test(field_actions_test unit test_hud_doubles test_inventory_stub)
target_sources(field_actions_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/Net/FieldActions.cpp"
    "${CLIENT}/Net/TypedFieldActions.cpp" "${CLIENT}/Gameplay/ComboCounter.cpp")
if(TEST_ASSETS)
    client_test(field_action_assets_test assets test_asset_support)
    target_sources(field_action_assets_test PRIVATE "${CLIENT}/Character/CharEffect.cpp")
endif()

# D14 field presentation: whisper, find, Gachapon and card text, and the TypedField glue for guild tags,
# item effects, monster cards, script item buffs, summon hits, area records and Gachapon tooltips.
client_test(field_presentation_test unit test_hud_doubles test_inventory_stub)
target_sources(field_presentation_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/Net/FieldPresentation.cpp"
    "${CLIENT}/Net/TypedPresentation.cpp")

# Catch item data read from a synthetic Item tree.
client_test(catch_info_test unit test_nx)
target_sources(catch_info_test PRIVATE "${CLIENT}/Net/CatchInfo.cpp")

# Mini-room balloons: the code-drawn balloon, the field layer's presence, updates, removal and hit tests,
# the balloon events, and the visit seam's envelopes and refusals against a TypedField send double.
client_test(mini_room_balloon_test unit test_hud_doubles test_inventory_stub)
target_sources(mini_room_balloon_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/MiniRoom.cpp"
    "${CLIENT}/Gameplay/MapleMap/MapMiniRooms.cpp" "${CLIENT}/IO/Components/MiniRoomBalloon.cpp")

# Omok and Match Cards: the game room model, the seam's envelopes and results against a TypedField send
# double, the room events, the create and password prompts (UIEnterText), both boards and the room window.
client_test(mini_game_test unit test_hud_doubles test_inventory_stub)
target_sources(mini_game_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/MiniGame.cpp"
    "${CLIENT}/Net/MiniRoom.cpp" "${CLIENT}/Gameplay/MapleMap/MapMiniRooms.cpp" "${CLIENT}/IO/Components/MiniRoomBalloon.cpp"
    "${CLIENT}/IO/UITypes/UIMiniGame.cpp" "${CLIENT}/IO/Components/OmokBoard.cpp"
    "${CLIENT}/IO/Components/MatchCardBoard.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp"
    "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/PanelControls.cpp"
    "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Script guide (F09.1): the guide badge, talk and hint lifetimes, and the chat balloon wrap width.
client_test(script_guide_test unit test_hud_doubles test_inventory_stub)
target_sources(script_guide_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/Gameplay/ScriptGuide.cpp"
    "${CLIENT}/IO/Components/ChatBalloon.cpp" "${CLIENT}/IO/Components/MapleFrame.cpp")

# Field event presenters (F17): the event clock, falling weather sprites, and music paths.
client_test(field_events_test unit test_hud_doubles test_inventory_stub)
target_sources(field_events_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/Gameplay/EventClock.cpp"
    "${CLIENT}/Gameplay/MapleMap/MapWeather.cpp")


# Buddy list: the social model, the buddy seam's envelopes against a TypedField send double, the
# panel, and the chat bar's Buddy tab.
client_test(buddy_list_test unit test_hud_doubles test_inventory_stub)
target_sources(buddy_list_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/SocialState.cpp"
    "${CLIENT}/Net/Buddy.cpp" "${CLIENT}/Net/Chat.cpp" "${CLIENT}/Net/Party.cpp" "${CLIENT}/IO/UITypes/UIBuddyList.cpp"
    "${CLIENT}/IO/UITypes/UIChatBar.cpp" "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/Textfield.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Button.cpp")


# Player menu and character info window: other-character hit tests, the menu, the window, and their
# field commands through a doubled send. The window's game data and looks are doubled.
add_library(test_char_info_data OBJECT support/char_info_data_stub.cpp)
target_link_libraries(test_char_info_data PUBLIC test_options)
set(PLAYER_INFO_SOURCES ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/IO/UITypes/UIPlayerMenu.cpp"
    "${CLIENT}/IO/UITypes/UICharInfo.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/Net/PlayerInfo.cpp"
    "${CLIENT}/IO/UITypes/UIReport.cpp" "${CLIENT}/Net/Report.cpp"
    "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/Components/Textfield.cpp")
client_test(player_menu_test unit test_hud_doubles test_inventory_stub test_char_info_data)
target_sources(player_menu_test PRIVATE ${PLAYER_INFO_SOURCES} "${CLIENT}/Gameplay/MapleMap/MapObjects.cpp"
    "${CLIENT}/Gameplay/MapleMap/MapObject.cpp")

# Guild roster: the guild section of the social model, the rank rules, the guild seam's envelopes and
# results against a TypedField send double, the invitation dialog, the panel, and the chat bar's Guild tab.
set(GUILD_PANEL_SOURCES "${CLIENT}/IO/UITypes/UIGuild.cpp" "${CLIENT}/IO/UITypes/UIGuildMembers.cpp"
    "${CLIENT}/IO/UITypes/UIGuildBoard.cpp" "${CLIENT}/IO/UITypes/UIGuildSettings.cpp"
    "${CLIENT}/IO/UITypes/UIGuildRanking.cpp" "${CLIENT}/IO/Components/GuildMark.cpp"
    "${CLIENT}/IO/Components/PanelList.cpp")
client_test(guild_roster_test unit test_hud_doubles)
target_sources(guild_roster_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/SocialState.cpp"
    "${CLIENT}/Net/Guild.cpp" "${CLIENT}/Net/Chat.cpp" "${CLIENT}/Net/Party.cpp" ${GUILD_PANEL_SOURCES}
    "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/UITypes/UIChatBar.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp"
    "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Guild settings and board: the settings and board envelopes against a TypedField send double, their
# results, the stored board, the emblem steps, and the panel's Board and Settings tabs by rank.
client_test(guild_board_test unit test_hud_doubles)
target_sources(guild_board_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/SocialState.cpp"
    "${CLIENT}/Net/Guild.cpp" "${CLIENT}/Net/Chat.cpp" "${CLIENT}/Net/Party.cpp" ${GUILD_PANEL_SOURCES}
    "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/UITypes/UIChatBar.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp"
    "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Report and GM tools: the report dialog and the GM panel, their seams' envelopes and gates against a
# TypedField send double, and every result and refusal they present.
client_test(report_gm_tools_test unit test_hud_doubles test_inventory_stub)
target_sources(report_gm_tools_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/Report.cpp"
    "${CLIENT}/Net/GmTools.cpp" "${CLIENT}/IO/UITypes/UIReport.cpp" "${CLIENT}/IO/UITypes/UIGmTools.cpp"
    "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp"
    "${CLIENT}/IO/Components/Button.cpp")

# Messenger: the messenger section of the social model, the seam's envelopes and results against a
# TypedField send double, the invitation dialog, the room's chat log and the window.
client_test(messenger_test unit test_hud_doubles test_inventory_stub test_char_info_data)
target_sources(messenger_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/SocialState.cpp"
    "${CLIENT}/Net/Appearance.cpp" "${CLIENT}/Net/Messenger.cpp" "${CLIENT}/IO/UITypes/UIMessenger.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp"
    "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/PanelControls.cpp"
    "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Family: the family and marriage sections of the social model, the relation, seat and entitlement rules,
# the family seam's envelopes and results against a TypedField send double, the invitation and summon dialogs, the
# window's Chart and Entitlements tabs with their dialogs, and spouse chat through the chat bar.
client_test(family_test unit test_hud_doubles test_inventory_stub)
target_sources(family_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/SocialState.cpp"
    "${CLIENT}/Net/Family.cpp" "${CLIENT}/Net/Chat.cpp" "${CLIENT}/Net/Party.cpp" "${CLIENT}/IO/UITypes/UIFamily.cpp"
    "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/UITypes/UIChatBar.cpp" "${CLIENT}/IO/Components/PanelList.cpp"
    "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/PanelControls.cpp"
    "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/AreaButton.cpp"
    "${CLIENT}/IO/Components/Button.cpp")

# Monster book: the book model, the seam's book apply, card notices and cover command against a
# TypedField send double, and the window.
client_test(monster_book_test unit test_hud_doubles test_inventory_stub test_char_info_data)
target_sources(monster_book_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Character/MonsterBook.cpp"
    "${CLIENT}/Net/MonsterBook.cpp" "${CLIENT}/IO/UITypes/UIMonsterBook.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")


client_test(char_info_test unit test_hud_doubles test_inventory_stub test_char_info_data)
target_sources(char_info_test PRIVATE ${PLAYER_INFO_SOURCES})

# Trade window: the trade seam's envelopes against a TypedField send double, the invitation prompt,
# the window, and the shared Bag pane over a real inventory.
client_test(trade_window_test unit test_hud_doubles test_inventory_stub)
target_sources(trade_window_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/SocialState.cpp"
    "${CLIENT}/Net/Trade.cpp" "${CLIENT}/IO/UITypes/UITrade.cpp" "${CLIENT}/IO/Components/BagPane.cpp"
    "${CLIENT}/IO/Components/PanelList.cpp" "${CLIENT}/IO/Components/PanelControls.cpp"
    "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/Textfield.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Player shop room: the shop seam's envelopes and results against a TypedField send double, the title
# dialog, and the room panel for its owner and visitors beside the shared Bag pane.
client_test(player_shop_room_test unit test_hud_doubles test_inventory_stub test_char_info_data)
target_sources(player_shop_room_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/PlayerShop.cpp"
    "${CLIENT}/Net/Appearance.cpp"
    "${CLIENT}/IO/UITypes/UIPlayerShop.cpp" "${CLIENT}/IO/UITypes/UIMerchantCollection.cpp"
    "${CLIENT}/IO/Components/BagPane.cpp" "${CLIENT}/IO/Components/PanelList.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Duey mailbox: the mail seam's envelopes, fees and results against a TypedField send double, arrival
# notices, and the mailbox window's Received and Send tabs beside the shared Bag pane.
client_test(mailbox_test unit test_hud_doubles test_inventory_stub)
target_sources(mailbox_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/Mailbox.cpp"
    "${CLIENT}/IO/UITypes/UIMailbox.cpp" "${CLIENT}/IO/Components/BagPane.cpp" "${CLIENT}/IO/Components/PanelList.cpp"
    "${CLIENT}/IO/Components/PanelControls.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Market listing actions: list, cancel, buy, claim and seller search envelopes against a TypedField send
# double, their result texts, and the MTS window's row actions, dialogs and Sell view beside the shared Bag pane.
client_test(market_test unit test_hud_doubles test_inventory_stub)
target_sources(market_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/Net/Market.cpp"
    "${CLIENT}/IO/UITypes/UIMTS.cpp" "${CLIENT}/IO/UITypes/UICashShopDialog.cpp" "${CLIENT}/IO/Components/BagPane.cpp"
    "${CLIENT}/IO/Components/PanelList.cpp" "${CLIENT}/IO/Components/PanelControls.cpp"
    "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/Textfield.cpp" "${CLIENT}/IO/UIElement.cpp"
    "${CLIENT}/IO/Components/Button.cpp" "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/MapleButton.cpp")
if(TEST_ASSETS)
    foreach(name quickslot_ui_test character_stats_test item_inventory_test skill_key_panels_test)
        target_sources(${name} PRIVATE ${UI_ICONS_SOURCE})
    endforeach()
    set(SLICE7_STYLE_SOURCES "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/UIStyle.cpp"
        ${UI_ICONS_SOURCE})
    target_link_libraries(npc_shop_storage_test PRIVATE test_panel_doubles)
    target_sources(npc_shop_storage_test PRIVATE ${SLICE7_STYLE_SOURCES} "${CLIENT}/IO/Components/PanelList.cpp")
    target_link_libraries(npc_chat_test PRIVATE test_rgba_stub)
    target_sources(npc_chat_test PRIVATE ${SLICE7_STYLE_SOURCES})
endif()

# Quest log, World map, and Party panels on the shell.
if(TEST_ASSETS)
    client_test(quest_map_party_panels_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(quest_map_party_panels_test PRIVATE
        "${CLIENT}/IO/UITypes/UIQuestLog.cpp" "${CLIENT}/IO/UITypes/UIWorldMap.cpp"
        "${CLIENT}/IO/UITypes/UIParty.cpp" "${CLIENT}/IO/UITypes/UINotice.cpp"
        "${CLIENT}/IO/Components/PanelShell.cpp" "${CLIENT}/IO/Components/UIStyle.cpp"
        "${CLIENT}/IO/Components/UIIcons.cpp" "${CLIENT}/IO/Components/ActionButton.cpp"
        "${CLIENT}/IO/Components/AreaButton.cpp" "${CLIENT}/IO/Components/Textfield.cpp"
        "${CLIENT}/IO/Keyboard.cpp")
endif()

# Unified UI foundation: text centring, window frame, and the small window controls.
client_test(text_fit_test unit test_hud_doubles test_inventory_stub)
target_sources(text_fit_test PRIVATE ${HUD_MODEL_SOURCES})
client_test(panel_controls_test unit test_hud_doubles test_inventory_stub)
target_sources(panel_controls_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE}
    "${CLIENT}/IO/Components/PanelControls.cpp")

# Unified HUD: party button and menu, auto-battle button.
client_test(hud_party_autobattle_test unit test_hud_doubles test_inventory_stub)
target_sources(hud_party_autobattle_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE}
    "${CLIENT}/IO/UITypes/UIPartyButton.cpp" "${CLIENT}/IO/UITypes/UIAutoBattleButton.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Cursor routing: one hover sound per button entry, and a press that closes a window reaches nothing beneath it.
client_test(cursor_router_test unit test_hud_doubles test_inventory_stub)
target_sources(cursor_router_test PRIVATE ${HUD_MODEL_SOURCES} ${UI_ICONS_SOURCE} "${CLIENT}/IO/CursorRouter.cpp"
    "${CLIENT}/IO/UITypes/UIHudButtons.cpp" "${CLIENT}/IO/Components/PanelShell.cpp"
    "${CLIENT}/IO/UIElement.cpp" "${CLIENT}/IO/Components/Button.cpp")

# Unified UI R2c: dialogs, Options, Quests, World map, Party, Shop, and Storage use the small controls; Key Config
# opens Options sections.
if(TEST_ASSETS)
    foreach(name hud_menu_test npc_shop_storage_test item_inventory_test skill_key_panels_test
        quest_map_party_panels_test)
        target_sources(${name} PRIVATE "${CLIENT}/IO/Components/PanelControls.cpp")
    endforeach()
    target_sources(quest_map_party_panels_test PRIVATE "${CLIENT}/IO/Components/PanelList.cpp")
    target_sources(skill_key_panels_test PRIVATE "${CLIENT}/IO/UITypes/UIGameOptions.cpp" "${CLIENT}/Configuration.cpp")
endif()

# D10 social presenters: the wire appearance to client look, wedding ceremony lines against a status bar double,
# and (with assets) the GuildMark.img art the emblem component loads.
client_test(social_presenters_test unit test_hud_doubles test_inventory_stub)
target_sources(social_presenters_test PRIVATE ${HUD_MODEL_SOURCES} "${CLIENT}/Net/Appearance.cpp" "${CLIENT}/Net/Wedding.cpp")
if(TEST_ASSETS)
    client_test(guild_mark_assets_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(guild_mark_assets_test PRIVATE "${CLIENT}/IO/Components/GuildMark.cpp")
endif()

# D10 actor state: other actors' ailments, combo orbs, energy charge and held charges, every summon's poses,
# ground areas and grenades, each from its real Skill.wz art.
if(TEST_ASSETS)
    client_test(actor_state_test assets test_texture_capture test_asset_client test_asset_support)
    target_sources(actor_state_test PRIVATE "${CLIENT}/Character/ActorAuras.cpp" "${CLIENT}/Data/SkillData.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapSummons.cpp" "${CLIENT}/Gameplay/MapleMap/MapAreas.cpp"
        "${CLIENT}/Gameplay/MapleMap/MapGrenades.cpp" "${CLIENT}/Net/ActorStatePresenters.cpp")
    target_sources(autobattle_test PRIVATE "${CLIENT}/Character/ActorAuras.cpp")
endif()
