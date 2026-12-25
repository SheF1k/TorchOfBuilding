#pragma once

#include "tob/Defence.h"

#include <array>
#include <string>
#include <vector>

namespace tob {

struct BuildState;

// How much a Synthetic Troop or Spirit Magus lives through (MinionDefence.cpp). Worked out from the loaded build and your
// finished defences, for showing: the DPS reads only a Minion's Life, Energy Shield and Armor, where a line names them.
struct MinionDefences {
    std::string skill;       // "Summon Machine Guard"
    bool magus = false;
    int level = 0, count = 1;
    double maxLife = 0.0, maxEnergyShield = 0.0;
    double armor = 0.0, armorReduction = 0.0, armorReductionNonPhysical = 0.0;   // reductions: 0-0.8
    Defences::Resistance fire, cold, lightning, erosion;
    double takenLess = 0.0;            // the damage-taken lines of every kind of damage together: this share (0-1) less
    double lifePerSecond = 0.0;        // Life Regeneration and what restores a share of Max Life each second
    double regainPerSecond = 0.0;      // Life and Energy Shield a second from Regain with half of each gone, while it keeps hitting
    double block = 0.0;                // Attack and Spell Block Chance, %
    double lifeLostPerSecond = 0.0;    // what your lines take from it: Friend Nemesis, Mind Control: Enthrall
    // Physical, Fire, Cold, Lightning, Erosion. Infinite: immune.
    struct Type {
        double taken = 1.0;            // damage taken per 1 hit damage
        double maxHit = 0.0, maxCritHit = 0.0;
        double dot = 0.0;              // damage over time it lives through, without Armor
    };
    std::array<Type, 5> types;
    // Hits on you transferred to it: the share (0-1) one of these Minions can get, and the hit on you, of each type and before
    // your mitigation, whose share takes all its Life and Energy Shield (infinite: it gets none, or is immune to damage).
    double transferred = 0.0;
    std::array<double, 5> yourHit{};
};

// One for each skill that summons Troops or Magi, in Skill Slot order. `yours` is read only by lines that name your Max Life or
// Max Energy Shield.
std::vector<MinionDefences> minionDefences(const BuildState& build, const Defences& yours);

} // namespace tob
