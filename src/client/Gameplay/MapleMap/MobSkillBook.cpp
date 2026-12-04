#include "MobSkillBook.h"

#include "nlnx/nx.hpp"

#include <chrono>
#include <string>

namespace jrc::mob_skills
{
    nl::node level_node(int32_t id, int32_t level)
    {
        return nl::nx::skill["MobSkill.img"][std::to_string(id)]["level"][std::to_string(level)];
    }

    std::vector<Skill> load(nl::node info)
    {
        std::vector<Skill> skills;
        for (auto entry : info["skill"]) {
            Skill skill;
            skill.id = entry["skill"].get_integer();
            skill.level = entry["level"].get_integer();
            skill.action = entry["action"].get_integer(1);
            const auto data = level_node(skill.id, skill.level);
            if (!data) continue;
            skill.interval_ms = static_cast<int32_t>(data["interval"].get_integer()) * 1000;
            skill.hp = data["hp"].get_integer(100);
            skills.push_back(skill);
        }
        return skills;
    }

    int choose(const std::vector<Skill>& skills, int64_t now_ms, int hp_percent, const std::function<size_t(size_t)>& pick)
    {
        std::vector<int> ready;
        for (size_t i = 0; i < skills.size(); ++i)
            if (skills[i].ready_at <= now_ms && hp_percent <= skills[i].hp) ready.push_back(static_cast<int>(i));
        return ready.empty() ? -1 : ready[pick(ready.size())];
    }

    int64_t now_ms()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
}
