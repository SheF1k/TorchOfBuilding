// Defences a cast gives for a few seconds ("CastEffect" mods, ModParserDefenceLines.cpp), as their average over the casts.
//
// The group is "<stat>|<seconds>|<holds or fades>|<own or empower>": the stat it gives, for how long (0: as long as the
// skill's own effect), whether it stays or falls evenly to 0, and which casts give it (the skill it supports, or any
// Empower Skill). A cast comes every cycle of the skill's buff (LoadContext::empowerUptime). ASSUMED: cast whenever ready.

#include "LoadContext.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace tob::load {

namespace {

std::vector<std::string> parts(const std::string& group) {
    std::vector<std::string> out;
    std::istringstream in(group);
    for (std::string part; std::getline(in, part, '|');) out.push_back(part);
    return out;
}

// The effect's average with a cast every `cycle` seconds; a new cast starts it again.
double average(double seconds, bool fades, double cycle) {
    if (seconds <= 0.0 || cycle <= 0.0) return 0.0;
    if (!fades) return std::min(1.0, seconds / cycle);
    return cycle >= seconds ? seconds / (2.0 * cycle) : 1.0 - cycle / (2.0 * seconds);
}

} // namespace

// What casting `buff`'s skill gives through its supports, and Forced Start's Energy Shield Charge at each cast.
void LoadContext::ownCastEffects(const EmpowerBuff& buff, double uptime, double cycle) {
    if (uptime <= 0.0) return;   // never cast
    std::vector<Mod> given;
    double firm = 0.0;
    bool charges = false, skin = false;
    for (const Mod& m : b.mods.mods()) {
        if (m.stat == "ShieldChargeOnCast" && m.source == "Defensive: " + buff.name) charges = true;
        if (m.stat == "StoneskinShield" && m.source == "Defensive: " + buff.name) skin = true;
        if (m.skillScope != buff.name) continue;
        if (m.stat == "ShieldChargeFirmOnCast") firm = std::max(firm, m.value);
        const auto part = parts(m.group);
        if (m.stat != "CastEffect" || part.size() != 4 || part[3] != "own") continue;
        const double seconds = std::stod(part[1]);
        Mod mod = m;
        mod.stat = part[0];
        mod.group.clear();
        mod.skillScope.clear();
        mod.value *= seconds > 0.0 ? average(seconds, part[2] == "fades", cycle) : uptime;
        if (mod.value != 0.0) given.push_back(std::move(mod));
    }
    if (skin && cycle > 0.0) {   // each cast makes it whole again
        Mod every{};
        every.stat = "StoneskinEvery";
        every.type = ModType::Base;
        every.value = cycle;
        every.source = buff.name;
        given.push_back(std::move(every));
    }
    if (charges && cycle > 0.0) {
        Mod start{};
        start.stat = "ShieldChargeStart";
        start.type = ModType::Base;
        start.value = cycle;
        start.group = "Time";
        start.source = buff.name;
        if (firm > 0.0) {   // Defense Layers: the charge it starts is kept
            given.push_back(start);
            given.back().stat = "ShieldChargeFirm";
            given.back().value = firm;
            given.back().group.clear();
        }
        given.push_back(std::move(start));
    }
    for (Mod& m : given) b.mods.add(std::move(m));
}

// What any Empower Skill's cast gives (Mad Doctor's Silver-Plated Lung), and Full Load's doubled Regain, which an Empower or a
// Defensive Skill gives at the first cast once its interval is over. The cycles are the shortest ones, 0 with no such skill.
void LoadContext::anyCastEffects(double empowerCycle, double empowerOrDefensiveCycle) {
    std::vector<Mod> given;
    for (const Mod& m : b.mods.mods()) {
        const auto part = parts(m.group);
        if (m.stat == "CastEffect" && part.size() == 4 && part[3] == "empower") {
            given.push_back(m);
            given.back().stat = part[0];
            given.back().group.clear();
            given.back().value *= average(std::stod(part[1]), part[2] == "fades", empowerCycle);
        } else if (m.stat == "RegainDoubledOnCast" && part.size() == 2 && empowerOrDefensiveCycle > 0.0) {
            const double interval = std::stod(part[1]);
            given.push_back(m);
            given.back().stat = "RegainDoubled";
            given.back().group.clear();
            given.back().value = 100.0 * average(std::stod(part[0]), false, empowerOrDefensiveCycle * std::ceil(interval / empowerOrDefensiveCycle - 1e-9));
        }
    }
    for (Mod& m : given)
        if (m.value != 0.0) b.mods.add(std::move(m));
}

} // namespace tob::load
