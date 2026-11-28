#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace jrc
{
    class Monsterbook;
}

namespace jrc::monster_book
{
    // The monster book window exists on the typed wire only; the v83 build hides its Menu tile.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
#else
    inline constexpr bool SUPPORTED = false;
#endif
    // Copies that fill a card.
    inline constexpr int8_t MAX_LEVEL = 5;
    // Chapters as UIWindow.img/MonsterBook/LeftTab: 2380xxx-2387xxx by monster level, then the special cards.
    inline constexpr size_t CHAPTERS = 9;
    inline constexpr const char* COVER_REFUSED = "The cover could not be changed.";
    inline constexpr const char* COVER_UNSENT = "The cover cannot be changed right now.";

    // Monster card items, 238xxxx.
    constexpr bool is_card(int32_t id) { return id / 10000 == 238; }
    // A card's chapter, its thousands digit; 2388xxx and above are special, as the server counts them.
    constexpr size_t chapter(int32_t card_id) { return std::min<size_t>((card_id - 2380000) / 1000, CHAPTERS - 1); }
    // "Chapter N", or "Special" for the last.
    std::string chapter_label(size_t chapter);

#ifdef KITTY_TYPED_GAME
    // The owner's book, filled from the field snapshot and OwnerMonsterBookChanged.
    Monsterbook& book();
    // Sends SetMonsterBookCover for an owned card other than the cover, or zero to clear one: the request sequence,
    // zero when nothing was sent. MonsterBookCoverResult prints a status line and reaches UIMonsterBook::result.
    uint64_t set_cover(int32_t card_id);
    // The card's item name, or "Card <id>".
    std::string card_name(int32_t card_id);
#endif
}
