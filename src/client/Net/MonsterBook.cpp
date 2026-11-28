#include "MonsterBook.h"

namespace jrc::monster_book
{
    std::string chapter_label(size_t chapter)
    {
        return chapter + 1 < CHAPTERS ? "Chapter " + std::to_string(chapter + 1) : "Special";
    }
}

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "Handlers/MessagingHandlers.h"
#include "../Character/MonsterBook.h"
#include "../Data/ItemData.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIMonsterBook.h"

namespace jrc::monster_book
{
    Monsterbook& book() { return Stage::get().get_player().get_monsterbook(); }

    uint64_t set_cover(int32_t card_id) { return game::TypedField::get().set_monster_book_cover(card_id); }

    std::string card_name(int32_t card_id)
    {
        const auto& item = ItemData::get(card_id);
        return item.is_valid() && !item.get_name().empty() ? item.get_name() : "Card " + std::to_string(card_id);
    }
}

namespace jrc::game
{
    // One cover command at a time. Only an owned card or zero is sent, so the wire never refuses the ID.
    uint64_t TypedField::set_monster_book_cover(int32_t card_id)
    {
        const auto& book = monster_book::book();
        if (!active_ || book_cover_ || card_id == book.get_cover() || (card_id && !book.get_level(card_id))) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_set_monster_book_cover_tag;
        cmd.body.set_monster_book_cover.card_id = card_id;
        book_cover_ = send(cmd);
        book_cover_card_ = card_id;
        return book_cover_;
    }

    // Replaces the book. With notify, each new or raised card prints a status line and the owner plays the card
    // effect once, as v83 SHOW_ITEM_GAIN_INCHAT mode 13. Entries outside the wire bounds are skipped.
    void TypedField::monster_book(const kitty_game_v1_OwnerMonsterBook& source, bool notify)
    {
        auto& book = monster_book::book();
        const auto previous = book.get_cards();
        const auto s = source.has_summary ? source.summary : kitty_game_v1_CharacterInfoMonsterBook{};
        book.clear();
        book.set_summary({s.level, s.normal_cards, s.special_cards, s.total_cards,
            s.cover_mob_id_available ? static_cast<int32_t>(s.cover_mob_id) : 0});
        book.set_cover(static_cast<int32_t>(s.cover_card_id));
        bool gained = false;
        for (pb_size_t i = 0; i < source.cards_count; ++i) {
            const auto& card = source.cards[i];
            if (!monster_book::is_card(card.card_id) || card.level < 1 || card.level > monster_book::MAX_LEVEL) continue;
            const auto level = static_cast<int8_t>(card.level);
            book.add_card(card.card_id, level);
            const auto old = previous.find(card.card_id);
            if (!notify || (old != previous.end() && old->second >= level)) continue;
            gained = true;
            messaging::show_status(Text::WHITE, "Monster Book: " + monster_book::card_name(card.card_id) + " (" +
                std::to_string(level) + "/" + std::to_string(monster_book::MAX_LEVEL) + ")");
        }
        if (gained) Stage::get().get_player().show_effect_id(CharEffect::MONSTER_CARD);
    }

    // The new cover arrives as OwnerMonsterBookChanged; the result only reports the outcome.
    void TypedField::monster_book_cover_result(uint64_t request, bool accepted)
    {
        if (!request || request != book_cover_) return;
        book_cover_ = 0;
        const auto text = !accepted ? std::string(monster_book::COVER_REFUSED) : book_cover_card_ ?
            "Cover set to " + monster_book::card_name(book_cover_card_) + "." : std::string("Cover cleared.");
        messaging::show_status(accepted ? Text::WHITE : Text::RED, text);
        if (auto window = UI::get().get_element<UIMonsterBook>()) window->result(text, !accepted);
    }
}
#endif
