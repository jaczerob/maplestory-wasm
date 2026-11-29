#include <doctest/doctest.h>

#include "client/Net/TypedDialogue.h"

#include <cstring>
#include <string>
#include <utility>

using jrc::game::TypedDialogue;
using Rejection = TypedDialogue::Rejection;

namespace
{
    // A decoded menu page; text points at the caller's buffer, like a prompt inside a received envelope.
    kitty_game_v1_DialoguePrompt menu(uint64_t id, uint64_t step, char* text)
    {
        kitty_game_v1_DialoguePrompt prompt{};
        prompt.dialogue_id = id;
        prompt.step_revision = step;
        prompt.npc_template_id = 9010000;
        prompt.show_speaker = true;
        prompt.text = text;
        prompt.which_kind = kitty_game_v1_DialoguePrompt_menu_tag;
        return prompt;
    }

    kitty_game_v1_DialoguePrompt text_page(uint64_t id, uint64_t step, char* text, bool previous, bool next)
    {
        auto prompt = menu(id, step, text);
        prompt.which_kind = kitty_game_v1_DialoguePrompt_text_prompt_tag;
        prompt.kind.text_prompt = {previous, next};
        return prompt;
    }
}

TEST_CASE("a rejected reply shows the same open page again and the next answer carries its identity")
{
    char text[] = "Where to?\r\n#L0#Henesys#l\r\n#L1#Ellinia#l";
    TypedDialogue dialogue;
    REQUIRE(dialogue.open(menu(7, 3, text)));
    dialogue.sent(11, false);

    REQUIRE(dialogue.rejected(11) == Rejection::Show);
    const auto& page = dialogue.prompt();
    CHECK(page.dialogue_id == 7);
    CHECK(page.step_revision == 3);
    CHECK(page.npc_template_id == 9010000);
    CHECK(page.show_speaker);
    CHECK(page.which_kind == kitty_game_v1_DialoguePrompt_menu_tag);
    CHECK(std::string(page.text) == text);
    CHECK(dialogue.id() == 7);
    CHECK(dialogue.step() == 3);

    // The answer after the rejection is accepted: the server moves to the next page.
    dialogue.sent(12, false);
    char next[] = "Off you go.";
    REQUIRE(dialogue.open(text_page(7, 4, next, true, false)));
    CHECK(dialogue.step() == 4);
    CHECK(dialogue.prompt().kind.text_prompt.previous);
    CHECK_FALSE(dialogue.prompt().kind.text_prompt.next);
    CHECK(dialogue.rejected(12) == Rejection::None);
}

TEST_CASE("End Chat answered by DialogueClosed after a rejection frees the next talk")
{
    char text[] = "Are you sure?";
    TypedDialogue dialogue;
    REQUIRE(dialogue.open(text_page(7, 3, text, false, true)));
    dialogue.sent(11, false);
    REQUIRE(dialogue.rejected(11) == Rejection::Show);

    dialogue.sent(12, true); // CancelDialogue{7, 3}
    CHECK(dialogue.id() == 7);
    CHECK(dialogue.step() == 3);
    REQUIRE(dialogue.close(7));
    CHECK(dialogue.id() == 0);
    CHECK(dialogue.rejected(12) == Rejection::None);

    char other[] = "Hello.";
    REQUIRE(dialogue.open(text_page(8, 1, other, false, false)));
    CHECK(dialogue.id() == 8);
}

