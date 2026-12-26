#include "tob/GameData.h"
#include "tob/Build.h"

#include <cctype>
#include <fstream>
#include <future>
#include <regex>
#include <stdexcept>

namespace tob {

namespace {

nlohmann::json readJson(const std::string& path, bool required) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (required) throw std::runtime_error("cannot open " + path);
        return nlohmann::json::object();
    }
    // Read whole first: parsed from the stream it goes character by character through it.
    std::string text;
    in.seekg(0, std::ios::end);
    text.resize(static_cast<std::size_t>(std::max<std::streamoff>(0, in.tellg())));
    in.seekg(0);
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(in.gcount()));
    return nlohmann::json::parse(text);
}

// The game's support rules (support_rules.json, tools/scraper/support_rules.py): each skill's tags as "game_tags" and
// each support's rule as "support_rule" ({"needs", "excludes"}), read by supportFits.
void addSupportRules(nlohmann::json& skills, const nlohmann::json& rules) {
    if (!skills.is_object() || !rules.is_object()) return;
    if (const auto it = rules.find("skills"); it != rules.end() && it->is_object())
        for (const auto& [name, tags] : it->items())
            if (skills.contains(name) && tags.is_array()) skills[name]["game_tags"] = tags;
    if (const auto it = rules.find("supports"); it != rules.end() && it->is_object())
        for (const auto& [name, rule] : it->items())
            if (skills.contains(name) && rule.is_object()) skills[name]["support_rule"] = rule;
}

// Spells Spell Tangle, Manifold Entanglement and Activation Medium: Tangle name as ones they "Cannot support" (their cards;
// Lightning Storm: owner, 2026-12-26), so never Tangled, by Youga's "Tanglable" Clockwork Core either. The kinds of skill the
// cards leave out (Channeled, Terra, ...) are read from the tags.
void markUntanglable(nlohmann::json& skills) {
    for (const char* name : {"Lightning Storm", "Scorching Pulse", "Whirlwind Blade"})
        if (const auto it = skills.find(name); it != skills.end() && it->is_object()) (*it)["cannot_tangle"] = true;
}

// Skills only Synthetic Troops and Spirit Magi use (minions.json: its skill table and each troop's minion skills) are
// marked "minion_skill": the hero's skill slots never offer them (owner, 2026-12-04).
void markMinionSkills(nlohmann::json& skills, const nlohmann::json& minions) {
    if (!skills.is_object() || !minions.is_object()) return;
    auto mark = [&](const std::string& name) {
        if (const auto it = skills.find(name); it != skills.end() && it->is_object()) (*it)["minion_skill"] = true;
    };
    if (const auto it = minions.find("skills"); it != minions.end() && it->is_object())
        for (const auto& [name, card] : it->items()) mark(name);
    if (const auto it = minions.find("troops"); it != minions.end() && it->is_object())
        for (const auto& [troop, entry] : it->items())
            if (entry.is_object())
                for (const auto& name : entry.value("minion_skills", nlohmann::json::array()))
                    if (name.is_string()) mark(name.get<std::string>());
    // A Spirit Magus' skills, named on its Summon card ("Base Skill: Blazing Dance"; owner, 2026-12-04: still offered).
    // The Fire Magus card says "Rising Molten", its own card "Molten Rising" (as loadMagus reads it).
    static const std::regex kNamed(R"(^(?:Base Skill|Enhanced Skill|Empower Skill|Ultimate): (.+?)\.?$)");
    for (const auto& [summon, card] : skills.items()) {
        if (!card.is_object() || !summon.starts_with("Summon ") || !summon.ends_with(" Magus")) continue;
        for (const auto& block : card.value("description", nlohmann::json::array()))
            for (const auto& line : block.is_array() ? block : nlohmann::json::array())
                if (std::smatch m; line.is_string() && std::regex_match(line.get_ref<const std::string&>(), m, kNamed))
                    mark(m[1].str() == "Rising Molten" ? "Molten Rising" : m[1].str());
    }
    // Cards tlidb lists as active skills that the hero cannot slot (owner, 2026-12-04: Aember Rain; its card's text is the
    // troop skill Aimed Shot's).
    for (const char* name : {"Aember Rain"})
        if (const auto it = skills.find(name); it != skills.end() && it->is_object()) (*it)["not_slotted"] = true;
}

// The New God's core talents, which sit on no board: Pedigree of Gods rolls them. The Order and Chaos ones (the Realms) are
// gone from the game (owner, 2026-12-23), so only those that devour.
nlohmann::json newGodTalents(const nlohmann::json& slates) {
    nlohmann::json out = nlohmann::json::array();
    if (!slates.is_object()) return out;
    for (const auto& e : slates.value("pools", nlohmann::json::object()).value("New God", nlohmann::json::array())) {
        std::string text = e.value("text", "");
        if (e.value("kind", "") != "core" || text.find("devouring Six Gods") == std::string::npos) continue;
        if (const auto cap = text.find("(Max Active Divinity"); cap != std::string::npos) text.erase(cap);
        nlohmann::json mods = nlohmann::json::array();
        for (std::size_t a = 0; a <= text.size();) {
            const std::size_t b = std::min(text.find(" | ", a), text.size());
            mods.push_back(text.substr(a, b - a));
            a = b + 3;
        }
        out.push_back({{"name", e.value("name", "")}, {"mods", mods}});
    }
    return out;
}

} // namespace

