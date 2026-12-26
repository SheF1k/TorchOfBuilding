// Spirit Magi: the same rules as troops (owner, 2026-11-04), with Vigilant, Nourishment, Full Bloom, Euphoria;
// their Growth over time (withEmpowerGrowth, magusGrowthAveraged: passes over the whole calculation).
// Steps of CalcContext::run (SkillDps.cpp), in its order; CalcContext.h holds what they share.

#include "CalcContext.h"
#include "tob/Defence.h"

namespace tob::calc {

// The share of a Magus' uses that have Nourishment: `gain` stacks every `interval` seconds, up to `maxStacks`, and each use at
// n stacks loses one at chance `loss` + n x `perStack`, after it has dealt its damage. Stepped use by use on the chance of each
// stack count, so it is the same every time.
double nourishedShare(double usesPerSecond, double interval, int gain, int maxStacks, double loss, double perStack, double* averageStacks) {
    if (usesPerSecond <= 0.0 || interval <= 0.0 || maxStacks <= 0 || gain <= 0) return 0.0;
    std::vector<double> stacks(static_cast<std::size_t>(maxStacks) + 1, 0.0), next(stacks.size(), 0.0);
    stacks[0] = 1.0;
    constexpr int kWarmup = 2000, kUses = 8000;
    double clock = 0.0, nourished = 0.0, held = 0.0;
    for (int use = 0; use < kWarmup + kUses; ++use) {
        clock += 1.0 / usesPerSecond;
        for (; clock >= interval; clock -= interval) {
            std::ranges::fill(next, 0.0);
            for (int k = 0; k <= maxStacks; ++k) next[static_cast<std::size_t>(std::min(maxStacks, k + gain))] += stacks[static_cast<std::size_t>(k)];
            stacks.swap(next);
        }
        if (use >= kWarmup) {
            nourished += 1.0 - stacks[0];
            for (int k = 1; k <= maxStacks; ++k) held += k * stacks[static_cast<std::size_t>(k)];
        }
        std::ranges::fill(next, 0.0);
        next[0] = stacks[0];
        for (int k = 1; k <= maxStacks; ++k) {
            const double chance = std::min(1.0, loss + perStack * k);
            next[static_cast<std::size_t>(k - 1)] += stacks[static_cast<std::size_t>(k)] * chance;
            next[static_cast<std::size_t>(k)] += stacks[static_cast<std::size_t>(k)] * (1.0 - chance);
        }
        stacks.swap(next);
    }
    if (averageStacks) *averageStacks = held / kUses;
    return nourished / kUses;
}

void CalcContext::magusTraits() {
    magusCtx = EvalContext{magus ? troopTags : bit(SkillTag::Minion) | bit(SkillTag::SpiritMagus), 0, &cfg, s.name, &resolver};
    // Vigilant (owner, 2026-11-07): a Merged Magus. Breeze is +16% additional damage a stack, the stacks adding (tlidb hover);
    // Happiest Reunion's "+5% additional damage (multiplies)" for every Spirit Magus there is, the Magi in the map. The stacks
    // come from the Life loop (calculateMainSkillDps) or Config "breeze stacks".
    merged = magus && build.magi.vigilant;
    tango = merged && magusStat("MergedUltimateNoCooldown") > 0.0;
    cannotUseUltimate = merged && magusStat("MagiCannotUseUltimate") > 0.0;
    softStorm = merged ? magusStat("SoftStormEvery") : 0.0;
    if (merged) {
        if (const double breeze = cfg.varOr("breeze stacks", 0.0); breeze > 0.0) {
            Mod m = builtin("Damage", ModType::Additional, kBreezeDamage * breeze, std::format("Breeze ({:.3g} stacks)", breeze));
            m.requiredTags = troopTags;
            troopDb.add(std::move(m));
        }
        if (const double each = magusStat("MergedDamagePerMagus"); each > 0.0) {
            const double more = (std::pow(1.0 + each / 100.0, s.minions.troops) - 1.0) * 100.0;
            Mod m = builtin("Damage", ModType::Additional, more, std::format("Happiest Reunion ({} Spirit Magi)", s.minions.troops));
            m.requiredTags = troopTags;
            troopDb.add(std::move(m));
        }
    }
    // World Within (owner, 2026-11-04): the Magus' element's uncapped Resistance, Armor for Rock.
    if (magus && magusStat("WorldWithinCap") > 0.0) {
        double from = r.defences.armor / std::max(1.0, magusStat("WorldWithinArmor"));
        if (s.tags & bit(SkillTag::Fire)) from = db.sum(ModType::Base, {"FireResistance"}, ctx);
        else if (s.tags & bit(SkillTag::Cold)) from = db.sum(ModType::Base, {"ColdResistance"}, ctx);
        else if (s.tags & bit(SkillTag::Lightning)) from = db.sum(ModType::Base, {"LightningResistance"}, ctx);
        else if (s.tags & bit(SkillTag::Erosion)) from = db.sum(ModType::Base, {"ErosionResistance"}, ctx);
        worldWithin = std::clamp(std::floor(from), 0.0, magusStat("WorldWithinCap"));
    }
    enhancedChance = !magus || magusStat("EnhancedChanceZero") > 0.0 ? 0.0 : std::clamp((s.minions.magusStage >= 2 ? 30.0 : 0.0) + worldWithin +
        troopDb.sum(ModType::Base, {"EnhancedSkillChance"}, magusCtx), 0.0, 100.0) / 100.0;
    if (magus) r.breakdown.add("Troops", std::format("Enhanced Skill chance {:.0f}%", enhancedChance * 100.0));
    // Double and Triple Casting (owner's clip, 2026-12-04: 3 to 6 hits a use): each back-to-back cast of an Enhanced use
    // doubles on its chance, a double triples on its own, and the extra castings come at once (no time added).
    if (magus) {
        const double twice = std::clamp(magusStat("MagusDoubleCastChance") / 100.0, 0.0, 1.0);
        const double thrice = std::clamp(magusStat("MagusTripleCastChance") / 100.0, 0.0, 1.0);
        magusCastings = 1.0 + twice * (1.0 + thrice);
        // Wicked Spirit (owner, 2026-12-04: per casting landed): a double's 2 hits each take +2X% additional Critical Strike
        // Damage, a triple's 3 hits +3X%, a single cast none; averaged over the Enhanced hits.
        if (const double each = magusStat("MagusCastingCritDamage"); each > 0.0 && twice > 0.0) {
            const double bonus = each * (twice * (1.0 - thrice) * 4.0 + twice * thrice * 9.0) / magusCastings;
            Mod m = builtin("CritHitDamage", ModType::Additional, bonus, "Wicked Spirit (each casting)");
            m.requiredTags = troopTags | bit(SkillTag::EnhancedSkill);
            troopDb.add(std::move(m));
            r.breakdown.add("Troops", std::format("Wicked Spirit: +{:.1f}% additional Critical Strike Damage on Enhanced hits on average", bonus));
        }
        if (twice > 0.0)
            r.breakdown.add("Troops", std::format("Double Casting {:.0f}%, Triple Casting {:.0f}% of those: {:.3g} castings an Enhanced cast",
                                                  twice * 100.0, thrice * 100.0, magusCastings));
    }
}

double CalcContext::magusStat(const char* stat) {
    return db.sum(ModType::Base, {stat}, magusCtx);
}

double CalcContext::nourishInterval() {
    return magusStat("NourishmentCooldown") /
           ((1.0 + db.sum(ModType::Increased, {"CooldownRecoverySpeed"}, ctx) / 100.0) * db.more({"CooldownRecoverySpeed"}, ctx));
}

// Nourishment (owner, 2026-11-04): while a Magus has any stack, each use, an Empower's Persistent damage too, deals the
// +30% additional: stacks are charges, and only the share of uses with one counts. ASSUMED: Empower and Origin Effect
// add up, and the Trait Skill is on its cooldown, shortened by your Cooldown Recovery Speed.
// With Gentle Zephyr only Ultimates lose stacks, and only they get the bonus (owner, 2026-11-04).
// Nourishing Spring Rain (a revived memory): Synthetic Troops take it too while Spirit Magi are out, and lose stacks 2% less often
// for every 1% chance of the Magi's to use Enhanced Skills. ASSUMED: those Magi are at their initial Growth's Stage.
void CalcContext::magusNourishment() {
    const bool onlyUltimates = magusStat("NoNourishmentBonus") > 0.0;
    const bool troopsToo = !magus && !build.magi.inMap.empty() && magusStat("NourishTroops") > 0.0 && !onlyUltimates;
    double loss = magusStat("NourishmentLoss");
    if (troopsToo) {
        const double enhanced = magusStat("EnhancedChanceZero") > 0.0 ? 0.0
                                : std::clamp((magiGrowth() >= 200.0 ? 30.0 : 0.0) + db.sum(ModType::Base, {"EnhancedSkillChance"}, magusCtx), 0.0, 100.0);
        loss = std::max(0.0, loss - magusStat("NourishTroopsLessLoss") * enhanced);
    }
    if ((magus || troopsToo) && magusStat("NourishmentGain") > 0.0 && magusStat("NourishmentDamage") > 0.0) {
        double uses = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const MainSkill::MinionSkill& ms = s.minions.skills[i];
            if (!onlyUltimates || ms.ultimate) uses += perSecond[i] * (ms.enhanced ? useHits(ms) / ms.sharedHits : 1.0);
        }
        const double interval = nourishInterval();
        double held = 0.0;
        const double share = nourishedShare(uses, interval, static_cast<int>(magusStat("NourishmentGain")),
                                            static_cast<int>(magusStat("NourishmentMaxStacks")), loss / 100.0,
                                            magusStat("NourishmentLossPerStack") / 100.0, &held);
        EvalContext empowerCtx = ctx;
        empowerCtx.skillTags |= bit(SkillTag::Empower);
        const double effect = 1.0 + magusStat("NourishmentEmpowerShare") / 100.0 * db.sum(ModType::Increased, {"EmpowerEffect"}, empowerCtx) / 100.0 +
                              magusStat("NourishmentOriginShare") / 100.0 * db.sum(ModType::Increased, {"OriginEffect"}, ctx) / 100.0;
        const double bonus = magusStat("NourishmentDamage") * effect * share;
        if (magus) naturesParty(held, share, effect, onlyUltimates);
        if (onlyUltimates) {
            ultimateBonus = bonus;
        } else {
            Mod m = builtin("Damage", ModType::Additional, bonus, "Nourishment");
            m.requiredTags = troopTags;
            troopDb.add(std::move(m));
        }
        traitStat(r, "Nourished uses", traitPercent(share),
                  {{"Stacks gained", std::format("{:g} every {:.3g} s", magusStat("NourishmentGain"), interval)}, {"Additional damage on average", std::format("{:+.1f}%", bonus)}});
        r.breakdown.add("Troops", std::format("Nourishment: {:g} stacks every {:.3g} s, on {:.0f}% of uses: +{:.1f}% additional damage on average",
                                              magusStat("NourishmentGain"), interval, share * 100.0, bonus));
    }
}

