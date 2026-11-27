#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace jrc
{
    // Character creation choices: Etc/MakeCharInfo's option ids per gender and the selected index of each.
    class CharCreateOptions
    {
    public:
        // In the appearance card's order.
        enum Category : uint8_t { SKIN, HAIR_COLOR, FACE, HAIR, TOP, BOTTOM, SHOES, WEAPON, COUNT };

        enum class NameError { NONE, EMPTY, SHORT, LONG, CHARACTERS };
        static constexpr size_t MIN_NAME_LENGTH = 4, MAX_NAME_LENGTH = 12;

        // MakeCharInfo's numbered option lists (0 face, 1 hair, 2 hair colour, 3 skin, 4 top, 5 bottom, 6 shoes,
        // 7 weapon); COUNT for other numbers.
        static Category from_info(int number);
        // Letters and digits, MIN_NAME_LENGTH to MAX_NAME_LENGTH long.
        static NameError check_name(const std::string& name);

        void add(bool female, Category category, int32_t id);

        bool is_female() const { return female; }
        // Keeps each selection, wrapped into the other gender's lists.
        void set_female(bool female);
        const std::vector<int32_t>& options(Category category) const;
        size_t selected(Category category) const { return index[category]; }
        // The selected id; 0 when the category has no options.
        int32_t id(Category category) const;
        // Moves the selection by step, wrapping at both ends.
        void cycle(Category category, int step);
        // The first option of every category.
        void reset();
        // roll(n) returns an index below n.
        void randomize(const std::function<size_t(size_t)>& roll);

    private:
        std::array<std::array<std::vector<int32_t>, COUNT>, 2> ids;
        std::array<size_t, COUNT> index{};
        bool female = false;
    };
}
