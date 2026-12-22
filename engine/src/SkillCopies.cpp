// The same active skill in two or more active slots (owner, 2026-12-22, GitHub issue 26: "auras can't be double equipped
// but active skills can, although something like 2 empower skills that are the same won't double apply their effects").
// The engine knows a skill by its name (the scope of its supports' lines, its level, its Full DPS part), so a copy gets a
// name of its own while a build is read: "Thunder Spike (2)". GameData::skill gives such a name its card.

#include "tob/Build.h"

#include <nlohmann/json.hpp>

namespace tob {

std::string_view baseSkillName(std::string_view name) {
    if (name.empty() || name.back() != ')') return name;
    const std::size_t open = name.rfind(" (");
    if (open == std::string_view::npos || open + 3 >= name.size()) return name;
    for (char c : name.substr(open + 2, name.size() - open - 3))
        if (c < '0' || c > '9') return name;
    return name.substr(0, open);
}

namespace {

// Something casts it: you (the slot's Hand Cast box) or a support (an Activation Medium, Preparation).
bool castAtAll(const nlohmann::json& slot) {
    if (slot.value("hand_cast", true)) return true;
    const auto supports = slot.find("supports");
    return supports != slot.end() && supports->is_array() && std::ranges::any_of(*supports, [](const nlohmann::json& s) {
        const std::string name = s.is_object() ? s.value("name", "") : "";
        return name == "Preparation" || name.starts_with("Activation Medium:");
    });
}

} // namespace

bool givesEffects(const nlohmann::json& card) {
    const auto tags = card.find("tags");
    return tags != card.end() && tags->is_array() && std::ranges::any_of(*tags, [](const nlohmann::json& t) {
        return t == "Empower" || t == "Warcry" || t == "Curse" || t == "Defensive" || t == "Elixir";
    });
}

std::vector<std::string> activeSlotNames(const nlohmann::json& skillData, const nlohmann::json& build) {
    std::vector<std::string> names;
    const auto skills = build.is_object() ? build.find("skills") : build.end();
    if (skills == build.end() || !skills->is_object()) return names;
    const auto active = skills->find("active");
    if (active == skills->end() || !active->is_array()) return names;
    // A Passive skill worked out in the main skill's place ("passive") is not a copy of a slotted one.
    for (const auto& s : *active)
        names.push_back(s.is_object() && !s.value("passive", false) ? s.value("name", "") : std::string());
    const std::string main = skills->value("main", ""), realMain = skills->value("real_main", main);
    const std::vector<std::string> given = names;
    for (std::size_t i = 0; i < given.size(); ++i) {
        const std::string& name = given[i];
        if (name.empty() || std::find(given.begin(), given.begin() + static_cast<std::ptrdiff_t>(i), name) !=
                                given.begin() + static_cast<std::ptrdiff_t>(i))
            continue;
        std::vector<std::size_t> slots;
        for (std::size_t j = i; j < given.size(); ++j)
            if (given[j] == name) slots.push_back(j);
        if (slots.size() < 2) continue;
        // The copy that keeps the plain name is the one whose effects count (LoadContext::effectsElsewhere). The main skill
        // is the first copy: its damage is worked out with its own level and supports, whatever the other copy's level.
        // Of the others, for skills that give effects, the higher level (owner, 2026-12-22), as for auras; on a tie, and
        // for the rest (Blizzard's debuff), ASSUMED: one that is cast before one that is not, then the first slot.
        std::size_t plain = slots.front();
        if (name != main && name != realMain) {
            const auto card = skillData.is_object() ? skillData.find(name) : skillData.end();
            const bool byLevel = card != skillData.end() && givesEffects(*card);
            auto better = [&](std::size_t a, std::size_t b) {
                const nlohmann::json &x = (*active)[a], &y = (*active)[b];
                if (const int lx = x.value("level", 20), ly = y.value("level", 20); byLevel && lx != ly) return lx > ly;
                return castAtAll(x) && !castAtAll(y);
            };
            for (std::size_t j : slots)
                if (better(j, plain)) plain = j;
        }
        int n = 2;
        for (std::size_t j : slots)
            if (j != plain) names[j] = name + " (" + std::to_string(n++) + ")";
    }
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i].empty() && (*active)[i].is_object()) names[i] = (*active)[i].value("name", "");
    return names;
}

const nlohmann::json* withCopiesNamed(const nlohmann::json& skillData, const nlohmann::json& build, nlohmann::json& copy) {
    const std::vector<std::string> names = activeSlotNames(skillData, build);
    bool copies = false;
    for (std::size_t i = 0; i < names.size() && !copies; ++i)
        copies = !names[i].empty() && build["skills"]["active"][i].value("name", "") != names[i];
    if (!copies) return &build;
    copy = build;
    for (std::size_t i = 0; i < names.size(); ++i)
        if (!names[i].empty()) copy["skills"]["active"][i]["name"] = names[i];
    return &copy;
}

} // namespace tob
