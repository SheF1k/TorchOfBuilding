// Pactspirits.
// Steps of LoadContext::run (Build.cpp), in its order; LoadContext.h holds what they share.

#include "LoadContext.h"

namespace tob::load {

// A Pactspirit's "Cooldown: 10s" line belongs to the effect line above it (Ice Cage, Burning Heart): read as one.
void LoadContext::pactspiritLines() {
    // Great Library: "for every unique Kismet installed" (owner, 2026-12-23): each name once, a Dual Kismet's pair too.
    // ASSUMED: one on a node switched off counts as installed.
    std::set<std::string> kismets;
    bool counted = false;   // a line reads the count
    auto count = [&](const nlohmann::json& fate) {
        if (const std::string name = fate.is_object() ? fate.value("name", "") : ""; name.find("Kismet: ") != std::string::npos) kismets.insert(name);
    };
    for (const auto& p : arr(build, "pactspirits")) {
        if (!p.is_object()) continue;
        // Copies: a range-for over value()'s temporary would read a dead object.
        const nlohmann::json fates = p.value("fates", nlohmann::json::object());
        const nlohmann::json open = p.value("undetermined", nlohmann::json::object()).value("slots", nlohmann::json::array());
        for (const auto& fate : fates) count(fate);
        for (const auto& fate : open) count(fate);
        for (const auto& l : arr(p, "lines")) counted = counted || normalizeText(l.get<std::string>()).ends_with("for every unique kismet installed");
    }
    if (counted) b.config.vars.try_emplace("unique kismets installed", static_cast<double>(kismets.size()));
    static const std::regex kCooldownLine(R"(^\s*cooldown: ?[\d.]+ ?s\.?\s*$)", std::regex::icase);
    for (const auto& p : arr(build, "pactspirits")) {
        nlohmann::json lines = nlohmann::json::array();
        for (const auto& l : arr(p, "lines")) {
            const std::string line = l.get<std::string>();
            if (std::regex_match(line, kCooldownLine) && !lines.empty())
                lines.back() = lines.back().get<std::string>() + " " + line;
            else lines.push_back(line);
        }
        addLines(b, lines, "Pactspirit: " + p.value("name", ""));
    }
}

} // namespace tob::load
