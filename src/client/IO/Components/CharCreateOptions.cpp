#include "CharCreateOptions.h"

#include <algorithm>
#include <cctype>

namespace jrc
{
    CharCreateOptions::Category CharCreateOptions::from_info(int number)
    {
        static constexpr Category ORDER[] = {FACE, HAIR, HAIR_COLOR, SKIN, TOP, BOTTOM, SHOES, WEAPON};
        return number >= 0 && number < COUNT ? ORDER[number] : COUNT;
    }

    CharCreateOptions::NameError CharCreateOptions::check_name(const std::string& name)
    {
        if (name.empty()) return NameError::EMPTY;
        if (!std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c); }))
            return NameError::CHARACTERS;
        if (name.size() < MIN_NAME_LENGTH) return NameError::SHORT;
        if (name.size() > MAX_NAME_LENGTH) return NameError::LONG;
        return NameError::NONE;
    }

    void CharCreateOptions::add(bool f, Category category, int32_t id)
    {
        if (category < COUNT) ids[f][category].push_back(id);
    }

    void CharCreateOptions::set_female(bool f)
    {
        female = f;
        for (size_t c = 0; c < COUNT; ++c)
            index[c] = ids[female][c].empty() ? 0 : index[c] % ids[female][c].size();
    }

    const std::vector<int32_t>& CharCreateOptions::options(Category category) const
    {
        return ids[female][category];
    }

    int32_t CharCreateOptions::id(Category category) const
    {
        const auto& list = options(category);
        return list.empty() ? 0 : list[index[category]];
    }

    void CharCreateOptions::cycle(Category category, int step)
    {
        const auto size = static_cast<long>(options(category).size());
        if (size == 0) return;
        index[category] = static_cast<size_t>(((static_cast<long>(index[category]) + step) % size + size) % size);
    }

    void CharCreateOptions::reset()
    {
        index.fill(0);
    }

    void CharCreateOptions::randomize(const std::function<size_t(size_t)>& roll)
    {
        for (size_t c = 0; c < COUNT; ++c)
        {
            const size_t size = ids[female][c].size();
            index[c] = size ? std::min(roll(size), size - 1) : 0;
        }
    }
}
