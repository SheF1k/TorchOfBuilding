// Hero Trait Effects (a tester's request, 2026-12-23; owner: on the results panel and in the Sheet): the figures a hero
// trait works by (Special Ammo chance, Rampage uptime, ...), which only the breakdown's lines held before.
// A step or pass that works one out lists it with traitStat; the ones held in the Config's values are listed here.

#include "CalcContext.h"
#include "DpsOnly.h"
#include "SheetRows.h"

#include <algorithm>
#include <format>

namespace tob::calc {

void traitStat(SkillDpsResult& r, const std::string& name, const std::string& value, std::vector<SheetSource> sources) {
    if (tDpsOnly) return;   // shown only, like the Sheet
    const auto same = std::ranges::find(r.traitStats, name, &SheetStat::name);
    if (same == r.traitStats.end()) r.traitStats.push_back({kHeroTraitGroup, name, value, std::move(sources)});
    else *same = {kHeroTraitGroup, name, value, std::move(sources)};
}

std::string traitPercent(double share) { return std::format("{:.3g}%", share * 100.0); }
std::string traitSeconds(double seconds) { return std::format("{:.2f} s", seconds); }

// The trait states held at a number of stacks, and the rates the steps left in the result.
void CalcContext::heldTraitStats(SkillDpsResult& out) {
    if (tDpsOnly) return;
    auto held = [&](const char* source, const char* var, const char* name) {
        if (base(source) > 0.0)
            if (const auto v = cfg.var(var)) traitStat(out, name, std::format("{:g}", *v));
    };
    if (stalker) traitStat(out, "Stalker stacks", std::format("{:g}", stalkerStacks));
    held("ElectrifySource", "electrify stacks", "Electrify stacks");
    held("CentralizationPerRecall", "centralization stacks", "Centralization stacks");
    held("GovernancePerHit", "governance stacks", "Governance stacks");
    if (felineNumbStacks > 0.0) traitStat(out, "Feline Figure's Numbed stacks", std::format("{:.3g}", felineNumbStacks));
    if (out.vendettaInterval > 0.0) {
        traitStat(out, "Vendetta cast every", traitSeconds(out.vendettaInterval));
        traitStat(out, "Main skill casts per Vendetta", std::format("{:.3g}", out.vendettaTriggers));
        if (flagSet("IncisiveSource"))
            if (const auto up = cfg.var("incisive uptime")) traitStat(out, "Incisive uptime", traitPercent(*up));
    }
    // Selena's Tides: what every line of the Tide is scaled by.
    if (std::ranges::any_of(db.mods(), [&](const Mod& m) { return m.effectStat == "TideEffect" && db.applies(m, ctx); })) {
        const double scale = (1.0 + db.sum(ModType::Increased, {"TideEffect"}, ctx) / 100.0) * db.more({"TideEffect"}, ctx);
        SheetRows rows{out.traitStats};
        const std::size_t at = out.traitStats.size();
        traitStat(out, "Tide Effect", std::format("{:+.4g}%", (scale - 1.0) * 100.0));
        if (out.traitStats.size() > at) {
            rows.sources(out.traitStats.back(), db, ModType::Increased, {"TideEffect"}, ctx, true);
            rows.sources(out.traitStats.back(), db, ModType::Additional, {"TideEffect"}, ctx, true);
        }
    }
}

// The Sheet's Hero Trait Effects section, once the whole calculation is done (its DPS figures are the finished ones).
void finishTraitStats(SkillDpsResult& r) {
    if (tDpsOnly) return;
    if (r.coldPulseDps > 0.0) traitStat(r, "Cold Pulse DPS", SheetRows::compact(r.coldPulseDps));
    if (r.turbulenceDps > 0.0) traitStat(r, "Spacetime Turbulence DPS", SheetRows::compact(r.turbulenceDps));
    if (r.vigilant) {
        double away = 0.0;
        const auto& frames = r.vigilant->reconjuring;
        const auto from = std::min(frames.size(), static_cast<std::size_t>(std::max(0.0, r.vigilant->settledFrom) * kFramesPerSecond));
        for (std::size_t i = from; i < frames.size(); ++i) away += frames[i] ? 1.0 : 0.0;
        traitStat(r, "Breeze stacks (average)", std::format("{:.1f}", r.vigilant->held), {{"While not Reconjuring", ""}});
        if (frames.size() > from) traitStat(r, "Reconjuring", traitPercent(away / static_cast<double>(frames.size() - from)), {{"Share of the time", ""}});
    }
    r.sheet.insert(r.sheet.end(), r.gearStats.begin(), r.gearStats.end());
    r.sheet.insert(r.sheet.end(), r.traitStats.begin(), r.traitStats.end());
}

} // namespace tob::calc
