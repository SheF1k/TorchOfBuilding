// A Minion's Life and defences: tlidb's Minion stat table at the skill's level (data/json/minions.json: Life 1,500 for a Synthetic
// Troop and 4,500 for a Spirit Magus from Lv. 20, Armor up to 85,714 at Lv. 30, 60% to every resistance) with the lines that reach
// Minions: those that name them, their supports', and your auras (owner, 2026-11-07), as in the DPS (mechanics/Troops.cpp).
//
// - Max Life = base x increased x additional, as any Life (owner, 2026-11-03).
// - Armor, resistances and damage-taken lines work as yours. ASSUMED; the table bears it out for Armor: its highest value is
//   exactly the 80% cap against a level 90 enemy, and Lv. 20's exactly 60%.
// - Command: -2% additional damage taken a point, Bond: -50% a stack (tlidb /cn/). Each point and stack multiplies (owner,
//   2026-12-25), unlike Command's damage, which is one multiplier: 50 Command takes 36%, 3 Bond 12.5%. Command at its average.
// - Tenacity Blessing (Commander's Gambit): 4% less a stack, multiplying, as yours; the stacks are the DPS calculation's.
// - A Merged Magus' own Life regeneration, 4% (owner, 2026-11-07), is every Magus'. ASSUMED.
//
// - Damage transferred from you (Defences::transfers): what your mitigation leaves of a hit, its share off the Minion's Life and
//   Energy Shield. Nothing of the Minion's lowers it again, but one immune to all damage takes none (owner, 2026-12-25).
//   ASSUMED: one Minion can get every line's share of the same hit; a Barrier's part is not taken off first.
//
// - Block and Regain work as yours, from the same base: 30% Block Ratio, no Regain, 0.5 s between two. ASSUMED. A Block counts in the
//   biggest hits only at 100% Block Chance.
//
// Not counted: that a Minion which died is missing for the next hit, Overload's own rules, and
// enemy penetration or map lines.
#include "tob/MinionDefence.h"

#include "CalcPasses.h"
#include "tob/Build.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