// Nature's Party (a revived memory of Growing Breeze): Nourishment's additional base effects, by Magus, each stack adding.
// ASSUMED: they take the same effect bonuses as its damage; the averages count the stacks held on average; the Frostbite Rating
// is the Frost Magus' own; Armor is yours, as World Within's. The Thunder Magus' Numbed is on the dummy from the load
// (load/Minions.cpp). With Gentle Zephyr only Ultimates get them. The Life and Energy Shield are left out; the damage
// transferred to a Rock Magus is in Defence.cpp.
void CalcContext::naturesParty(double held, double share, double effect, bool onlyUltimates) {
    const double stacks = held * effect;
    if (stacks <= 0.0) return;
    auto give = [&](const char* stat, ModType type, double value, DamageTypeMask types = 0) {
        if (value == 0.0) return;
        Mod m = builtin(stat, type, value, "Nature's Party");
        m.requiredTags = troopTags | (onlyUltimates ? bit(SkillTag::Ultimate) : TagMask{0});
        m.damageTypes = types;
        troopDb.add(std::move(m));
        r.breakdown.add("Troops", std::format("Nature's Party: {:.3g} Nourishment stacks held: {:+.4g} {}", held, value, stat));
    };
    if (s.is("Summon Frost Magus") && cfg.flag("frostbitten") && r.frostbiteRating > 0.0) {
        const double each = magusStat("NourishFrostbite");
        double cap = kFrostbiteRatingCap;
        for (const Mod& m : db.mods())
            if (m.stat == "FrostbiteRatingCap" && db.applies(m, ctx)) cap = std::max(cap, m.value);
        const bool ownVar = cfg.var("frostbite rating") == r.frostbiteRating;
        r.frostbiteRating = std::max(r.frostbiteRating, std::min(cap, r.frostbiteRating + each * stacks));
        if (ownVar) cfg.vars["frostbite rating"] = r.frostbiteRating;
        if (each > 0.0) r.breakdown.add("Troops", std::format("Nature's Party: {:.3g} Nourishment stacks held: Frostbite Rating {:.4g}", held, r.frostbiteRating));
    } else if (s.is("Summon Thunder Magus") && cfg.flag("numbed")) {
        give("Damage", ModType::Additional, magusStat("NourishLightning") * stacks, bit(DamageType::Lightning));
    } else if (s.is("Summon Fire Magus")) {
        give("CritHitDamage", ModType::Additional, magusStat("NourishCritDamage") * stacks);
        give("CritRating", ModType::Increased, magusStat("NourishCritRating") * stacks);
    } else if (s.is("Summon Rock Magus")) {
        const double added = std::min(magusStat("NourishArmorCap"), magusStat("NourishArmor") / 100.0 * r.defences.armor) * stacks;
        for (const char* stat : {"AddedDamageMin", "AddedDamageMax"}) give(stat, ModType::Base, added, bit(DamageType::Physical));
    } else if (s.is("Summon Erosion Magus") && magusStat("NourishDeterioration") > 0.0 && !onlyUltimates) {
        deteriorating = share;
    }
}

