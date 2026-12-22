#pragma once

#include "tob/Defence.h"

#include <optional>

namespace tob {

// How big a hit the character lives through, with Injury Buffer and recovery over time (HitSurvival.cpp). Worked out from
// the finished defences and read by nothing in the DPS: an enemy's hits, not the dummy's, which never hits you (owner,
// 2026-12-22). Amounts are after mitigation, against the pool: divide by TypeEhp::taken and Defences::simulatedCrit() for
// a hit of that type.
struct HitSurvival {
    double impact = 0.0;     // the biggest hit whose undelayed part leaves you alive: pool / (1 - Injury Buffer)
    double full = 0.0;       // ... and that you also live through while the delayed part is deducted
    double repeated = 0.0;   // the biggest one you live through again and again (Defences::enemyHitEvery); 0 when unset
};
HitSurvival hitSurvival(const Defences& d);

// When you die (seconds after the first hit) to hits of `hit` (after mitigation): the first at 0, then one `every`
// seconds for `seconds`; every = 0 is one hit. Runs until the last hit's delayed part is spent. Nothing when you live.
std::optional<double> timeOfDeath(const Defences& d, double hit, double every = 0.0, double seconds = 0.0);

} // namespace tob
