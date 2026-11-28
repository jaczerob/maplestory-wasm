#include "Morph.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

namespace jrc
{
    Morph::Morph(int32_t morph_id) : id(morph_id)
    {
        const nl::node art = nl::nx::morph[image(morph_id)];
        for (const Stance::Id s : STANCES)
            if (nl::node src = art[action(s)]) actions.emplace(s, src);
    }

    void Morph::set_stance(Stance::Id next)
    {
        if (!actions.count(next)) next = Stance::STAND1;
        if (next == stance) return;
        stance = next;
        if (auto found = actions.find(stance); found != actions.end()) found->second.reset();
    }

    void Morph::update()
    {
        if (auto found = actions.find(stance); found != actions.end()) found->second.update();
    }

    void Morph::draw(const DrawArgument& args, float alpha) const
    {
        if (auto found = actions.find(stance); found != actions.end()) found->second.draw(args, alpha);
    }

    std::string Morph::image(int32_t morph_id)
    {
        const std::string digits = std::to_string(morph_id);
        return std::string(digits.size() < 4 ? 4 - digits.size() : 0, '0') + digits + ".img";
    }

    std::string Morph::action(Stance::Id stance)
    {
        switch (stance)
        {
        case Stance::STAND1: return "stand";
        case Stance::WALK1: return "walk";
        default: return Stance::names[stance];
        }
    }
}