TEST_CASE("a rejection that does not answer the pending reply shows nothing")
{
    char text[] = "Pick one.";
    TypedDialogue dialogue;

    SUBCASE("no conversation is open")
    {
        dialogue.sent(11, false);
        CHECK(dialogue.rejected(11) == Rejection::None);
        CHECK(dialogue.id() == 0);
    }
    SUBCASE("no reply was sent")
    {
        REQUIRE(dialogue.open(menu(7, 3, text)));
        CHECK(dialogue.rejected(0) == Rejection::None);
        CHECK(dialogue.rejected(11) == Rejection::None);
    }
    SUBCASE("another request")
    {
        REQUIRE(dialogue.open(menu(7, 3, text)));
        dialogue.sent(11, false);
        CHECK(dialogue.rejected(10) == Rejection::None);
        CHECK(dialogue.rejected(12) == Rejection::None);
        CHECK(dialogue.rejected(11) == Rejection::Show);
    }
    SUBCASE("a repeated rejection")
    {
        REQUIRE(dialogue.open(menu(7, 3, text)));
        dialogue.sent(11, false);
        REQUIRE(dialogue.rejected(11) == Rejection::Show);
        CHECK(dialogue.rejected(11) == Rejection::None);
    }
    SUBCASE("the old conversation closed")
    {
        REQUIRE(dialogue.open(menu(7, 3, text)));
        dialogue.sent(11, false);
        REQUIRE(dialogue.close(7));
        CHECK(dialogue.rejected(11) == Rejection::None);
        CHECK(dialogue.id() == 0);
    }
    SUBCASE("a newer conversation opened")
    {
        REQUIRE(dialogue.open(menu(7, 3, text)));
        dialogue.sent(11, false);
        char other[] = "Hello.";
        REQUIRE(dialogue.open(text_page(8, 1, other, false, true)));
        CHECK(dialogue.rejected(11) == Rejection::None);
        CHECK(dialogue.id() == 8);
        CHECK(dialogue.step() == 1);
        CHECK(std::string(dialogue.prompt().text) == "Hello.");
    }
    SUBCASE("the field was left")
    {
        REQUIRE(dialogue.open(menu(7, 3, text)));
        dialogue.sent(11, false);
        dialogue.reset();
        CHECK(dialogue.rejected(11) == Rejection::None);
        CHECK(dialogue.id() == 0);
    }
}

TEST_CASE("a rejected End Chat closes the conversation so another NPC can open one")
{
    char text[] = "Are you sure?";
    TypedDialogue dialogue;
    REQUIRE(dialogue.open(text_page(7, 3, text, false, true)));

    SUBCASE("End Chat on the open page")
    {
        dialogue.sent(12, true);
        REQUIRE(dialogue.rejected(12) == Rejection::Close);
    }
    SUBCASE("End Chat after a rejected answer, as when the server lost the conversation")
    {
        dialogue.sent(11, false);
        REQUIRE(dialogue.rejected(11) == Rejection::Show);
        CHECK(dialogue.id() == 7);
        dialogue.sent(12, true);
        REQUIRE(dialogue.rejected(12) == Rejection::Close);
    }
    SUBCASE("End Chat replacing an unanswered reply")
    {
        dialogue.sent(11, false);
        dialogue.sent(12, true);
        CHECK(dialogue.rejected(11) == Rejection::None);
        REQUIRE(dialogue.rejected(12) == Rejection::Close);
    }

    CHECK(dialogue.id() == 0);
    CHECK(dialogue.step() == 0);
    CHECK(dialogue.rejected(11) == Rejection::None);
    CHECK(dialogue.rejected(12) == Rejection::None);
    CHECK_FALSE(dialogue.close(7));

    char other[] = "Hello.";
    REQUIRE(dialogue.open(text_page(8, 1, other, false, false)));
    CHECK(dialogue.id() == 8);
    CHECK(std::string(dialogue.prompt().text) == "Hello.");
}

TEST_CASE("a rejected answer other than End Chat keeps the page")
{
    char text[] = "Where to?\r\n#L0#Henesys#l";
    TypedDialogue dialogue;
    REQUIRE(dialogue.open(menu(7, 3, text)));

    SUBCASE("a single answer")
    {
        dialogue.sent(11, false);
        CHECK(dialogue.rejected(11) == Rejection::Show);
    }
    SUBCASE("an answer replacing an unanswered End Chat")
    {
        dialogue.sent(10, true);
        dialogue.sent(11, false);
        CHECK(dialogue.rejected(10) == Rejection::None);
        CHECK(dialogue.rejected(11) == Rejection::Show);
    }
    SUBCASE("repeated rejected answers")
    {
        for (uint64_t request = 11; request < 15; ++request) {
            dialogue.sent(request, false);
            CHECK(dialogue.rejected(request) == Rejection::Show);
        }
    }
    CHECK(dialogue.id() == 7);
    CHECK(dialogue.step() == 3);
    CHECK(std::string(dialogue.prompt().text) == text);
}