// The Growth of the Spirit Magi out, for a skill that is not theirs: the main Magus' own, else their initial Growth (ASSUMED).
double CalcContext::magiGrowth() {
    const EvalContext magi{bit(SkillTag::Minion) | bit(SkillTag::SpiritMagus), 0, &cfg, "", nullptr};
    const double other = build.magi.inMap.empty() ? 0.0 : 100.0 + db.sum(ModType::Base, {"MagusGrowth"}, magi);
    return cfg.varOr("spirit magus growth", other);
}

// Full Bloom (owner, 2026-11-04): 50% of the Magus' speed gain over its card is additional damage, by the skill's Attack or
// Cast Speed: x1.54 speed is +27%. The Ultimate also gets Nourishment under Gentle Zephyr.
void CalcContext::fullBloom() {
    if (magus && magusStat("FullBloom") > 0.0)
        for (std::size_t i = 0; i < n; ++i) {
            const MainSkill::MinionSkill& ms = s.minions.skills[i];
            const EvalContext mc = skillCtx(ms);
            const std::string_view speedStat = (ms.tags & bit(SkillTag::Attack)) ? "AttackSpeed" : "CastSpeed";
            const double gain = (1.0 + troopDb.sum(ModType::Increased, {speedStat, "Speed"}, mc) / 100.0) * troopDb.more({speedStat, "Speed"}, mc) - 1.0;
            if (gain > 0.0) {
                Mod m = builtin("Damage", ModType::Additional, 50.0 * gain, "Full Bloom");
                m.requiredTags = troopTags;
                skillDbs[i].add(std::move(m));
                r.breakdown.add("Troops", std::format("Full Bloom: +{:.1f}% additional damage for {}", 50.0 * gain, ms.name));
            }
            if (ms.ultimate && ultimateBonus > 0.0) {
                Mod m = builtin("Damage", ModType::Additional, ultimateBonus, "Nourishment");
                m.requiredTags = troopTags;
                skillDbs[i].add(std::move(m));
            }
        }
}