// ASCII letters and digits, as std::isalnum / std::tolower give them in the "C" locale, without their locale lookups
// (they were a quarter of a build's load).
std::string looseKey(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (char c : name) {
        if (c >= 'A' && c <= 'Z') out += static_cast<char>(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    }
    return out;
}

void GameData::indexSkills() {
    skillIndex.clear();
    skillIndexOf = nullptr;
    skillIndexSize = 0;
    if (!skills.is_object()) return;
    // The first card in the map's order wins, as in the scan.
    for (auto it = skills.begin(); it != skills.end(); ++it) skillIndex.try_emplace(looseKey(it.key()), &it.value());
    skillIndexOf = skills.get_ptr<const nlohmann::json::object_t*>();
    skillIndexSize = skills.size();
}

GameData GameData::load(const std::string& dataDir) {
    GameData d;
    const std::string dir = dataDir + "/json/";
    // skills.json is as big as the rest together, so it is read beside it.
    auto skills = std::async(std::launch::async, [&dir] { return readJson(dir + "skills.json", true); });
    d.boards = readJson(dir + "talent_boards.json", true);
    d.traits = readJson(dir + "hero_traits.json", true);
    d.alternateYouga = readJson(dir + "alternate_spacetime_youga.json", false);
    d.keystones = readJson(dir + "keystones.json", false);
    d.moduleAffixes = readJson(dir + "module_affixes.json", false);
    d.minions = readJson(dir + "minions.json", false);
    d.pactspirits = readJson(dir + "pactspirits.json", false);
    d.fates = readJson(dir + "fates.json", false);
    d.newGodCores = newGodTalents(readJson(dir + "slates.json", false));
    const nlohmann::json supportRules = readJson(dir + "support_rules.json", false);
    d.skills = skills.get();
    // Hand-kept cards for skills tlidb has no card for (True Flame Immolation); scraped cards win.
    const nlohmann::json owner = readJson(dir + "skills_owner.json", false);
    if (owner.is_object() && d.skills.is_object())
        for (const auto& [name, card] : owner.items())
            if (!name.starts_with("_") && !d.skills.contains(name)) d.skills[name] = card;
    // Hand-kept game ids of each Synthetic Troop Module's variants (normal, Ultimate, Single-affix).
    const nlohmann::json moduleIds = readJson(dir + "module_ids_owner.json", false);
    if (moduleIds.is_object() && d.skills.is_object())
        for (const auto& [name, ids] : moduleIds.items())
            if (!name.starts_with("_") && d.skills.contains(name)) d.skills[name]["variant_ids"] = ids;
    // Hand-kept (owner, 2026-11-10): skills with no cast animation ("cast_animation": false on the card).
    const nlohmann::json animation = readJson(dir + "cast_animation_owner.json", false);
    if (animation.is_object() && d.skills.is_object())
        for (const auto& [name, has] : animation.items())
            if (!name.starts_with("_") && d.skills.contains(name) && has.is_boolean()) d.skills[name]["cast_animation"] = has;
    // Hand-kept stat corrections (owner): each value replaces the card's stat, null removes it (Blizzard has no cooldown,
    // owner 2026-12-02, though tlidb lists 2 s).
    const nlohmann::json statFixes = readJson(dir + "skill_stats_owner.json", false);
    if (statFixes.is_object() && d.skills.is_object())
        for (const auto& [name, fixes] : statFixes.items()) {
            if (name.starts_with("_") || !d.skills.contains(name) || !fixes.is_object()) continue;
            nlohmann::json& stats = d.skills[name]["stats"];
            for (const auto& [stat, value] : fixes.items()) {
                if (value.is_null()) {
                    if (stats.is_object()) stats.erase(stat);
                } else {
                    stats[stat] = value;
                }
            }
        }
    addSupportRules(d.skills, supportRules);
    if (d.skills.is_object()) markUntanglable(d.skills);
    markMinionSkills(d.skills, d.minions);
    d.indexSkills();
    return d;
}

const nlohmann::json* GameData::board(const std::string& slug) const {
    for (const auto& b : boards) {
        if (b.value("slug", "") == slug) return &b;
    }
    return nullptr;
}

const nlohmann::json* GameData::keystone(const std::string& name) const {
    if (!keystones.is_object() || name.empty() || name[0] == '_') return nullptr;
    const auto it = keystones.find(name);
    return it != keystones.end() && it->is_array() ? &*it : nullptr;
}

const nlohmann::json* GameData::coreTalent(const std::string& name) const {
    const std::string key = looseKey(name);
    for (const auto& b : boards) {
        for (const auto& c : b["core_talents"]) {
            if (looseKey(c.value("name", "")) == key) return &c;
        }
    }
    for (const auto& c : newGodCores)
        if (looseKey(c.value("name", "")) == key) return &c;
    return nullptr;
}

const nlohmann::json* GameData::skill(const std::string& name) const {
    const std::string key = looseKey(name);
    if (skillIndexOf && skills.is_object() && skills.get_ptr<const nlohmann::json::object_t*>() == skillIndexOf &&
        skills.size() == skillIndexSize) {
        const auto found = skillIndex.find(key);
        if (found != skillIndex.end()) return found->second;
    } else {
        for (auto it = skills.begin(); it != skills.end(); ++it)
            if (looseKey(it.key()) == key) return &it.value();
    }
    // A second copy of an active skill, "Thunder Spike (2)" (SkillCopies.cpp): its card.
    const std::string_view plain = baseSkillName(name);
    return plain.size() < name.size() ? skill(std::string(plain)) : nullptr;
}

const nlohmann::json* GameData::traitTree(const std::string& slug) const {
    for (const auto& t : traits) {
        if (t.value("slug", "") == slug) return &t;
    }
    return nullptr;
}

} // namespace tob
