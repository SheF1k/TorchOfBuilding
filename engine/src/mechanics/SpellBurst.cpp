// Spell Burst: its cap, charge timing, wave bursts and the casts it adds.
// Steps of CalcContext::run (SkillDps.cpp), in its order; CalcContext.h holds what they share.

#include "CalcContext.h"
#include "SkillUse.h"

namespace tob::calc {

// The other skills' uses a second (owner, 2026-11-03): the casts of the skills ticked for Full DPS, each worked out
// as the main skill. ASSUMED: a skill is used once per cast. Only builds with "chance to gain Spell Burst Charge when
// using a skill" have them (BuildState::otherSkillUses). A skill an Activation Medium triggers is not "used" (owner,
// 2026-12-26: Surging Inspiration gives nothing on Burst Activation's casts; "triggers the supported skill").
double CalcContext::otherUses() {
    if (!otherUsesCache) {
        otherUsesCache = 0.0;
        for (const auto& other : build.otherSkillUses) {
            if (!skillUsed(other->main)) continue;
            const SkillDpsResult o = calculateMainSkillDps(*other);
            *otherUsesCache += o.castsPerSecond * o.usedShare;
            r.breakdown.add("Spell Burst", std::format("{} used {:.3g} times a second (Full DPS)", other->main.name, o.castsPerSecond));
        }
    }
    return *otherUsesCache;
}

// "Halves Spell Burst Upper Limit" (ASSUMED: an odd Max Spell Burst rounds down).
void CalcContext::halveSpellBurst() {
    if (flagSet("HalveMaxSpellBurst"))
        if (const double most = std::floor(base("MaxSpellBurst")); most > 0.0)
            db.add(builtin("MaxSpellBurst", ModType::Base, std::floor(most / 2.0) - base("MaxSpellBurst"), "Halves Spell Burst Upper Limit"));
}

// Frozen Ripples: "+1 Max Spell Burst when Movement Speed is not higher than 200% of base": the whole Movement Speed, its
// additional bonuses too, once every buff is in. Until then it holds (the boots' Movement Speed reads Max Spell Burst itself).
void CalcContext::slowSpellBurst() {
    constexpr const char* kOfBase = "movement speed of base";
    if (cfg.var(kOfBase) || std::ranges::none_of(db.mods(), [](const Mod& m) { return m.stat == "MaxSpellBurst" && !m.conditions.empty() && m.conditions.front().var == kOfBase; })) return;
    const auto set = cfg.var("movement speed");
    cfg.vars[kOfBase] = set ? 100.0 + *set : (100.0 + db.sum(ModType::Increased, {"MovementSpeed"}, ctx)) * db.more({"MovementSpeed"}, ctx);
}

// An eruption (a wave) that finds Spell Burst full spends it for "+100% additional Hit Damage for these Fire Bombs
// for each stack consumed" (owner, 2026-11-03): every hit of the part the card names in that wave (all its Comets,
// the Fire Bombs, the Torrents, the Thunderstrike; "Area Damage": all of it). Spell Burst never casts the Terra
// skill (owner), so only the waves spend it. It fills in 2 s at base Charge Speed, plus "chance to gain Spell Burst
// Charge when using a skill" on every skill use (owner, 2026-11-03): the Terra skill's recasts and the casts of the
// other skills ticked for Full DPS (such as a fast Path of Flames). Fills a second / waves a second take Max
// Spell Burst x the bonus. Averaged over the waves, a multiplier on that part (waveBurstPart, "" = all).
void CalcContext::waveBursts() {
    if (!isMain && flagSet("NonMainNoTangleOrBurst")) return;
    for (const Mod& m : db.mods()) {
        if (m.stat != "WaveSpellBurst" || m.value <= 0.0 || r.castsPerSecond <= 0.0 || !db.applies(m, ctx)) continue;
        const double stacks = std::floor(base("MaxSpellBurst"));
        const double recharge = kSpellBurstRechargeSeconds / ((1.0 + db.sum(ModType::Increased, {"SpellBurstChargeSpeed"}, ctx) / 100.0) *
                                                              db.more({"SpellBurstChargeSpeed"}, ctx));
        const double uses = (skillUsed(s) ? terraCastRate : 0.0) + otherUses();
        const double fills = stacks >= 1.0 ? (stacks / recharge + base("SpellBurstChargeOnCast") * uses) / stacks : 0.0;
        const double share = std::min(1.0, fills / r.castsPerSecond);
        waveBurst = 1.0 + share * m.value * stacks / 100.0;
        waveBurstPart = m.group;
        r.breakdown.add("Spell Burst", std::format("Eruptions spend full Spell Burst: {:.0f}% of {:.3g} a second, +{:g}% "
                                                   "additional Hit Damage for {} ({:g} stacks)", share * 100.0, r.castsPerSecond,
                                                   m.value * stacks, m.group.empty() ? "all its hits" : m.group, stacks));
    }
}

double CalcContext::waveBurstFor(std::string part) {
    std::ranges::transform(part, part.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return waveBurstPart.empty() || part == waveBurstPart ? waveBurst : 1.0;
}

// --- Spell Burst timing ----------------------------------------------------------------------------
// tlidb: when fully charged, the next cast consumes every stack and casts the spell that many times.
// Owner (confirmed): a full recharge is 2 s at base speed whatever Max Spell Burst is; burst casts are
// instant; charging starts again after the burst, so a cast rate faster than the recharge waits for
// the next cast after it. The activating cast is one of the burst casts: 3 Spell Burst stacks cast the skill
// exactly 3 times (owner's Chain Lightning test). Tangled, channelled, summon and sentry skills cannot burst.
// tlidb's Chinese manual: skills with a cooldown, triggered skills (cast by an Activation Medium here) and Combo
// skills cannot activate it either, unless a line lets them ("The supported skill can activate Spell Burst").
// Canvas supports can lift it too: Serpent Beam: Torrent (Noble)'s "The Combo Finisher of the supported skill can
// burst" (owner, 2026-10-30). Only the Finisher bursts there (spellCombo in SkillDps.cpp, owner 2026-12-08).
// Worked out before the hit, for lines that count charges consumed.
void CalcContext::spellBurst() {
    if (!isMain && flagSet("NonMainNoTangleOrBurst")) return;
    const TagMask noBurst = bit(SkillTag::Channeled) | bit(SkillTag::Summon) |
                            (flagSet("SentrySpellBurst") ? TagMask{0} : bit(SkillTag::Sentry));   // "Sentries can activate Spell Burst"
    // Activation Medium: Burst Activation is the exception for triggered skills (owner, 2026-10-30; Activation Medium:
    // Spell Burst only triggers a skill when Spell Burst activates). Burst Activation's own rate (a trigger each time Spell Burst is full) is not modelled: the
    // skill keeps its cast rate.
    // Spell Burst never casts a Terra skill (owner, 2026-11-03); their eruptions can spend it instead (Terra canvas
    // supports, above).
    // A cooldown set by a support (Freezing Point's 2 s) blocks it as a card's does (ASSUMED).
    const bool burstBlocked = ((s.cardCooldown > 0.0 || base("SkillCooldownSet") > 0.0 || (s.autoCast && !s.triggerCanBurst) ||
                                (s.tags & bit(SkillTag::Combo))) &&
                               !flagSet("CanActivateSpellBurst")) ||
                              (s.tags & bit(SkillTag::Terra)) ||
                              s.projectiles.stayInterval > 0.0;   // Whirlwind Blade never bursts (owner, 2026-12-08)
    bursts = (s.tags & bit(SkillTag::Spell)) && !(s.tags & noBurst) && !tangled && !burstBlocked &&
             base("MaxSpellBurst") >= 1.0 && r.castsPerSecond > 0.0;
}

namespace {

// "+50% chance to immediately gain 2 stack(s) of Spell Burst Charge when using a skill. Interval: 0.03s": the charges its
// rolls have brought since the last burst, as chances. The interval starts on a proc (owner, 2026-12-26): of casts made at the
// same moment each gets its try until one procs.
struct ChargeRolls {
    struct Line {
        double chance;
        std::size_t stacks;
        std::vector<double> open, procced;   // [c]: c charges (the last entry: full), by whether it procced this moment
    };
    std::vector<Line> lines;
    std::size_t full;

    ChargeRolls(const ModDB& db, const EvalContext& ctx, double charges) : full(static_cast<std::size_t>(charges)) {
        for (const auto& c : db.contributions(ModType::Base, {"SpellBurstChargeOnCast"}, ctx)) {
            const double stacks = std::max(1.0, std::atof(c.mod->group.c_str()));
            Line line{std::clamp(c.value / stacks, 0.0, 1.0), static_cast<std::size_t>(stacks), std::vector<double>(full + 1, 0.0),
                      std::vector<double>(full + 1, 0.0)};
            line.open[0] = 1.0;
            lines.push_back(std::move(line));
        }
    }
    void roll(bool newMoment = true) {
        for (Line& l : lines) {
            std::vector<double> open(full + 1, 0.0), procced(full + 1, 0.0);
            for (std::size_t c = 0; c <= full; ++c) {
                if (newMoment) l.open[c] += l.procced[c];
                else procced[c] += l.procced[c];
                open[c] += l.open[c] * (1.0 - l.chance);
                procced[std::min(full, c + l.stacks)] += l.open[c] * l.chance;
            }
            l.open = std::move(open);
            l.procced = std::move(procced);
        }
    }
    // [c]: the chance to hold c charges from every line together, the last entry full.
    std::vector<double> held() const {
        std::vector<double> out(full + 1, 0.0);
        out[0] = 1.0;
        for (const Line& l : lines) {
            std::vector<double> next(full + 1, 0.0);
            for (std::size_t a = 0; a <= full; ++a)
                for (std::size_t c = 0; c <= full; ++c) next[std::min(full, a + c)] += out[a] * (l.open[c] + l.procced[c]);
            out = std::move(next);
        }
        return out;
    }
    // Charges a cast brings on average, `together` casts at a moment sharing the interval.
    double perCast(int together) const {
        double sum = 0.0;
        for (const Line& l : lines) sum += static_cast<double>(l.stacks) * (1.0 - std::pow(1.0 - l.chance, together)) / together;
        return sum;
    }
};

} // namespace

// Cast times from one burst to the next, on average: the first cast, from the `first`-th on, that finds Spell Burst full.
// Every cast of the burst rolls for charge, the activating one too, after the charges are spent (owner's clip,
// 2026-12-26: with 2 Max Spell Burst and a 50% chance of 2, 21 of 24 bursts refilled on one of their 3 casts), and so
// does each cast after it. A burst's casts are 0.15 s or more apart, past the interval. The recharge adds whole charges (the
// counter in the clip). Triggered casts never roll (otherUses).
double CalcContext::burstSlots(double casts, int first) {
    const double perSlot = burstCharges / burstNatural / casts;   // charges the recharge gives in a cast time
    if (!skillUsed(s) || base("SpellBurstChargeOnCast") <= 0.0) return std::max<double>(first, std::ceil(burstNatural * casts - 1e-9));
    ChargeRolls rolls(db, ctx, burstCharges);
    for (int i = 0; i <= static_cast<int>(burstCharges); ++i) rolls.roll();
    double slots = first;
    for (int k = first; k < 100000; ++k) {
        const double charged = std::floor(perSlot * k + 1e-9);
        const std::vector<double> held = rolls.held();
        double waiting = 0.0;   // the chance that this cast still finds it short
        for (std::size_t c = 0; c < held.size(); ++c)
            if (static_cast<double>(c) + charged < burstCharges) waiting += held[c];
        if (waiting < 1e-9) break;
        slots += waiting;
        rolls.roll(k % castsTogether == 0);   // Illusions' casts come in pairs, the burst's first cast in the first pair
    }
    return slots;
}

// The recharge and the casts a second, with `extraMore` on Spell Burst Charge Speed (Hyper-Resonance while it is
// being worked out).
TOB_NOINLINE std::pair<double, double> CalcContext::burstTiming(double extraMore) {
    // Play Safe: a share of the Cast Speed bonuses (increased) and additional bonuses also count for the charge
    // speed, as their own entries in those buckets. Only the character's Cast Speed: Quick Decision (Cast Speed for
    // the supported skill) did not speed up the charge with Play Safe (owner's in-game test, 2026-10-30).
    const double castShare = base("CastSpeedToBurstCharge") / 100.0;
    double characterCastInc = 0.0;
    for (const auto& c : db.contributions(ModType::Increased, {"CastSpeed", "Speed"}, ctx))
        if (characterOnly(*c.mod)) characterCastInc += c.value;
    // Insatiable Greed: a share of the character's increased Attack Speed bonuses too (as Play Safe's, the character's
    // own: ASSUMED for Attack Speed).
    const double attackShare = base("AttackSpeedToBurstCharge") / 100.0;
    double characterAttackInc = 0.0;
    if (attackShare > 0.0)
        for (const auto& c : db.contributions(ModType::Increased, {"AttackSpeed", "Speed"}, ctx))
            if (characterOnly(*c.mod)) characterAttackInc += c.value;
    const double chargeInc = db.sum(ModType::Increased, {"SpellBurstChargeSpeed"}, ctx) + attackShare * characterAttackInc;
    const double chargeMore = db.more({"SpellBurstChargeSpeed"}, ctx) * extraMore;
    const double castMore = 1.0 + castShare * (db.more({"CastSpeed", "Speed"}, ctx, characterOnly) - 1.0);
    double recharge = kSpellBurstRechargeSeconds /
                      ((1.0 + (chargeInc + castShare * characterCastInc) / 100.0) * chargeMore * castMore);
    if (extraMore == 1.0)
        r.breakdown.add("Spell Burst", std::format("Charge Speed: +{:.4g}% increased (+{:.4g}% of it from Cast Speed, +{:.4g}% from Attack "
                                                   "Speed), x{:.4g} additional, x{:.4g} from additional Cast Speed: a full charge in {:.3f} s",
                                                   chargeInc + castShare * characterCastInc, castShare * characterCastInc,
                                                   attackShare * characterAttackInc, chargeMore, castMore, recharge));
    double casts = r.castsPerSecond;
    // "+50% chance to immediately gain 1 stack(s) of Spell Burst Charge when using a skill" adds charge on top of
    // the recharge (owner, 2026-10-30), rolled by every cast, a burst's own included (burstSlots). The other Full DPS
    // skills' casts roll it too (owner, 2026-11-03). ASSUMED: theirs come in evenly.
    const double perCast = base("SpellBurstChargeOnCast");
    if (perCast > 0.0) recharge = burstCharges / (burstCharges / recharge + perCast * otherUses());
    burstNatural = recharge;
    if (s.triggerCanBurst) {
        // Activation Medium: Burst Activation (owner, 2026-10-30): the skill is only cast when Spell Burst is full,
        // and that cast bursts, so it casts Max Spell Burst + 1 times per recharge and Cast Speed does not count.
        // ASSUMED: the triggered cast is one of the burst casts (as by hand), the attempt always bursts on a dummy,
        // Its casts are triggered, not used, so they never roll charge on cast (owner, 2026-12-26). The other Full DPS
        // skills' hand casts do (owner, 2026-12-10: Path of Flames is cast beside Nether King's Divinity, which works as
        // Burst Activation, to fill Spell Burst faster).
        // The charge in whole frames of 1/30 s: the owner's Ice Lances clip (2026-12-08, a 1.32 s charge) triggers every 40
        // frames, steady, and rounds up: with a 1.74 s charge (52.2 frames) and 4 Max Spell Burst, every 53 frames (the
        // 2026-12-08 20:25 clip; rounding to nearest would give 52). Serpent Beam with Torrent comes 2 frames later each
        // time (spellCombo in SkillDps.cpp).
        constexpr double kFrame = 1.0 / 30.0;
        recharge = std::ceil(recharge / kFrame - 1e-6) * kFrame;
        casts = 1.0 / recharge;
    } else if (perCast > 0.0 && skillUsed(s)) {
        // The average time to a full charge, for what is shown and what does not wait for casts of this skill
        // (burstSlots places the bursts), after the burst's own casts have rolled.
        ChargeRolls rolls(db, ctx, burstCharges);
        for (int i = 0; i <= static_cast<int>(burstCharges); ++i) rolls.roll();
        const std::vector<double> held = rolls.held();
        double left = 0.0;
        for (std::size_t c = 0; c < held.size(); ++c) left += held[c] * (burstCharges - static_cast<double>(c));
        recharge = std::max(1.0 / 30.0, left / (burstCharges / recharge + rolls.perCast(castsTogether) * r.castsPerSecond));
    }
    return std::pair{recharge, casts};
}

// A burst consumes its Max Spell Burst charges and casts the skill one time more than that, every cast counting as cast by
// Spell Burst, the activating one too (owner, 2026-12-08: with 2 Spell Burst the spell casts 3 times; this replaces the
// 2026-10-30 reading of 3 casts for 3 charges).
void CalcContext::spellBurstTiming() {
    burstCharges = std::floor(base("MaxSpellBurst"));
    r.spellBurstCasts = burstCharges >= 1.0 ? burstCharges + 1.0 : 0.0;
    if (flagSet("IngenuityOverload")) {
        const auto [hyper, hyperGroup] = groupOf("HyperResonance");
        const double hyperSeconds = std::atof(hyperGroup.c_str());
        double uptime = 0.0;
        EscapistRates e;
        for (int i = 0; i < 20; ++i) {
            const auto [recharge, casts] = burstTiming(1.0 + hyper / 100.0 * uptime);
            e = escapistRates(burstsFor(recharge, casts), casts, e.overloads);
            uptime = std::min(1.0, hyperSeconds * e.overloads);
        }
        overloadsPerSecond = e.overloads;
        r.whimsyExplosionsPerSecond = e.explosions;
        overShield();   // DefenceStates.cpp
        if (e.explosions > 0.0)
            traitStat(r, "Whimsy Explosion every", traitSeconds(1.0 / e.explosions), {{"Whimsy Essence a second", std::format("{:.1f}", e.whimsyEssence)}});
        if (e.overloads > 0.0)
            traitStat(r, "Ingenuity Overload every", traitSeconds(1.0 / e.overloads), {{"Ingenuity Essence a second", std::format("{:.1f}", e.ingenuity)}});
        if (hyper > 0.0 && uptime > 0.0) traitStat(r, "Hyper-Resonance uptime", traitPercent(uptime));
        r.breakdown.add("Escapist", std::format("Whimsy Essence {:.1f} a second, Whimsy Explosions {:.3f} a second ({:.3f} from Flash "
                                                "of Brilliance), Ingenuity Essence {:.1f} a second: an Ingenuity Overload every {:.2f} s",
                                                e.whimsyEssence, e.explosions, e.flash, e.ingenuity,
                                                e.overloads > 0.0 ? 1.0 / e.overloads : 0.0));
        if (hyper > 0.0 && uptime > 0.0) {
            // Its average over the fight: the extra speed x the share of the time it is up.
            db.add(builtin("SpellBurstChargeSpeed", ModType::Additional, hyper * uptime, "Hyper-Resonance Hypothesis"));
            r.breakdown.add("Escapist", std::format("Hyper-Resonance Hypothesis: +{:g}% additional Spell Burst Charge Speed, up "
                                                    "{:.0f}% of the time", hyper, uptime * 100.0));
        }
    }
    const auto [recharge, casts] = burstTiming(1.0);
    burstRecharge = recharge;
    r.spellBurstRecharge = recharge;
    if (s.autoCast) {
        r.castsPerSecond = casts;
        castsPerBurst = s.triggerCanBurst ? 1.0 : burstSlots(casts, 1);
        r.spellBurstsPerSecond = r.castsPerSecond / castsPerBurst;
        return;
    }
    // Lightning Storm: Raging Storm: the cooldown leaves time for the burst, so no cast is lost to it: a burst puts its storms down at
    // once for one cooldown (owner's test, 2026-12-26: 2 Max Spell Burst, 3 storms).
    if (waitsForCooldown) {
        castsPerBurst = burstSlots(casts, 1);
        r.spellBurstsPerSecond = casts / castsPerBurst;
        return;
    }
    // By hand a burst takes two cast times, whatever Max Spell Burst (owner's Ice Lances clips, 2026-12-08: at 2.09
    // casts a second the next cast comes 57 frames after a burst's first, with 2 and with 4 Max Spell Burst; a cast
    // pressed during a burst does nothing). Charging starts at the burst's first cast, so a burst every
    // max(2, ceil(recharge / cast time)) cast times, one of them lost: the casts you make are one fewer. Charge on cast
    // makes that an average (burstSlots).
    const double slots = burstSlots(casts, 2);
    r.castsPerSecond = casts * (slots - 1.0) / slots;
    castsPerBurst = slots - 1.0;
    r.spellBurstsPerSecond = casts / slots;
}

// Squidnova (Squiddle; owner, 2026-11-11): consuming Spell Burst with at least N Max Spell Burst grants it, a 10 s buff
// of +16% additional Hit Damage for skills cast by Spell Burst. Its "when having Squidnova" lines (+1 Max Spell Burst)
// follow the Config switch "squidnova", on by itself when the build bursts with enough Max Spell Burst (before
// Squidnova's own +1).
void CalcContext::squidnovaSource() {
    const double need = base("SquidnovaSource");
    if (need <= 0.0) return;
    const bool off = cfg.flags.contains("squidnova") && !cfg.flag("squidnova");
    if (!off && std::floor(base("MaxSpellBurst")) >= need) cfg.flags["squidnova"] = true;
}

// Its buff, up while a burst comes at least every 10 s (ASSUMED: each burst refreshes it); "Squidnova Effect" scales the
// 16% (ASSUMED: as Increased).
void CalcContext::squidnovaBuff() {
    if (base("SquidnovaSource") <= 0.0 || !cfg.flag("squidnova")) return;
    constexpr double kSquidnovaSeconds = 10.0, kSquidnovaDamage = 16.0;
    const double uptime = std::min(1.0, kSquidnovaSeconds * r.spellBurstsPerSecond);
    const double value = kSquidnovaDamage * (1.0 + db.sum(ModType::Increased, {"SquidnovaEffect"}, ctx) / 100.0);
    Mod buff = builtin("HitDamage", ModType::Additional, value * uptime, "Squidnova");
    buff.conditions.push_back({"cast by spell burst"});
    db.add(std::move(buff));
    r.breakdown.add("Spell Burst", std::format("Squidnova: +{:.3g}% additional Hit Damage for skills cast by Spell Burst, up {:.0f}% of the "
                                               "time", value, uptime * 100.0));
}

// "When activating Spell Burst, +40% Spell Critical Strike Rating for every 1 Spell Burst Charge stack consumed.
// Lasts 10s. Stacks up to 10 times": one stack per charge consumed (owner, 2026-10-30). ASSUMED: each stack lasts
// its own 10 s, so the stacks held are the charges consumed in that time, up to the cap.
void CalcContext::burstCritRating() {
    for (const Mod& m : db.mods())
        if (m.per && m.per->var.starts_with("spell burst charges consumed in "))
            cfg.vars[m.per->var] = r.spellBurstsPerSecond * burstCharges *
                                   std::atof(m.per->var.substr(std::string("spell burst charges consumed in ").size()).c_str());
}

// Turmoil Burst: its hits cast by Spell Burst inflict Turmoil, "+17% additional damage taken from the supported skill for
// 6s" (tlidb hover), scaled by Turmoil Effect (a step per charge consumed in the last 4 s, burstCritRating's count).
// ASSUMED: up 6 s from each burst, on average, so the skill's casts between bursts gain from it too.
void CalcContext::turmoil() {
    constexpr double kTurmoil = 17.0, kTurmoilSeconds = 6.0;
    const double uptime = std::min(1.0, kTurmoilSeconds * r.spellBurstsPerSecond);
    const double value = kTurmoil * (1.0 + db.sum(ModType::Increased, {"TurmoilEffect"}, ctx) / 100.0);
    if (uptime <= 0.0) return;
    db.add(builtin("DamageTaken", ModType::Additional, value * uptime, "Turmoil"));
    debuffRow("Turmoil");
    r.breakdown.add("Spell Burst", std::format("Turmoil: +{:.4g}% additional damage taken from this skill, up {:.0f}% of the time",
                                               value, uptime * 100.0));
}

void CalcContext::burstCasts() {
    Config burstCfg = cfg;
    burstCfg.flags["cast by spell burst"] = true;
    EvalContext burstCtx = hitCtx;
    burstCtx.config = &burstCfg;
    // A burst cast's own damage lines, and its own roll ("Damage becomes Lucky" when enough charges are consumed).
    double burstScale = (1.0 + db.sum(ModType::Increased, {"Damage", "HitDamage"}, burstCtx) / 100.0) /
                              (1.0 + inc / 100.0) * db.more({"Damage", "HitDamage"}, burstCtx) /
                              db.more({"Damage", "HitDamage"}, hitCtx) *
                              (baseAverage(hitCtx) > 0.0 ? baseAverage(burstCtx) / baseAverage(hitCtx) : 1.0);
    // Prairie Fire (owner, 2026-12-08; his Fire Burst clips): a burst's casts gain a stack each, as a Multistrike chain:
    // the first none, then 1, 2, ... up to the cap; averaged over the burst's casts.
    double chainPer = 0.0, chainCap = 0.0;
    for (const Mod& m : db.mods())
        if (m.stat == "BurstChainDamage" && db.applies(m, burstCtx)) {
            chainPer += m.value;
            chainCap = std::max(chainCap, m.group.empty() ? 4.0 : std::stod(m.group));
        }
    auto chain = [&](double casts) {
        if (chainPer <= 0.0 || casts < 1.0) return 1.0;
        double stacks = 0.0;
        for (int k = 0; k < static_cast<int>(casts); ++k) stacks += std::min<double>(k, chainCap);
        return 1.0 + chainPer / 100.0 * stacks / std::floor(casts);
    };
    const double plainBurstScale = burstScale;
    burstScale *= chain(r.spellBurstCasts);
    if (chainPer > 0.0)
        r.breakdown.add("Spell Burst", std::format("Prairie Fire: +{:g}% a stack, 0 to {:g} stacks along the burst's {:g} casts: x{:.3f} on "
                                                   "average", chainPer, chainCap, r.spellBurstCasts, chain(r.spellBurstCasts)));
    const double normalCasts = r.castsPerSecond - r.spellBurstsPerSecond;
    castsLanding = normalCasts + r.spellBurstsPerSecond * r.spellBurstCasts;
    castDamage = normalCasts + r.spellBurstsPerSecond * r.spellBurstCasts * burstScale;
    if (r.spellBurstsPerSecond > 0.0 && r.spellBurstCasts >= 1.0) {
        r.castsPerBurst = castsPerBurst;
        r.spellBurstScale = burstScale;
    }
    r.breakdown.add("Spell Burst", std::format("{:.3f} s recharge, every {:.0f} casts: {:.3f} bursts/s x {:.0f} casts, "
                                               "burst hits x{:.3f}",
                                               burstRecharge, castsPerBurst, r.spellBurstsPerSecond, r.spellBurstCasts,
                                               burstScale));
    // Ingenuity Overload (Escapist, owner 2026-11-07): one extra Spell Burst at 3x Max Spell Burst each.
    if (overloadsPerSecond > 0.0) {
        // ASSUMED: its 3x Max Spell Burst charges cast one time more, as a plain burst's do.
        const double overloadCasts = overloadsPerSecond * (kOverloadBurstMultiple * burstCharges + 1.0);
        const double overloadScale = plainBurstScale * chain(kOverloadBurstMultiple * burstCharges + 1.0);
        castsLanding += overloadCasts;
        castDamage += overloadCasts * overloadScale;
        if (r.castsPerSecond > 0.0) r.spellBurstExtraPerCast = overloadCasts * overloadScale / r.castsPerSecond;
        r.breakdown.add("Escapist", std::format("Ingenuity Overload: {:.3f} a second x {:g} casts by Spell Burst", overloadsPerSecond,
                                                kOverloadBurstMultiple * burstCharges + 1.0));
    }
}

} // namespace tob::calc