// Euphoria (Frost Release; owner's clip, 2026-11-04): each hit of the Magus' other skills takes a step, x1.81 down to
// x1.21 at Lv. 20's 81% and 15, so the bonus is the steps' sum over the hits of a cycle. They all land inside its
// Cold Penetration, which the average buff counts at its uptime: `together` puts that right.
// Summon Erosion Magus' canvas supports (owner, 2026-12-07). While the Empower Skill's buff is up (its uses x its duration),
// Frequent Quake triggers a skill on the dummy every N s, on top of the Magus' own uses and taking none of its time: the
// Base or Enhanced Skill by the Enhanced chance (a triggered Enhanced lands its card's hits once, not a proc's), or with
// Malignant the Ultimate (+1 s to the interval; no Full Bloom needed, no cooldown of its own, its Stage 4 +50% from the
// Empower). Malady: the interval over the triggered skill's cast speed gain on its card, averaged by the Enhanced chance.
// The Empower's own "triggers ... when taking damage" never fires on the dummy (owner's clip, 2026-11-04). Triggered uses
// get the Empower's damage buffs in full, not their averaged share. ASSUMED: they add no ailment rolls.
void CalcContext::magusTriggers() {
    magusTriggered.assign(n, 0.0);
    magusTriggerHits.assign(n, 0.0);
    magusTriggerBoost.assign(n, 1.0);
    if (!magus) return;
    double interval = 0.0, added = 0.0;
    bool ultimate = false, bySpeed = false;
    for (const Mod& m : db.mods()) {
        if (m.skillScope != s.name) continue;
        if (m.stat == "MagusTriggerInterval") interval = m.value;
        if (m.stat == "MagusTriggerIntervalAdd") added += m.value;
        if (m.stat == "MagusTriggersUltimate") ultimate = true;
        if (m.stat == "MagusTriggerCastSpeed") bySpeed = true;
    }
    std::size_t empower = n;
    for (std::size_t i = 0; i < n; ++i)
        if (s.minions.skills[i].empower) empower = i;
    if (interval <= 0.0 || empower == n) return;
    const MainSkill::MinionSkill& e = s.minions.skills[empower];
    const double uptime = std::min(1.0, perSecond[empower] * e.euphoriaSeconds);
    if (uptime <= 0.0) return;
    // Which skills a trigger can be, and each one's share.
    std::vector<double> share(n, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        const MainSkill::MinionSkill& ms = s.minions.skills[i];
        if (ultimate) share[i] = ms.ultimate ? 1.0 : 0.0;
        else if (!ms.empower && !ms.ultimate && !ms.withSummon && !ms.selfDestruct && ms.cooldown <= 0.0)
            share[i] = ms.enhanced ? enhancedChance : 1.0 - enhancedChance;
    }
    double average = 0.0, total = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        if (share[i] <= 0.0) continue;
        const MainSkill::MinionSkill& ms = s.minions.skills[i];
        const double gain = bySpeed && ms.castSpeed > 0.0 ? std::max(1e-9, speeds[i] / ms.castSpeed) : 1.0;
        average += share[i] * (interval + added) / gain;
        total += share[i];
    }
    if (average <= 0.0 || total <= 0.0) return;
    const double rate = total / average * uptime;   // triggers a second, over the fight
    // The Empower's damage buffs, in full while it is up: their full value over the averaged one already in troopDb.
    double effect = 1.0;
    {
        const EvalContext ec = skillCtx(e);
        effect = (1.0 + troopDb.sum(ModType::Increased, {"EmpowerEffect"}, ec) / 100.0) * troopDb.more({"EmpowerEffect"}, ec);
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (share[i] <= 0.0) continue;
        const MainSkill::MinionSkill& ms = s.minions.skills[i];
        magusTriggered[i] = rate * share[i] / total;
        magusTriggerHits[i] = ms.enhanced ? ms.sharedHits : ms.hits;
        EvalContext tc = skillCtx(ms);
        tc.damageTypes = bit(ms.damageType);
        for (Mod m : e.buffs) {
            if (m.type != ModType::Additional || (m.stat != "Damage" && m.stat != "HitDamage")) continue;
            m.requiredTags |= troopTags;
            m.castBuffSeconds = 0.0;
            if (!troopDb.applies(m, tc)) continue;
            const double full = m.value * effect / 100.0;
            magusTriggerBoost[i] *= (1.0 + full) / (1.0 + full * uptime);
        }
        r.breakdown.add("Troops", std::format("{} triggered while {} lasts ({:.0f}% of the time): {:.3g} a second, {:.3g} hits each{}",
                                              ms.name, e.name, uptime * 100.0, magusTriggered[i], magusTriggerHits[i],
                                              magusTriggerBoost[i] > 1.0 ? std::format(", its buffs in full x{:.3f}", magusTriggerBoost[i]) : ""));
    }
}

// Bonuses a minion's hits or casts stack up (owner, 2026-12-23: from the hit rate and the uptime). Each stack lasts its own
// seconds (ASSUMED: a new one does not refresh the others), so a rate of h a second holds min(max, h x seconds).
//   Blazing Spin: the Magus' own hits while the Empower Skill lasts.
//   Bleak Grass: on the dummy, shared by the Magi. An Enhanced use lands its hits together, so the stacks are counted use by
//     use: of the uses in the last 2 s, each a Bleak Grass by its share of them, k of them hold min(4, k x its hits) stacks.
//   Firebird: one stack a cast.
void CalcContext::minionHitStacks() {
    using By = MainSkill::MinionSkill::HitStacks::By;
    auto triggered = [&](std::size_t j) { return j < magusTriggered.size() ? magusTriggered[j] : 0.0; };
    auto hitsOf = [&](std::size_t j) {
        return perSecond[j] * useHits(s.minions.skills[j]) + triggered(j) * (j < magusTriggerHits.size() ? magusTriggerHits[j] : 0.0);
    };
    std::vector<Mod> added;
    for (std::size_t i = 0; i < n; ++i)
        for (const MainSkill::MinionSkill::HitStacks& h : s.minions.skills[i].hitStacks) {
            Mod m = h.mod;
            double held = 0.0;
            if (h.by == By::OwnHitOnEnemy) {
                const double uses = perSecond[i] + triggered(i);
                double all = 0.0;
                for (std::size_t j = 0; j < n; ++j)
                    if (s.minions.skills[j].cooldown <= 0.0) all += perSecond[j] + triggered(j);
                if (uses <= 0.0 || all <= 0.0) continue;
                const double share = std::min(1.0, uses / all), perUse = hitsOf(i) / uses;
                const double window = all * h.seconds * s.minions.troops * alive;
                auto average = [&](int count) {   // (held, x taken) over the uses' chances
                    double chance = std::pow(1.0 - share, count), stacks = 0.0, taken = 0.0;
                    for (int k = 0; k <= count; ++k) {
                        double p = chance;
                        if (share >= 1.0) p = k == count ? 1.0 : 0.0;
                        const double here = std::min(h.max, k * perUse);
                        stacks += p * here;
                        taken += p * std::pow(1.0 + h.mod.value / 100.0, here);
                        if (share < 1.0) chance *= static_cast<double>(count - k) / (k + 1) * share / (1.0 - share);
                    }
                    return std::pair{stacks, taken};
                };
                const int low = static_cast<int>(std::floor(window));
                const double part = window - low;
                const auto [stacksLow, takenLow] = average(low);
                const auto [stacksHigh, takenHigh] = average(low + 1);
                held = (1.0 - part) * stacksLow + part * stacksHigh;
                m.value = ((1.0 - part) * takenLow + part * takenHigh - 1.0) * 100.0;
                r.erosionTakenFromMinions = m.value;
            } else {
                double rate = perSecond[i], up = 1.0;
                if (h.by == By::AnyHitWhileUp) {
                    rate = 0.0;
                    for (std::size_t j = 0; j < n; ++j)
                        if (!s.minions.skills[j].persistent) rate += hitsOf(j);
                    up = std::min(1.0, perSecond[i] * h.whileSeconds);
                }
                held = std::min(h.max, rate * h.seconds) * up;
                m.value *= held;
            }
            if (held <= 0.0) continue;
            m.requiredTags |= troopTags;
            r.breakdown.add("Troops", std::format("{}: {:.3g} stacks held on average: {:+.3g}% ({})", s.minions.skills[i].name, held, m.value, m.stat));
            added.push_back(std::move(m));
        }
    for (const Mod& m : added) {
        troopDb.add(m);
        for (ModDB& own : skillDbs) own.add(m);
    }
}

