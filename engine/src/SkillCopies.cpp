// The same active skill in two or more active slots (owner, 2026-12-22, GitHub issue 26: "auras can't be double equipped
// but active skills can, although something like 2 empower skills that are the same won't double apply their effects").
// The engine knows a skill by its name (the scope of its supports' lines, its level, its Full DPS part), so a copy gets a
// name of its own while a build is read: "Thunder Spike (2)". GameData::skill gives such a name its card.
// What a skill gives applies once: of two copies of an Empower Skill, Warcry, Curse, Defensive or Elixir skill the one
// with the stronger effect counts, for the whole fight (owner, 2026-12-22: "Have the stronger effect apply"; "i'd lean to
// having only 1 copy count"). Our reading of stronger: the higher average, its lines x their effect bonuses x its uptime.

#include "CalcContext.h"
#include "LoadContext.h"
#include "tob/Build.h"
#include "tob/GameData.h"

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
        // The copy that keeps the plain name: the main skill's own (its damage is worked out under that name), else the one
        // whose effects count. withCopiesNamed weighs copies that differ; on a tie the higher level, and then, as for the
        // rest (Blizzard's debuff), ASSUMED: one that is cast before one that is not, then the first slot.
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

namespace {

// A copy's effects as they reach you or the enemy, averaged over time: each line's size with its effect bonuses and its
// uptime, by stat (a line for each enemy or stack counts at one: the same for either copy). Nothing for a copy that nothing
// casts. ASSUMED: an event Activation Medium fires whenever the skill is ready.
std::map<std::string, double> averageEffects(const BuildState& state, const std::vector<Mod>& elixirMods, const std::string& name) {
    double curseShare = 1.0;
    for (const BuildState::CurseTiming& t : state.curseTimings)
        if (t.name == name) {
            const calc::CurseTimes times = calc::curseTimes(state, t);
            const double renewed = std::max({times.cooldown, times.prepare, times.every});
            if (times.lasts > 0.0 && renewed > 0.0) curseShare = std::min(1.0, times.lasts / renewed);
        }
    std::map<std::string, double> out;
    const EvalContext ctx{0, 0, &state.config, "", nullptr};
    auto add = [&](const Mod& m, double value) { out[m.stat + "|" + m.group] += std::abs(value); };
    for (const Mod& m : state.mods.mods()) {
        if (m.source == "Empower: " + name || m.source == "Warcry: " + name || m.source == "Defensive: " + name)
            add(m, m.value * state.mods.effectScale(m, ctx));
        else if (m.source == "Skill: " + name && m.effectStat == "CurseEffect")
            add(m, m.value * state.mods.effectScale(m, ctx) * curseShare);
    }
    for (const Mod& m : elixirMods)
        if (m.source == "Elixir: " + name) add(m, m.value);
    return out;
}

// How much stronger `a` is than `b`: each line's difference as a share of the larger one, so that no line's unit counts for
// more than another's.
double strongerBy(const std::map<std::string, double>& a, const std::map<std::string, double>& b) {
    double total = 0.0;
    std::set<std::string> stats;
    for (const auto* side : {&a, &b})
        for (const auto& [stat, value] : *side) stats.insert(stat);
    for (const std::string& stat : stats) {
        const double x = a.contains(stat) ? a.at(stat) : 0.0, y = b.contains(stat) ? b.at(stat) : 0.0;
        if (std::max(x, y) > 0.0) total += (x - y) / std::max(x, y);
    }
    return total;
}

} // namespace

const nlohmann::json* withCopiesNamed(const GameData& data, const nlohmann::json& build, nlohmann::json& copy) {
    std::vector<std::string> names = activeSlotNames(data.skills, build);
    bool copies = false;
    for (std::size_t i = 0; i < names.size() && !copies; ++i)
        copies = !names[i].empty() && build["skills"]["active"][i].value("name", "") != names[i];
    if (!copies) return &build;
    copy = build;
    for (std::size_t i = 0; i < names.size(); ++i)
        if (!names[i].empty()) copy["skills"]["active"][i]["name"] = names[i];

    // The copies of each skill that gives effects, the plain-named one first.
    std::map<std::string, std::vector<std::size_t>> groups;
    bool differ = false;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::string base(baseSkillName(names[i]));
        if (base == names[i]) continue;
        const nlohmann::json* card = data.skill(base);
        if (!card || !givesEffects(*card)) continue;
        std::vector<std::size_t>& slots = groups[base];
        if (slots.empty()) slots.push_back(static_cast<std::size_t>(std::ranges::find(names, base) - names.begin()));
        slots.push_back(i);
        nlohmann::json x = build["skills"]["active"][slots.front()], y = build["skills"]["active"][i];
        for (nlohmann::json* slot : {&x, &y}) slot->erase("full_dps");
        differ = differ || x != y;
    }
    if (groups.empty()) return &copy;
    std::map<std::string, std::size_t> counts;
    for (const auto& [base, slots] : groups) counts[base] = slots.front();
    if (differ) {
        // One more load with every copy giving its effects, each under a name nothing else has.
        nlohmann::json trial = copy;
        trial["skills"]["all_copies"] = true;
        auto trialName = [](const std::string& base, std::size_t slot) { return base + " (" + std::to_string(100 + slot) + ")"; };
        for (const auto& [base, slots] : groups)
            for (std::size_t i : slots) {
                trial["skills"]["active"][i]["name"] = trialName(base, i);
                if (names[i] == trial["skills"].value("real_main", trial["skills"].value("main", "")))
                    trial["skills"]["real_main"] = trialName(base, i);   // "Main Skill is supported by ..." stays its own
            }
        BuildState state;
        load::LoadContext(data, trial, state).run();
        Config cfg = state.config;
        Breakdown unused;
        const std::vector<Mod> elixirMods = calc::elixirEffects(state, cfg, unused);
        for (const auto& [base, slots] : groups) {
            auto best = averageEffects(state, elixirMods, trialName(base, slots.front()));
            for (std::size_t i : slots) {
                auto effects = averageEffects(state, elixirMods, trialName(base, i));
                if (strongerBy(effects, best) <= 1e-9) continue;
                counts[base] = i;
                best = std::move(effects);
            }
        }
    }
    const nlohmann::json& skills = build["skills"];
    for (const auto& [base, winner] : counts) {
        // The main skill keeps its name; else the copy that counts takes the plain one.
        if (base != skills.value("main", "") && base != skills.value("real_main", ""))
            std::swap(names[winner], names[groups[base].front()]);
        copy["skills"]["effects_from"][base] = names[winner];
    }
    for (std::size_t i = 0; i < names.size(); ++i)
        if (!names[i].empty()) copy["skills"]["active"][i]["name"] = names[i];
    return &copy;
}

} // namespace tob
