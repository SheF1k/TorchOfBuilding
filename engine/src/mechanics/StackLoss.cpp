// What a Netherrealm map's affixes take from your stacks (another player's logs, shared with the owner; rulings by the owner,
// 2026-12-25). Blessings.cpp and Buffs.cpp call these where their stacks and ratings are set. As for every other loss, what the
// Config sets stays, permanent "additional" stacks and a fixed Fervor Rating stay ("Permanent Fervor never goes"), and a source
// with no stated rate gives everything back at once. Losses that wait for a monster's hit are not counted (owner: too conditional).

#include "CalcContext.h"

namespace tob::calc {

namespace {
// Group "<Type>,<Type>|...": the types a loss is for, none for all.
bool namesType(const std::string& group, const std::string& type) {
    const std::string types = group.substr(0, group.find('|'));
    return types.empty() || types.find(type) != std::string::npos;
}
constexpr double kBlessingSeconds = 10.0;   // tlidb: every stack refreshed on gaining one
}

// "Every 3 stack(s) of Tenacity Blessing removes 1 stack(s) of Tenacity Blessing.": lost as they are gained (owner), so the share
// of the gains that is kept.
double CalcContext::blessingGainKept(const std::string& t) {
    double kept = 1.0;
    for (const Mod& m : db.mods())
        if (m.stat == "BlessingGainLost" && namesType(m.group, t) && db.applies(m, ctx)) kept *= std::max(0.0, 1.0 - m.value);
    return kept;
}

// "You lose 4 stacks of Blessing every 2 s": 4 of each type (owner). With the gains keeping up, the stacks fall by 4 and fill up
// again evenly; otherwise only what comes in between two losses is ever held. "-58% Blessing Duration for you": a gain refreshes
// every stack, so it only tells when the gains come further apart than the stacks last. ASSUMED: the gains come evenly; Blessing
// Duration on the build's own items is not read, so it does not make up for it.
void CalcContext::loseBlessings(const std::string& t, double rate, double gains, bool configured, double& regular) {
    if (configured || regular <= 0.0) return;
    double lost = 0.0, period = 0.0, longer = 0.0;
    for (const Mod& m : db.mods()) {
        if ((m.stat != "BlessingLostEvery" && m.stat != "BlessingDurationOnMap") || !namesType(m.group, t) || !db.applies(m, ctx)) continue;
        if (m.stat == "BlessingDurationOnMap") {
            longer += m.value;
            continue;
        }
        lost += m.value;
        period = std::stod(m.group.substr(m.group.find('|') + 1));
    }
    if (longer != 0.0) {
        const double seconds = kBlessingSeconds * std::max(0.0, 1.0 + longer / 100.0);
        if (gains * seconds < 1.0) regular = std::min(regular, rate * seconds);
        r.breakdown.add("Buffs", std::format("{} Blessing lasts {:g} s on this map, gained {:.2f} times a second: {:.2f} held on average", t, seconds, gains, regular));
    }
    if (lost > 0.0 && period > 0.0) {
        const double taken = std::min(lost, regular);
        regular = rate * period >= taken ? regular - taken * (taken / rate) / (2.0 * period) : rate * period / 2.0;
        r.breakdown.add("Buffs", std::format("{} Blessing: {:g} stacks lost every {:g} s on this map, {:.2f}/s gained, {:.2f} held on average", t, lost, period, rate, regular));
    }
}

// "When having at least 70 Fervor Rating, you lose 20 Fervor Rating every second": gained slower than that, the Rating stays
// around 70. Gained with no number stated: fast enough.
double CalcContext::drainFervor(double rating, double perSecond, bool fixed) {
    if (fixed || cfg.var("fervor rating")) return rating;
    for (const Mod& m : db.mods()) {
        if (m.stat != "FervorDrain" || !db.applies(m, ctx)) continue;
        if (perSecond > 0.0 && perSecond < m.value) rating = std::min(rating, std::stod(m.group));
    }
    return rating;
}

} // namespace tob::calc