void CalcContext::euphoria() {
    for (std::size_t i = 0; i < n; ++i) {
        const MainSkill::MinionSkill& ms = s.minions.skills[i];
        if (ms.euphoriaUses <= 0 || perSecond[i] <= 0.0) continue;
        double othersHitRate = 0.0, pen = 0.0;
        for (std::size_t j = 0; j < n; ++j)
            if (j != i) othersHitRate += perSecond[j] * useHits(s.minions.skills[j]);
        const int steps = std::min(ms.euphoriaUses, static_cast<int>(othersHitRate * ms.euphoriaSeconds));
        double sum = 0.0;
        for (int k = 0; k < steps; ++k) sum += std::max(0.0, ms.euphoriaPct - ms.euphoriaStep * k);
        for (const Mod& m : ms.buffs)
            if (m.stat == "Penetration") pen += m.value;
        const double uptime = std::min(1.0, perSecond[i] * ms.euphoriaSeconds);
        const double left = 100.0 - build.enemy.resistance;
        const double together = left > 0.0 ? (left + pen) / (left + pen * uptime) : 1.0;
        const double average = sum / (othersHitRate / perSecond[i]) * together;
        r.breakdown.add("Troops", std::format("Euphoria: {} hits a cycle take {:g}% of steps: +{:.1f}% additional Hit Damage on average",
                                              std::lround(othersHitRate / perSecond[i]), sum, average));
        for (std::size_t j = 0; j < n; ++j)
            if (j != i) {
                Mod m = builtin("HitDamage", ModType::Additional, average, ms.name);
                m.requiredTags = troopTags;
                skillDbs[j].add(std::move(m));
            }
    }
}

SkillDpsResult withEmpowerGrowth(const BuildState& build) {
    SkillDpsResult r = calculateWithCastShares(build);
    // A Spirit Magus with an Empower Skill's Growth: the time up and the time down, each at its own Stage (owner, 2026-11-04).
    if (build.magi.empowerDown) {
        const SkillDpsResult down = calculateMainOnly(*build.magi.empowerDown);
        const double up = build.magi.empowerUptime;
        auto blend = [&](double a, double b) { return up * a + (1.0 - up) * b; };
        r.breakdown.add("Troops", std::format("Empower Growth up {:.0f}% of the time: Growth {:g} (Stage {}) {:.4g} DPS; down: Growth {:g} (Stage {}) {:.4g} DPS",
                                              up * 100.0, build.config.varOr("spirit magus growth", 0.0), build.main.minions.magusStage, r.dps,
                                              build.magi.empowerDown->config.varOr("spirit magus growth", 0.0),
                                              build.magi.empowerDown->main.minions.magusStage, down.dps));
        r.hitDps = blend(r.hitDps, down.hitDps);
        r.dps = blend(r.dps, down.dps);
        r.uncappedDps = blend(r.uncappedDps, down.uncappedDps);
        for (AilmentDps& a : r.ailments) {
            const auto low = std::ranges::find(down.ailments, a.name, &AilmentDps::name);
            a.dps = blend(a.dps, low != down.ailments.end() ? low->dps : 0.0);
        }
    }
    return r;
}

// The Vigilant Life loop (owner, 2026-11-07, and his clip): a Merged Magus loses its Vigilant drain (20%, Happiest Reunion's
// +6%) of Max Life a second and each Whirlwind Tango Ultimate's cost; at 0 it Reconjures, using no skills, until healed to
// full, then goes on (you stay Merged with it). Breeze: 5 on merging, +1 every second while not Reconjuring, -2 every second
// while Reconjuring, Whirlwind Tango's stacks per Ultimate, up to the Max: 10, Breeze's Whisper's +1 per Enhanced Skill (its
// interval) and Blowing Breeze's per Ultimate, both until Reconjuring, and Warmest Vigilance's +1 for every 3.5% of Max Life
// consumed recently (the last 4 s), fractions counted. Breeze's Whisper also restores Life per Enhanced Skill. Stepped
// through time; the result is each stack count's share of the time and the share spent Reconjuring.
// A Magus regenerates 4% of Max Life a second (owner), so the clip's 20% drain empties it in 6.2 s, not 5. ASSUMED: Reconjuring adds
// 30% a second (the clip) plus "While Reconjuring, Spirit Magi regenerate" lines, Config "reconjuring life restoration" sets the 30%;
// Config "merged magus life regeneration" (% a second) adds other regeneration (Nurturing Breeze); stacks above a lowered Max are
// lost; uses come at their average rate.
struct VigilantLoop {
    std::map<int, std::pair<double, double>> byStage;   // stage index -> (share of the time, average stacks)
    double reconjuring = 0.0;
    double cycle = 0.0;   // seconds between Reconjurings (0: never)
    double ultimateCost = 0.0;   // % of Max Life a second the Ultimates' costs take while not Reconjuring
    VigilantTimeline timeline;   // from the merge, each Dummy frame (owner, 2026-11-10)
};