namespace tob {

namespace {

constexpr double kMaxResistance = 60.0, kResistanceCap = 90.0, kNonPhysicalRate = 60.0, kArmorCap = 0.8, kEnemyLevel = 90.0;   // as yours (Defence.cpp)
constexpr double kCommandTakenLess = 2.0, kBondTakenLess = 50.0, kTenacityTakenLess = 4.0;   // % a point, % a stack
constexpr double kEnemyCrit = 150.0;                               // %, tlidb "All units"

bool aboutDefence(std::string_view stat) {
    static constexpr std::string_view kStats[] = {
        "MaxLife", "MaxEnergyShield", "LifeToEnergyShield", "Armor", "ArmorNonPhysicalRate", "FireResistance", "ColdResistance",
        "LightningResistance", "ErosionResistance", "MaxFireResistance", "MaxColdResistance", "MaxLightningResistance",
        "MaxErosionResistance", "IncomingDamage", "IncomingHitDamage", "IncomingDotDamage", "LifeRegenPct", "LifeRegenFlat",
        "LifeRegenSpeed", "LifeRegain", "ShieldRegain", "RegainInterval", "LifeRegainInterval", "ShieldRegainInterval", "MinionBlock", "OverloadLifeRegen", "MinionRestore", "MinionImmune", "SummonerArmorShare", "PlayerLifeToMinions", "PlayerShieldToMinions"};
    return std::ranges::find(kStats, stat) != std::end(kStats);
}

// The defence lines that reach the Minions of `s`.
ModDB reaching(const BuildState& build, const BuildState::Summon& s, const EvalContext& you) {
    ModDB out;
    for (const Mod& m : build.mods.mods()) {
        if (!aboutDefence(m.stat)) continue;
        if (m.requiredTags & (bit(SkillTag::Minion) | bit(s.magus ? SkillTag::SpiritMagus : SkillTag::SyntheticTroop))) {
            out.add(m);
        } else if (m.effectStat == "AuraEffect" && m.skillScope.empty() && build.mods.applies(m, you)) {
            Mod own = m;   // at your Aura Effect, in full where you take less of it yourself
            const double received = build.mods.auraReceivedScale(m, you);
            own.value = received > 0.0 ? build.mods.effectiveValue(m, you) / received : 0.0;
            own.effectStat.clear();
            own.per = {};
            own.conditions.clear();
            out.add(std::move(own));
        }
    }
    return out;
}

double scaled(const ModDB& db, const char* stat, double base, const EvalContext& ctx) {
    return (base + db.sum(ModType::Base, {stat}, ctx)) * (1.0 + db.sum(ModType::Increased, {stat}, ctx) / 100.0) * db.more({stat}, ctx);
}

// "Minions are immune to Fire Damage", "... to Elemental Damage", "... immune to damage".
bool immuneTo(const ModDB& db, const EvalContext& ctx, std::string_view type, bool elemental) {
    return std::ranges::any_of(db.mods(), [&](const Mod& m) {
        return m.stat == "MinionImmune" && db.applies(m, ctx) && (m.group == "all" || m.group == type || (elemental && m.group == "elemental"));
    });
}

// Life a second your lines take from one of these Minions. ASSUMED: Friend Nemesis' Secondary Damage is mitigated as a Physical hit;
// its corroded line, "when taking damage", means damage you take (Config "seconds between enemy hits"); Enthrall links to every Minion.
double lifeLost(const BuildState& build, const MinionDefences& d, const EvalContext& ctx, double hitEvery) {
    double out = 0.0;
    for (const Mod& m : build.mods.mods()) {
        if (m.stat != "MinionLifeLoss") continue;
        const auto bar = m.group.find('|');
        const std::string what = m.group.substr(0, bar);
        const double interval = std::max(0.01, std::stod(m.group.substr(bar + 1)));
        if (what == "link") {
            const EvalContext linking{0, 0, &build.config, m.skillScope, nullptr};
            if (build.mods.applies(m, linking)) out += m.value / 100.0 * d.maxLife / interval;
        } else if (build.mods.applies(m, ctx)) {
            if (what == "damage") out += m.value * d.types[0].taken / interval;
            else if (hitEvery > 0.0) out += m.value / 100.0 * d.maxLife / (hitEvery * std::max(1.0, std::ceil(interval / hitEvery - 1e-9)));
        }
    }
    return out;
}

// Whether you are Merged with this Magus (Iris's Vigilant), as load/Minions.cpp decides it.
bool mergedWith(const BuildState& build, const BuildState::Summon& s, const EvalContext& you) {
    return s.magus && build.magi.vigilant && !build.config.flag("magus not merged") &&
           (build.magi.merged.empty() || build.magi.merged == s.name || build.mods.sum(ModType::Base, {"AllMerged"}, you) > 0.0);
}

// Its Regain a second with half of each pool gone. Nurturing Breeze gives a Merged Magus a share of your bonuses.
double regained(const BuildState& build, const BuildState::Summon& s, const ModDB& db, const EvalContext& ctx, const EvalContext& you, double life, double shield) {
    constexpr double kCap = 30.0, kInterval = 0.5;   // tlidb Regain, as yours (Defence.cpp)
    const double share = mergedWith(build, s, you) ? build.mods.sum(ModType::Base, {"MergedRegainShare"}, you) / 100.0 : 0.0;
    auto of = [&](const char* stat, const char* interval, double pool) {
        const double percent = db.sum(ModType::Base, {stat}, ctx) * db.more({stat}, ctx) + share * build.mods.sum(ModType::Base, {stat}, you) * build.mods.more({stat}, you);
        const double seconds = kInterval * db.more({"RegainInterval", interval}, ctx) * (1.0 + share * (build.mods.more({"RegainInterval", interval}, you) - 1.0));
        return std::clamp(percent, 0.0, kCap) / 100.0 * pool / 2.0 / std::max(0.01, seconds);
    };
    return of("LifeRegain", "LifeRegainInterval", life) + of("ShieldRegain", "ShieldRegainInterval", shield);
}

MinionDefences ofSummon(const BuildState& build, const BuildState::Summon& s, const Defences& yours) {
    MinionDefences d;
    d.skill = s.name;
    d.magus = s.magus;
    d.level = s.level;
    d.count = s.count;
    const EvalContext you{0, 0, &build.config, "", nullptr};
    const ModDB db = reaching(build, s, you);
    const EvalContext ctx{s.tags | bit(SkillTag::Minion), 0, &build.config, s.name, nullptr};
    auto base = [&](const char* stat) { return db.sum(ModType::Base, {stat}, ctx); };

    d.maxLife = scaled(db, "MaxLife", s.life + base("PlayerLifeToMinions") / 100.0 * yours.maxLife, ctx);
    d.maxEnergyShield = scaled(db, "MaxEnergyShield", s.shield + base("PlayerShieldToMinions") / 100.0 * yours.maxEnergyShield, ctx) +
                        d.maxLife * base("LifeToEnergyShield") / 100.0;

    // Stone Refinement: "100% of the bonus and additional bonus to the Summoner's Armor is also applied". Your flat Armor is not.
    const double share = base("SummonerArmorShare") / 100.0;
    const double increased = db.sum(ModType::Increased, {"Armor"}, ctx) + share * build.mods.sum(ModType::Increased, {"Armor"}, you);
    d.armor = std::max(0.0, (s.armor + base("Armor")) * (1.0 + increased / 100.0) * db.more({"Armor"}, ctx) *
                                (1.0 + share * (build.mods.more({"Armor"}, you) - 1.0)));
    const double level = std::min(build.config.varOr("enemy level", kEnemyLevel), kEnemyLevel);
    const double reduction = d.armor / (0.9 * d.armor + 3000.0 + 300.0 * level);
    d.armorReduction = std::min(kArmorCap, reduction);
    d.armorReductionNonPhysical = std::min(kArmorCap, reduction * (kNonPhysicalRate + base("ArmorNonPhysicalRate")) / 100.0);

    auto resistance = [&](const std::string& kind) {
        Defences::Resistance r;
        r.total = s.resistance + base((kind + "Resistance").c_str());
        r.max = std::min(kResistanceCap, kMaxResistance + base(("Max" + kind + "Resistance").c_str()));
        r.effective = std::min(r.total, r.max);
        return r;
    };
    d.fire = resistance("Fire");
    d.cold = resistance("Cold");
    d.lightning = resistance("Lightning");
    d.erosion = resistance("Erosion");

    double states = std::pow(1.0 - kTenacityTakenLess / 100.0, yours.minionTenacity);
    if (!s.magus) states *= std::pow(1.0 - kCommandTakenLess / 100.0, std::clamp(build.config.varOr("command", 0.0), 0.0, 100.0));
    if (build.config.flag("having bond")) states *= std::pow(1.0 - kBondTakenLess / 100.0, std::max(0.0, build.config.varOr("stack of bond", 0.0)));
    auto lines = [&](const char* specific, DamageType type) {
        EvalContext typed = ctx;
        typed.damageTypes = bit(type);
        return states * std::max(0.0, 1.0 + db.sum(ModType::Increased, {"IncomingDamage", specific}, typed) / 100.0) *
               db.more({"IncomingDamage", specific}, typed);
    };
    constexpr double kBlockRatio = 0.3;   // yours without lines (Defence.cpp)
    d.block = std::clamp(base("MinionBlock"), 0.0, 100.0);
    const double blocked = d.block >= 100.0 ? 1.0 - kBlockRatio : 1.0;
    const double pool = d.maxLife + d.maxEnergyShield;
    const double crit = build.config.varOr("enemy critical strike damage", kEnemyCrit) / 100.0;
    auto survived = [&](double taken) { return taken > 0.0 ? pool / taken : std::numeric_limits<double>::infinity(); };
    const struct { std::string_view name; DamageType type; double resistance; bool elemental; } kTypes[] = {
        {"physical", DamageType::Physical, 0.0, false}, {"fire", DamageType::Fire, d.fire.effective, true},
        {"cold", DamageType::Cold, d.cold.effective, true}, {"lightning", DamageType::Lightning, d.lightning.effective, true},
        {"erosion", DamageType::Erosion, d.erosion.effective, false}};
    d.takenLess = 1.0;
    for (std::size_t i = 0; i < d.types.size(); ++i) {
        const auto& t = kTypes[i];
        const double passes = immuneTo(db, ctx, t.name, t.elemental) ? 0.0 : 1.0 - t.resistance / 100.0;
        const double hit = lines("IncomingHitDamage", t.type);
        d.takenLess = std::min(d.takenLess, 1.0 - hit);
        d.types[i].taken = blocked * passes * hit * (1.0 - (t.type == DamageType::Physical ? d.armorReduction : d.armorReductionNonPhysical));
        d.types[i].maxHit = survived(d.types[i].taken);
        d.types[i].maxCritHit = d.types[i].maxHit / std::max(1.0, crit);
        d.types[i].dot = survived(passes * lines("IncomingDotDamage", t.type));
    }

    for (const Defences::Transfer& t : yours.transfers)
        if (t.skill.empty() || t.skill == s.name) d.transferred += t.share;
    const bool immune = std::ranges::any_of(db.mods(), [&](const Mod& m) { return m.stat == "MinionImmune" && m.group == "all" && db.applies(m, ctx); });
    const double yourTaken[] = {yours.physicalEhp.taken, yours.fireEhp.taken, yours.coldEhp.taken, yours.lightningEhp.taken, yours.erosionEhp.taken};
    for (std::size_t i = 0; i < d.yourHit.size(); ++i)   // `taken` is what is left for you
        d.yourHit[i] = immune ? std::numeric_limits<double>::infinity() : survived(d.transferred * yourTaken[i] / (1.0 - yours.toMinion));

    const double speed = (1.0 + db.sum(ModType::Increased, {"LifeRegenSpeed"}, ctx) / 100.0) * db.more({"LifeRegenSpeed"}, ctx);
    const double regen = d.maxLife * ((s.magus ? calc::kMagusLifeRegen : 0.0) + base("LifeRegenPct") + yours.troopOverload * base("OverloadLifeRegen")) / 100.0 + base("LifeRegenFlat");
    d.regainPerSecond = regained(build, s, db, ctx, you, d.maxLife, d.maxEnergyShield);
    d.lifeLostPerSecond = lifeLost(build, d, ctx, yours.enemyHitEvery);
    d.lifePerSecond = std::max(0.0, regen * speed) + d.maxLife * base("MinionRestore") / 100.0;
    return d;
}

} // namespace

std::vector<MinionDefences> minionDefences(const BuildState& build, const Defences& yours) {
    std::vector<MinionDefences> out;
    for (const BuildState::Summon& s : build.summons) out.push_back(ofSummon(build, s, yours));
    return out;
}

} // namespace tob
