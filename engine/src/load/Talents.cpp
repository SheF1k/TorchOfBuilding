// Talent trees.
// Steps of LoadContext::run (Build.cpp), in its order; LoadContext.h holds what they share.

#include "LoadContext.h"

namespace tob::load {

namespace {

// Thea's Prophecy of Revelation: "Replaces some Talents on the No. 4 activated Talent Panel (only supports panels belonging
// to the God of Might, Goddess of Knowledge, or Goddess of Hunting) with Blessing-related Talents". The 4th page (as the
// Talents tab orders them) takes each Legendary Medium node's alternate version where it has one (tlidb's tree pages:
// talent_boards.json "prophecy_mods"; only those gods' profession trees have them); the rest of the page is as usual
// (owner, 2026-11-10).
bool prophecyOfRevelation(const nlohmann::json& build) {
    const nlohmann::json traits = build.value("traits", nlohmann::json::object());
    for (const auto& n : traits.value("nodes", nlohmann::json::array()))
        if (n.value("name", "") == "Prophecy of Revelation") return true;
    return false;
}

// A core talent mutation's text: "-5% Elemental Resistance | Mutated Core Talents no longer replace the original talent,
// but add the following to the Core Talent in the current Talent Panel: [Spell Ripple] <effect> | <effect>".
struct Mutation {
    std::vector<std::string> penalty;   // the lines before the label
    std::vector<std::string> effect;    // what the core talent gains
    bool bareId = false;                // tlidb's id in the effect's place
};

// Its parts, split at " | " or at "; ", as the Prism window's list shows it and a player types it into "Other affixes"
// (issue #27; no mutation's own text holds a ";"). Prisms saved before 0.12.11 can hold Effortless Command's as the bare
// id tlidb prints for it. nullopt for any other text.
std::optional<Mutation> mutationOf(const std::string& text) {
    static const std::regex kSplit(R"(\s*(?:\||;)\s+)");
    static const std::regex kLabel(R"(^Mutated Core Talents no longer replace.*?: ?(?:\[[^\]]+\] ?)?(.*)$)");
    if (text.find("Mutated Core Talents no longer replace") == std::string::npos) return std::nullopt;
    Mutation out;
    bool labelled = false;
    for (std::sregex_token_iterator it(text.begin(), text.end(), kSplit, -1), end; it != end; ++it) {
        const std::string part = it->str();
        std::smatch m;
        if (labelled) {
            out.effect.push_back(part);
        } else if (std::regex_match(part, m, kLabel)) {
            labelled = true;
            out.bareId = m[1].str() == "1204411023";
            out.effect.push_back(out.bareId ? "+1000 Max Energy" : m[1].str());
        } else {
            out.penalty.push_back(part);
        }
    }
    return labelled ? std::optional(out) : std::nullopt;
}

// What a talent reflected at -100% still does: its lines with no number, which have nothing to scale (owner, 2026-12-24:
// "Inflicts Lightning Infiltration on Critical Strike" works in game). A line whose number is only a stack count, a
// threshold or an interval counts as numbered.
nlohmann::json numberless(const nlohmann::json& mods) {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& m : mods)
        if (m.get<std::string>().find_first_of("0123456789") == std::string::npos) out.push_back(m);
    return out;
}

void loadTalents(BuildState& b, const GameData& data, const nlohmann::json& talents, bool revelation) {
    static const std::regex kWithinArea(R"(^All (Micro|Medium|Legendary Medium) Talent within the area also gain: (.*)$)");
    static const std::regex kActivating(R"(^When activating (\d+) Legendary Medium Talent within the area, (.*)$)");
    for (std::size_t page = 0; page < talents.size(); ++page) {
        const nlohmann::json& panel = talents[page];
        const bool alternates = revelation && page == 3;
        const std::string slug = panel.value("board", "");
        if (slug.empty()) continue;   // empty panel row
        const nlohmann::json* board = data.board(slug);
        if (!board) {
            b.lines.push_back({"Talent board", slug, false, false, "unknown talent board"});
            continue;
        }
        const std::string source = "Talents: " + slug;
        const auto prism = prismSlot(panel);
        const auto inverse = inverseSlot(panel);
        auto nodeAt = [&](Cell cell) -> const nlohmann::json* {
            for (const auto& node : (*board)["nodes"])
                if (node["col"] == cell.first && node["row"] == cell.second) return &node;
            return nullptr;
        };

        // Points per talent type inside the prism's area, for slot 2 and slot 3.
        std::vector<Cell> area;
        if (prism) area = prismAreaCells(*prism, panel["prism"].value("area", ""));
        int areaPoints[5] = {};
        int areaLegendaryActive = 0;

        for (const auto& n : panel.value("nodes", nlohmann::json::array())) {
            const Cell cell{n[0].get<int>(), n[1].get<int>()};
            const int points = n[2];
            if (cell == prism || cell == inverse) continue;
            // In an Inverse Image's mirrored area the talent shown is the mirrored source.
            const auto mirrored = inverseSource(panel, cell);
            const nlohmann::json* node = nodeAt(mirrored ? *mirrored : cell);
            if (!node) {
                b.lines.push_back({source, "node " + std::to_string(cell.first) + "," + std::to_string(cell.second), false,
                                   false, "no node at this position"});
                continue;
            }
            const double scale = mirrored ? inverseEffect(panel, talentType(*node)) : 1.0;
            const char* mods = alternates && node->contains("prophecy_mods") ? "prophecy_mods" : "mods";
            if (scale != 0.0) addLines(b, (*node)[mods], source, {.multiplier = points * scale});
            else addLines(b, numberless((*node)[mods]), source, {.multiplier = static_cast<double>(points)});
            if (std::find(area.begin(), area.end(), cell) != area.end()) {
                areaPoints[std::clamp(talentType(*node), 0, 4)] += points;
                if (talentType(*node) == 4 && points > 0) ++areaLegendaryActive;
            }
        }

        const nlohmann::json p = panel.value("prism", nlohmann::json::object());
        const bool replaced = p.contains("core_replace");
        for (const auto& core : panel.value("core", nlohmann::json::array())) {
            const std::string name = core.get<std::string>();
            if (replaced) continue;   // the prism's core talent takes its place
            if (!firstCore(b, name, "Core talent: " + name)) continue;
            if (const nlohmann::json* c = data.coreTalent(name)) addLines(b, (*c)["mods"], "Core talent: " + name);
            else b.lines.push_back({"Core talent", name, false, false, "unknown core talent"});
        }
        if (panel.contains("prism")) {
            const std::string prismSource = "Prism: " + p.value("name", "");
            const bool coreChosen = !panel.value("core", nlohmann::json::array()).empty();   // the core talent needs its points too
            for (const auto& line : p.value("lines", nlohmann::json::array())) {
                const std::optional<Mutation> typed = mutationOf(line.is_string() ? line.get<std::string>() : std::string());
                if (!typed) {
                    addLines(b, nlohmann::json::array({line}), prismSource);
                    continue;
                }
                for (const std::string& l : typed->penalty) addLine(b, l, prismSource);
                if (coreChosen)
                    for (const std::string& l : typed->effect) addLine(b, l, prismSource);
            }
            if (coreChosen) {
                addLines(b, p.value("core_add", nlohmann::json::array()), prismSource);
                addLines(b, p.value("core_replace", nlohmann::json::array()), prismSource);
            }
            std::smatch m;
            const std::string slot2 = p.value("slot2", "");
            if (std::regex_match(slot2, m, kWithinArea)) {
                const std::string kind = m[1].str();
                const int points = areaPoints[kind == "Micro" ? 1 : kind == "Medium" ? 3 : 4];
                const double scale = points;
                if (points > 0) {
                    nlohmann::json lines = nlohmann::json::array();
                    std::string rest = m[2].str();
                    for (std::size_t bar; (bar = rest.find(" | ")) != std::string::npos; rest = rest.substr(bar + 3))
                        lines.push_back(rest.substr(0, bar));
                    lines.push_back(rest);
                    addLines(b, lines, prismSource, {.multiplier = scale});
                }
            }
            const std::string slot3 = p.value("slot3", "");
            if (std::regex_match(slot3, m, kActivating)) {
                // Multi-line effects split at " | " ("Inflicts Cold Infiltration on hit | +100% Cold Infiltration Effect").
                if (areaLegendaryActive >= std::stoi(m[1].str())) {
                    std::string rest = m[2].str();
                    for (std::size_t bar; (bar = rest.find(" | ")) != std::string::npos; rest = rest.substr(bar + 3))
                        addLine(b, rest.substr(0, bar), prismSource);
                    addLine(b, rest, prismSource);
                }
            } else if (const std::optional<Mutation> mutation = mutationOf(slot3)) {
                for (const std::string& l : mutation->penalty) addLine(b, l, prismSource);
                // Its effect is in "core_add", except one saved while tlidb's text was a bare id.
                if (mutation->bareId && coreChosen && !p.contains("core_add"))
                    for (const std::string& l : mutation->effect) addLine(b, l, prismSource);
            }
        }
    }
}

} // namespace

void LoadContext::talentTrees() {
    loadTalents(b, data, build.value("talents", nlohmann::json::array()), prophecyOfRevelation(build));
}

} // namespace tob::load
