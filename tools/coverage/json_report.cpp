#include "json_report.h"

#include "tob/HitSurvival.h"
#include "tob/ModParser.h"
#include "tob/SkillDps.h"

#include <cmath>
#include <utility>

using Json = nlohmann::ordered_json;

namespace coverage {
namespace {

Json num(double v) {
    if (std::isfinite(v)) return v;
    return std::isnan(v) ? "nan" : v > 0.0 ? "inf" : "-inf";
}

Json lineReports(const tob::BuildState& b, int& unsupported, int& unused) {
    Json out = Json::array();
    for (const tob::LineReport& l : b.lines) {
        std::string status = "ok", reason;
        if (!l.ok) {
            status = "unsupported";
            reason = l.error;
            ++unsupported;
        } else if (l.inert) {
            status = "inert";
            reason = l.error;   // empty for a line the parser knows to have no DPS effect
        } else if (const std::set<std::string> stats = unusedStats(l.line); !stats.empty()) {
            status = "not modelled";
            for (const std::string& s : stats) reason += (reason.empty() ? "" : ", ") + s;
            ++unused;
        }
        Json row = {{"source", l.source}, {"line", l.line}, {"status", status}};
        if (status != "ok") row["reason"] = reason;
        out.push_back(std::move(row));
    }
    return out;
}

Json defencesReport(const tob::Defences& d) {
    Json seals = Json::array(), ehp = Json::object();
    for (const tob::Defences::Seal& s : d.seals)
        seals.push_back({{"skill", s.skill}, {"percent", num(s.percent)}, {"of", s.life ? "Life" : "Mana"}});
    for (const auto& [name, e] : {std::pair{"physical", d.physicalEhp}, {"fire", d.fireEhp}, {"cold", d.coldEhp},
                                  {"lightning", d.lightningEhp}, {"erosion", d.erosionEhp}})
        ehp[name] = {{"taken", num(e.taken)}, {"maxHit", num(e.maxHit)}, {"attackEhp", num(e.attackEhp)},
                     {"spellEhp", num(e.spellEhp)}, {"dotEhp", num(e.dotEhp)}};
    auto resistance = [](const tob::Defences::Resistance& r) { return Json{{"effective", num(r.effective)}, {"max", num(r.max)}}; };
    const tob::HitSurvival s = tob::hitSurvival(d);
    return {{"maxLife", num(d.maxLife)},
            {"sealedLifePercent", num(d.sealedLifePercent)},
            {"maxMana", num(d.maxMana)},
            {"sealedManaPercent", num(d.sealedManaPercent)},
            {"maxEnergyShield", num(d.maxEnergyShield)},
            {"armor", num(d.armor)},
            {"armorReductionPercent", num(d.armorReduction * 100)},
            {"armorReductionNonPhysicalPercent", num(d.armorReductionNonPhysical * 100)},
            {"evasion", num(d.evasion)},
            {"evadePercent", num(d.evadeChance * 100)},
            {"resistances", {{"fire", resistance(d.fire)}, {"cold", resistance(d.cold)},
                             {"lightning", resistance(d.lightning)}, {"erosion", resistance(d.erosion)}}},
            {"attackBlockPercent", num(d.attackBlock)},
            {"spellBlockPercent", num(d.spellBlock)},
            {"blockRatioPercent", num(d.blockRatio)},
            {"ehpPool", num(d.ehpPool)},
            {"manaBeforeLifePercent", num(d.manaBeforeLife * 100)},
            {"ehp", std::move(ehp)},
            {"injuryBuffer", {{"percent", num(d.injuryBuffer)}, {"impact", num(s.impact)}, {"full", num(s.full)},
                              {"repeated", num(s.repeated)}, {"enemyHitEvery", num(d.enemyHitEvery)}}},
            {"seals", std::move(seals)}};
}

Json modReports(const tob::BuildState& b) {
    tob::EvalContext ctx;
    ctx.skillTags = b.main.tags;
    ctx.config = &b.config;
    ctx.skillName = b.main.name;
    Json out = Json::array();
    for (const tob::Mod& m : b.mods.mods()) {
        tob::EvalContext mctx = ctx;
        if (!m.skillScope.empty()) mctx.skillName = m.skillScope;
        if (m.damageTypes) mctx.damageTypes = m.damageTypes;
        const bool applies = b.mods.applies(m, mctx);
        out.push_back({{"applies", applies}, {"stat", m.stat}, {"type", tob::toString(m.type)},
                       {"value", num(applies ? b.mods.effectiveValue(m, mctx) : m.value)}, {"source", m.source},
                       {"when", modWhen(m)}});
    }
    return out;
}

} // namespace

std::set<std::string> unusedStats(const std::string& line) {
    std::set<std::string> stats;
    for (const tob::Mod& m : tob::parseModLine(line).mods)
        if (!tob::isModelledStat(m.stat)) stats.insert(m.stat);
    return stats;
}

std::string modWhen(const tob::Mod& m) {
    std::string when;
    for (const tob::Condition& c : m.conditions)
        when += " [" + (c.var.empty() ? (c.negate ? "not " : "") + c.flag : c.var + " >= " + std::to_string(c.atLeast)) + "]";
    if (m.per) when += " [per " + m.per->var + "]";
    if (m.requiredTags) when += " [" + tob::tagMaskToString(m.requiredTags) + "]";
    if (!m.skillScope.empty()) when += " (" + m.skillScope + ")";
    if (!m.group.empty()) when += " {" + m.group + "}";
    if (!m.effectStat.empty()) when += " <" + m.effectStat + ">";
    return when;
}

Json buildReport(const tob::GameData& data, const nlohmann::json& build, const std::string& version) {
    const tob::BuildState b = tob::loadBuild(data, build);
    const tob::SkillDpsResult r = tob::calculateMainSkillDps(b);
    const tob::FullDpsResult full = tob::calculateFullDps(data, build, &r);
    int unsupported = 0, unused = 0;
    Json lines = lineReports(b, unsupported, unused);

    Json parts = Json::array(), ailments = Json::array(), factors = Json::array(), breakdown = Json::object(),
         sheet = Json::array();
    for (const tob::FullDpsPart& p : full.parts)
        parts.push_back({{"skill", p.skill}, {"dps", num(p.dps)}, {"fullRateDps", num(p.result.dps)},
                         {"rotationShare", num(p.rotationShare)}});
    for (const tob::AilmentDps& a : r.ailments) ailments.push_back({{"name", a.name}, {"dps", num(a.dps)}});
    for (const tob::DpsFactor& f : r.factors) factors.push_back({{"name", f.name}, {"value", num(f.value)}});
    for (const auto& [section, text] : r.breakdown.sections) breakdown[section] = text;
    for (const tob::SheetStat& s : r.sheet) {
        Json sources = Json::array();
        for (const tob::SheetSource& src : s.sources) sources.push_back({{"value", src.value}, {"source", src.source}});
        sheet.push_back({{"group", s.group}, {"name", s.name}, {"value", s.value}, {"sources", std::move(sources)}});
    }

    return {{"format", kFormat},
            {"version", version},
            {"mainSkill", {{"name", b.main.name},
                           {"dps", num(r.dps)},
                           {"hitDps", num(r.hitDps)},
                           {"castsPerSecond", num(r.castsPerSecond)},
                           {"hitsPerCast", num(r.hitsPerCast)},
                           {"tangles", num(r.tangles)},
                           {"critChance", num(r.critChance)},
                           {"critMultiplier", num(r.critMultiplier)},
                           {"reapingDps", num(r.reapingDps)},
                           {"deteriorationDps", num(r.deteriorationDps)},
                           {"illOmenDps", num(r.illOmenDps)}}},
            {"fullDps", {{"dps", num(full.dps)}, {"parts", std::move(parts)}}},
            {"defences", defencesReport(r.defences)},
            {"unsupported", unsupported},
            {"parsedButUnused", unused},
            {"lines", std::move(lines)},
            {"ailments", std::move(ailments)},
            {"factors", std::move(factors)},
            {"breakdown", std::move(breakdown)},
            {"sheet", std::move(sheet)},
            {"mods", modReports(b)}};
}

std::string dumpReport(const Json& report) {
    return report.dump(-1, ' ', false, Json::error_handler_t::replace);
}

} // namespace coverage