VigilantLoop vigilantLoop(const std::function<int(double)>& stageOf, const std::function<std::pair<double, double>(double)>& rates,
                          const std::function<double(const char*)>& stat, double heal, double regen) {
    constexpr double kStep = 1.0 / 120.0, kWarmup = 60.0, kSpan = 600.0;
    const double drain = stat("VigilantDrain"), gain = stat("BreezeGain"), loss = stat("BreezeLoss"), baseCap = stat("BreezeGainCap");
    const double whisperLife = stat("WhisperLife"), whisperEvery = stat("WhisperInterval"), whisperCap = stat("WhisperCap");
    const double warmestPer = stat("WarmestPer"), warmestCap = stat("WarmestPerCap");
    const double blowingPer = stat("BlowingPer"), blowingCap = stat("BlowingPerCap");
    const double ultimateCost = stat("UltimateLifeCost"), ultimateBreeze = stat("UltimateBreeze");
    double life = 100.0, stacks = stat("VigilantBreeze"), tick = 0.0, enhancedDue = 0.0, ultimateDue = 0.0, lastWhisper = -1e9;
    double whisper = 0.0, blowing = 0.0, ultimatesSince = 0.0, ultimateSpent = 0.0;
    bool reconjuring = false;
    std::deque<std::pair<double, double>> consumed;   // (time, % of Max Life)
    double consumedSum = 0.0, reconjuringTime = 0.0, counted = 0.0, lastStart = -1.0, cycles = 0.0, cycleTime = 0.0;
    VigilantLoop out;
    auto consume = [&](double now, double pct) {
        consumed.emplace_back(now, pct);
        consumedSum += pct;
    };
    constexpr int kStepsPerFrame = 4;   // 1/120 s steps, the Dummy's 1/30 s frames
    out.timeline.settledFrom = kWarmup;
    int step = 0;
    for (double now = 0.0; now < kWarmup + kSpan; now += kStep, ++step) {
        if (step % kStepsPerFrame == 0) {
            out.timeline.stacks.push_back(static_cast<float>(stacks));
            out.timeline.reconjuring.push_back(reconjuring ? 1 : 0);
        }
        while (!consumed.empty() && consumed.front().first <= now - constants::kRecentlySeconds) {
            consumedSum -= consumed.front().second;
            consumed.pop_front();
        }
        tick += kStep;
        const bool second = tick >= 1.0 - 1e-9;
        if (second) tick -= 1.0;
        if (reconjuring) {
            life += (heal + regen) * kStep;
            if (second) stacks = std::max(0.0, stacks - loss);
            if (life >= 100.0) {
                life = 100.0;
                reconjuring = false;
            }
        } else {
            const double spent = drain * kStep;
            life += regen * kStep - spent;
            consume(now, spent);
            if (second) stacks += gain;
            const auto [enhancedRate, ultimateRate] = rates(stacks);
            enhancedDue += enhancedRate * kStep;
            ultimateDue += ultimateRate * kStep;
            for (; enhancedDue >= 1.0; enhancedDue -= 1.0)
                if (whisperEvery <= 0.0 || now - lastWhisper >= whisperEvery - 1e-9) {
                    lastWhisper = now;
                    life += whisperLife;
                    whisper = std::min(whisperCap, whisper + 1.0);
                }
            for (; ultimateDue >= 1.0; ultimateDue -= 1.0) {
                life -= ultimateCost;
                if (now >= kWarmup) ultimateSpent += ultimateCost;
                consume(now, ultimateCost);
                stacks += ultimateBreeze;
                if (blowingPer > 0.0 && ++ultimatesSince >= blowingPer) {
                    ultimatesSince -= blowingPer;
                    blowing = std::min(blowingCap, blowing + 1.0);
                }
            }
            life = std::min(100.0, life);
            if (life <= 0.0) {
                life = 0.0;
                reconjuring = true;
                whisper = blowing = ultimatesSince = 0.0;
                if (now >= kWarmup) {
                    if (lastStart >= 0.0) {
                        cycleTime += now - lastStart;
                        cycles += 1.0;
                    }
                    lastStart = now;
                }
            }
        }
        stacks = std::min(stacks, baseCap + whisper + blowing + (warmestPer > 0.0 ? std::min(warmestCap, consumedSum / warmestPer) : 0.0));
        if (now < kWarmup) continue;
        counted += kStep;
        if (reconjuring) reconjuringTime += kStep;
        else {
            auto& [share, average] = out.byStage[stageOf(stacks)];
            share += kStep;
            average += stacks * kStep;
        }
    }
    for (auto& [k, v] : out.byStage) {
        v.second /= std::max(kStep, v.first);
        v.first /= counted;
    }
    out.reconjuring = reconjuringTime / counted;
    out.cycle = cycles > 0.0 ? cycleTime / cycles : 0.0;
    out.ultimateCost = counted > reconjuringTime ? ultimateSpent / (counted - reconjuringTime) : 0.0;
    return out;
}

