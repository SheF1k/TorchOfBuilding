#pragma once

#include "tob/Build.h"
#include "tob/Mod.h"

#include <format>
#include <string>

namespace tob {

// What casting a Restoration Skill gives back: one "RestorationHeal" mod, its value the % of Max Life (or points), read by Defence.cpp
// setRestorationSkills and played by HitSurvival.cpp.
struct RestorationHeal {
    std::string name;
    double amount = 0.0;
    bool flat = false;          // points of Life, not %
    double seconds = 0.0;       // given evenly over them; 0: at once
    double every = 0.0;         // s between charges; 0: never charged again
    double charges = 1.0;
    RestorationTrigger trigger{};
    double atLowLife = 1.0;     // times as much when cast at Low Life
    bool sticky = false;        // goes on at full Life
    double moreTaken = 0.0;     // % additional damage taken meanwhile
    double severeCharge = 0.0, severeEvery = 0.0;   // Emergency Aid: charges from a Severe Injury, at most once so many s
    double cooldown = 0.0;      // the least s between two casts, however many charges are left

    Mod mod() const {
        Mod m{};
        m.stat = "RestorationHeal";
        m.type = ModType::Base;
        m.value = amount;
        m.source = name;
        m.group = std::format("{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}", flat ? 1 : 0, seconds, every, charges, trigger.below, atLowLife,
                              sticky ? 1 : 0, moreTaken, static_cast<int>(trigger.on), cooldown, severeCharge, severeEvery, trigger.medium);
        return m;
    }
};

} // namespace tob
