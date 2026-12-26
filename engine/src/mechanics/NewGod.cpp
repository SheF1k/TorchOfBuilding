// The New God (Pedigree of Gods' core talents; owner's hovers, 2026-12-23): "All Six Gods' Blessings the character has,
// including Tenacity Blessing, Agility Blessing, Focus Blessing, Fervor, Blur, and Barrier, will be devoured every 4s."
// Blessings.cpp and Buffs.cpp call these where their stacks and ratings are set; CalcContext.h holds what they share.
// Permanent "additional" stacks and a fixed Fervor Rating stay, and give a talent tied to their devouring nothing (owner,
// 2026-12-23: Dawnbreak with End of War never got the bonus, Fervor gained normally did). ASSUMED: a fixed Blur Rating stays
// too. What the Config sets stays and counts as devoured. Left out: Barrier's devouring (no damage from it) and Blur gained
// only by Reaping.

#include "CalcContext.h"

namespace tob::calc {

// Seconds between two devourings; 0 without a New God talent.
double CalcContext::devourPeriod() {
    for (const Mod& m : db.mods())
        if (m.stat == "DevourBlessings" && db.applies(m, ctx)) return std::stod(m.group);
    return 0.0;
}

// All of what is held taken every `period` s, back at `rate` a second (unbounded: at once): what one taking gets;
// `held` becomes the average held. A configured count stays as it is. `wait`: seconds after a taking without any gain.
double CalcContext::takeEvery(double period, double rate, bool configured, double& held, double wait) {
    if (configured || held <= 0.0) return held;
    const double open = period - wait;
    if (open <= 0.0) return held = 0.0;
    const double taken = std::min(held, rate * open);
    const double fill = held / rate;   // 0 when the rate is unbounded
    held = fill < open ? held * (1.0 - (wait + fill / 2.0) / period) : rate * open * open / (2.0 * period);
    return taken;
}

// Dying Dragon (Tenacity) and Broken Dream (Focus): the next Main Attack / Spell Skills after a devouring are buffed, one
// for each stack devoured, so that share of the uses. ASSUMED: "the next several" is the stacks and no more; every
// attack counts as a use, as for "the next Main Skill" lines; Skill Area is averaged over the uses too.
void CalcContext::devourBlessing(const std::string& t, double rate, bool configured, double& regular) {
    const double period = devourPeriod();
    if (period <= 0.0 || regular <= 0.0) return;
    const double taken = takeEvery(period, rate, configured, regular);
    if (t == "Agility") agilityDevoured = taken;   // Falling Stars
    r.breakdown.add("Buffs", std::format("{} Blessing devoured every {:g} s: {:.2f} stacks, {:.2f} held on average", t, period,
                                         taken, regular));
    const double uses = period * castsPerSecond.value_or(0.0);   // none known in the first pass: every use
    std::vector<Mod> added;   // db.add may move the mods the loop reads
    double share = 0.0;
    for (const Mod& m : db.mods()) {
        if (m.stat != "DevourNextSkills" || !m.group.starts_with(t + "|") || !db.applies(m, ctx)) continue;
        share = uses > taken ? taken / uses : 1.0;
        const std::string stat = m.group.substr(t.size() + 1);
        // A buffed use's chance goes to 100% at most, the others keep the build's.
        const double value = stat == "DoubleDamageChance" ? std::min(m.value, std::max(0.0, 100.0 - base(stat))) : m.value;
        added.push_back(builtin(stat, stat == "HitDamage" ? ModType::Additional : stat == "SkillArea" ? ModType::Increased : ModType::Base,
                                value * share, m.source));
    }
    if (added.empty()) return;
    db.add(added);
    r.breakdown.add("Buffs", std::format("{} Blessing devoured: {:.0f}% of the main skill's uses buffed", t, share * 100.0));
}

// End of War: "After Fervor is devoured, -25% additional Critical Strike Rating for the next 4s. +1% additional damage on
// Critical Strike for every 1 Fervor Rating devoured": as long as the time between two devourings, so always up.
// Returns the average rating held. A fixed rating is not devoured: neither line applies.
double CalcContext::devourFervor(double rating, double perSecond, bool fixed) {
    const double period = devourPeriod();
    if (period <= 0.0 || rating <= 0.0 || fixed) return rating;
    double held = rating;
    // "Unable to gain Fervor for 1.5 s after losing it" (a map's): after something consumes it (owner, 2026-12-25).
    const double taken = takeEvery(period, perSecond > 0.0 ? perSecond : kUnbounded, cfg.var("fervor rating").has_value(), held, base("FervorGainWait"));
    std::vector<Mod> added;   // db.add may move the mods the loop reads
    for (const Mod& m : db.mods()) {
        if (!db.applies(m, ctx)) continue;
        if (m.stat == "DevourFervorCritRating") added.push_back(builtin("CritRating", ModType::Additional, m.value, m.source));
        if (m.stat == "DevourFervorCritDamage") added.push_back(builtin("CritHitDamage", ModType::Additional, m.value * taken, m.source));
    }
    db.add(added);
    r.breakdown.add("Buffs", std::format("Fervor devoured every {:g} s: {:.0f} Rating, {:.0f} held on average", period, taken, held));
    return held;
}

} // namespace tob::calc