// A Merged Magus' Life regeneration, % of Max Life a second (owner, 2026-11-07): the Magi's own 4%, your auras' regeneration
// (Rejuvenation's flat amount against the Magus' Max Life, Precise: Rejuvenation's %) and Minion lines, all times its Life
// Regeneration Speed, which takes Minion lines and Nurturing Breeze's share of yours. Your own regeneration reaches it only through
// Nurturing Breeze's share. ASSUMED: an "additional" bonus counts at the share too.
double magusRegeneration(const BuildState& build) {
    const EvalContext magus{bit(SkillTag::Minion) | bit(SkillTag::SpiritMagus) | build.main.tags, 0, &build.config, build.main.name, nullptr};
    const EvalContext you{0, 0, &build.config, "", nullptr};
    const double share = build.mods.sum(ModType::Base, {"NurturingRegenShare"}, magus) / 100.0;
    double pct = kMagusLifeRegen, flat = 0.0, inc = 0.0, more = 1.0;
    for (const Mod& m : build.mods.mods()) {
        if (m.stat != "LifeRegenPct" && m.stat != "LifeRegenFlat" && m.stat != "LifeRegenSpeed") continue;
        const bool minion = (m.requiredTags & bit(SkillTag::Minion)) != 0;
        const EvalContext& ctx = minion ? magus : you;
        if (!build.mods.applies(m, ctx)) continue;
        const double weight = minion || m.effectStat == "AuraEffect" ? 1.0 : share;
        // A Magus takes your auras in full, also where you take less (Precise: Selfless).
        const double received = m.effectStat == "AuraEffect" ? build.mods.auraReceivedScale(m, ctx) : 1.0;
        const double v = received > 0.0 ? build.mods.effectiveValue(m, ctx) * weight / received : 0.0;
        if (m.stat == "LifeRegenPct") pct += v;
        else if (m.stat == "LifeRegenFlat") flat += v;
        else if (m.type == ModType::Increased) inc += v;
        else if (m.type == ModType::Additional) more *= 1.0 + v / 100.0;
    }
    if (build.magi.maxLife > 0.0) pct += flat / build.magi.maxLife * 100.0;
    return std::max(0.0, pct * (1.0 + inc / 100.0) * more);
}

// The Dummy's Growth row (owner, 2026-11-10): Breeze's Growth at its average (its stacks stay averaged), and the extra
// Growth values where the DPS bends: either side of each Stage, for each Breeze state and with the Empower up or down,
// and every 10 Growth between (the "per N Growth" lines; straight lines between them).
static void publishGrowthCycle(SkillDpsResult& r, const BuildState& build, MagusGrowthCycle cycle,
                        const std::vector<std::pair<double, double>>& breeze) {
    double weight = 0.0, stacks = 0.0;
    for (const auto& [w, s] : breeze) {
        weight += w;
        stacks += w * s;
    }
    const double perBreeze = build.magi.growthPerBreeze, held = weight > 0.0 ? stacks / weight : 0.0;
    const double base = build.magi.growthBase - (build.magi.empowerDown ? cycle.empower : 0.0);
    cycle.base = std::clamp(base + perBreeze * held, 100.0, 1000.0);
    cycle.perBreeze = perBreeze;
    cycle.breezeHeld = held;
    if (cycle.savageUses > 0.0) {
        const double lo = std::min(cycle.savageFrom, cycle.savageTo), hi = std::max(cycle.savageFrom, cycle.savageTo);
        std::vector<double> e{0.0};
        for (double v = lo; v < hi; v += 10.0) e.push_back(v);
        e.push_back(hi);
        for (const auto& [w, s] : breeze)
            for (const double start : {base, base + cycle.empower})
                for (int k = 1; k <= 5; ++k)
                    if (const double at = 100.0 * k - start - perBreeze * s; at > lo && at <= hi) e.insert(e.end(), {at - 0.01, at});
        std::ranges::sort(e);
        e.erase(std::unique(e.begin(), e.end(), [](double a, double b) { return std::abs(a - b) < 1e-6; }), e.end());
        cycle.steps = std::move(e);
    }
    if (cycle.empower > 0.0 || cycle.savageUses > 0.0 || (build.magi.vigilant && perBreeze > 0.0)) r.magusGrowth = std::move(cycle);
}

// A Spirit Magus whose Growth comes and goes (owner, 2026-11-07): Vigilant Breeze's stacks (+6 Growth each with Artificial Moon,
// +16% additional damage each) and Savage Growth's buff. Each Magus counts its own uses: after the buff ends, 8 more give it again,
// for 5 s, its Growth falling in a straight line from +150 to +60 (ASSUMED: straight, counted on 6 steps, uses at their average
// rate). The Merged Magi's Breeze and Reconjuring come from the Life loop; Reconjuring deals nothing. Each combination of Breeze
// and buff is worked out in the state of its Stage at its own Growth, and the DPS averaged by the time.
// The Dummy's Growth row (owner, 2026-11-10): the Empower Skill's Growth with its cast timing, else none.
static MagusGrowthCycle empowerGrowthCycle(const BuildState& build) {
    MagusGrowthCycle g;
    g.base = build.config.varOr("spirit magus growth", 100.0);
    if (!build.magi.empowerDown || build.magi.empowerGrowth <= 0.0) return g;
    for (const BuildState::BuffUptime& u : build.buffUptimes)
        if (u.name == build.magi.empowerGrowthSkill && u.cooldown > 0.0 && u.duration > 0.0) {
            g.base = build.magi.empowerDown->config.varOr("spirit magus growth", g.base);
            g.empower = build.magi.empowerGrowth;
            g.empowerSeconds = u.duration;
            g.empowerCooldown = u.cooldown;
            g.empowerSkill = u.name;
        }
    return g;
}