TEST_CASE("a rejection that does not answer the pending End Chat keeps the page")
{
    char text[] = "Pick one.";
    TypedDialogue dialogue;
    REQUIRE(dialogue.open(menu(7, 3, text)));
    dialogue.sent(11, true);

    SUBCASE("another request")
    {
        CHECK(dialogue.rejected(0) == Rejection::None);
        CHECK(dialogue.rejected(10) == Rejection::None);
        CHECK(dialogue.rejected(12) == Rejection::None);
        CHECK(dialogue.id() == 7);
        CHECK(dialogue.rejected(11) == Rejection::Close);
    }
    SUBCASE("the conversation closed first")
    {
        REQUIRE(dialogue.close(7));
        CHECK(dialogue.rejected(11) == Rejection::None);
    }
    SUBCASE("a newer page of the conversation opened")
    {
        char next[] = "Next.";
        REQUIRE(dialogue.open(text_page(7, 4, next, true, false)));
        CHECK(dialogue.rejected(11) == Rejection::None);
        CHECK(dialogue.id() == 7);
        CHECK(dialogue.step() == 4);
    }
    SUBCASE("a newer conversation opened")
    {
        char other[] = "Hello.";
        REQUIRE(dialogue.open(text_page(8, 1, other, false, true)));
        CHECK(dialogue.rejected(11) == Rejection::None);
        CHECK(dialogue.id() == 8);
    }
    SUBCASE("the field was left")
    {
        dialogue.reset();
        CHECK(dialogue.rejected(11) == Rejection::None);
        CHECK(dialogue.id() == 0);
    }
}

TEST_CASE("closing another or no conversation keeps the open page")
{
    char text[] = "Pick one.";
    TypedDialogue dialogue;
    CHECK_FALSE(dialogue.close(0));
    REQUIRE(dialogue.open(menu(7, 3, text)));
    dialogue.sent(11, false);
    CHECK_FALSE(dialogue.close(6));
    CHECK_FALSE(dialogue.close(0));
    CHECK(dialogue.id() == 7);
    CHECK(dialogue.rejected(11) == Rejection::Show);
}

TEST_CASE("the held page outlives the received envelope")
{
    char text[] = "Original";
    TypedDialogue dialogue;
    REQUIRE(dialogue.open(menu(7, 3, text)));
    std::strcpy(text, "Replaced");
    CHECK(std::string(dialogue.prompt().text) == "Original");
    CHECK(dialogue.prompt().text != text);

    // Moving hands the copy over, as TypedField::clear does.
    TypedDialogue moved;
    moved = std::move(dialogue);
    CHECK(moved.id() == 7);
    CHECK(std::string(moved.prompt().text) == "Original");
    CHECK(dialogue.id() == 0);
}

TEST_CASE("only an appearance style page answers with a style selection")
{
    char text[] = "Choose a style.";
    int32_t styles[] = {30000, 30030};
    auto prompt = menu(7, 3, text);
    TypedDialogue dialogue;
    REQUIRE(dialogue.open(prompt));
    CHECK_FALSE(dialogue.style());

    prompt.which_kind = kitty_game_v1_DialoguePrompt_appearance_style_tag;
    prompt.kind.appearance_style = {};
    prompt.kind.appearance_style.target = kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_HAIR;
    prompt.kind.appearance_style.style_ids = styles;
    prompt.kind.appearance_style.style_ids_count = 2;
    REQUIRE(dialogue.open(prompt));
    CHECK(dialogue.style());
    REQUIRE(dialogue.prompt().kind.appearance_style.style_ids_count == 2);
    CHECK(dialogue.prompt().kind.appearance_style.style_ids[1] == 30030);
    CHECK(dialogue.prompt().kind.appearance_style.style_ids != styles);

    dialogue.reset();
    CHECK_FALSE(dialogue.style());
}