SkillDpsResult magusGrowthAveraged(const BuildState& build) {
    if (build.magi.growthStages.empty()) {
        SkillDpsResult r = withEmpowerGrowth(build);
        if (!build.magi.growthSet)
            if (MagusGrowthCycle g = empowerGrowthCycle(build); g.empower > 0.0) r.magusGrowth = std::move(g);
        return r;
    }
    const double perBreeze = build.magi.growthPerBreeze;
    const auto& stages = build.magi.growthStages;
    auto at = [&](const BuildState& state, double stacks, double extra) {
        auto set = [&](BuildState& v) {
            v.config.vars["breeze stacks"] = stacks;
            v.config.vars["spirit magus growth"] = std::clamp(v.magi.growthBase + extra, 100.0, 1000.0);
        };
        BuildState v = state;
        set(v);
        if (v.magi.empowerDown) {
            BuildState down = *v.magi.empowerDown;
            set(down);
            v.magi.empowerDown = std::make_shared<const BuildState>(std::move(down));
        }
        return withEmpowerGrowth(v);
    };
    auto stageOf = [&](double extra) {
        int k = 0;
        for (std::size_t i = 0; i < stages.size(); ++i)
            if (extra + 1e-9 >= stages[i].first) k = static_cast<int>(i);
        return k;
    };
    std::vector<SkillDpsResult> first;
    for (const auto& [e, state] : stages) first.push_back(at(*state, 0.0, e));
    const EvalContext magusCtx{bit(SkillTag::Minion) | bit(SkillTag::SpiritMagus), 0, &build.config, build.main.name, nullptr};
    auto stat = [&](const char* name) { return build.mods.sum(ModType::Base, {name}, magusCtx); };
    std::vector<std::string> notes;

    // Breeze: (share of the time, stacks); what is left of the time is Reconjuring.
    std::vector<std::pair<double, double>> breeze{{1.0, build.config.varOr("breeze stacks", 0.0)}};
    std::optional<VigilantTimeline> r0Vigilant;
    if (build.magi.vigilant && !build.config.var("breeze stacks")) {
        const double heal = build.config.varOr("reconjuring life restoration", kReconjuringHeal) + stat("ReconjuringRegen");
        const double regen = magusRegeneration(build) + build.config.varOr("merged magus life regeneration", 0.0);
        const VigilantLoop loop = vigilantLoop(
            [&](double stacks) { return stageOf(perBreeze * stacks); },
            [&](double stacks) {
                const SkillDpsResult& f = first[static_cast<std::size_t>(stageOf(perBreeze * stacks))];
                return std::pair{f.magusEnhancedPerSecond, f.magusUltimatePerSecond};
            },
            stat, heal, regen);
        breeze.clear();
        r0Vigilant = loop.timeline;
        std::string shares;
        for (const auto& [k, v] : loop.byStage) {
            breeze.emplace_back(v.first, v.second);
            shares += std::format("{}{:.0f}% at {:.1f} stacks", shares.empty() ? "" : ", ", v.first * 100.0, v.second);
        }
        notes.push_back(std::format("Vigilant: Reconjuring {:.0f}% of the time{} (heals {:.3g}% of Max Life a second, drains {:.3g}%{}); Breeze: {}",
                                    loop.reconjuring * 100.0, loop.cycle > 0.0 ? std::format(", every {:.3g} s", loop.cycle) : "",
                                    heal + regen, stat("VigilantDrain") - regen,
                                    loop.ultimateCost > 0.0 ? std::format(" and {:.3g}% for its Ultimates", loop.ultimateCost) : "",
                                    shares.empty() ? "none" : shares));
    }
    // Savage Growth's buff: (share of the time, extra Growth). Config "savage growth extra" holds it at one extra (the Dummy).
    std::vector<std::pair<double, double>> savage{{1.0, 0.0}};
    MagusGrowthCycle cycle = empowerGrowthCycle(build);
    const std::optional<double> savageSet = build.config.var("savage growth extra");
    if (const double uses = stat("SavageGrowthUses"); savageSet) {
        savage = {{1.0, std::max(0.0, *savageSet)}};
    } else if (uses > 0.0) {
        const double perSecond = first[static_cast<std::size_t>(stageOf(0.0))].magusUsesPerSecond;
        const double lasts = stat("SavageGrowthSeconds"), from = stat("SavageGrowthFrom"), to = stat("SavageGrowthTo");
        if (perSecond > 0.0 && lasts > 0.0) {
            const double up = lasts / (lasts + uses / perSecond);
            constexpr int kSteps = 6;
            savage = {{1.0 - up, 0.0}};
            for (int k = 0; k < kSteps; ++k) savage.emplace_back(up / kSteps, from + (to - from) * (k + 0.5) / kSteps);
            cycle.savageUses = uses;
            cycle.savageUsesPerSecond = perSecond;
            cycle.savageSeconds = lasts;
            cycle.savageFrom = from;
            cycle.savageTo = to;
            notes.push_back(std::format("Savage Growth: its buff up {:.0f}% of the time ({:g} uses at {:.3g} a second, then {:g} s), "
                                        "+{:g} Growth falling to +{:g}", up * 100.0, uses, perSecond, lasts, from, to));
        }
    }
    std::vector<std::pair<double, SkillDpsResult>> blend;
    for (const auto& [wb, stacks] : breeze)
        for (const auto& [ws, growth] : savage) {
            if (wb * ws <= 0.0) continue;
            const double extra = perBreeze * stacks + growth;
            blend.emplace_back(wb * ws, at(*stages[static_cast<std::size_t>(stageOf(extra))].second, stacks, extra));
        }
    SkillDpsResult r = blend.empty() ? first.front() : blend.front().second;
    double weighed = 0.0;
    for (const auto& [w, p] : blend) weighed += w;
    blendShares(r, blend);
    for (const std::string& n : notes) r.breakdown.add("Troops", n);
    if (!savageSet) publishGrowthCycle(r, build, std::move(cycle), breeze);
    if (r0Vigilant) {
        double weight = 0.0, stacks = 0.0;
        for (const auto& [w, s] : breeze) {
            weight += w;
            stacks += w * s;
        }
        r0Vigilant->held = weight > 0.0 ? stacks / weight : 0.0;
        r.vigilant = std::move(r0Vigilant);
    }
    r.breakdown.add("Troops", std::format("Growth that comes and goes: {} states, {:.4g} DPS on average over the time{}", blend.size(), r.dps,
                                          weighed < 0.999 ? std::format(" ({:.0f}% of it Reconjuring)", (1.0 - weighed) * 100.0) : ""));
    return r;
}

} // namespace tob::calc
