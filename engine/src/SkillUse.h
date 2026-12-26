// "When using a skill" means a cast by hand (owner, 2026-12-26: Surging Inspiration gives nothing on Burst Activation's
// casts, whose card "triggers the supported skill"): what counts as using a skill, by the Activation Media's own words.
#pragma once

#include "tob/Build.h"

#include <algorithm>
#include <string_view>

namespace tob {

// Media that keep using the skill for you: "Automatically use the Supported Attack Skill", "Auto-used supported skills",
// "attempts to use a supported Attack Skill".
inline bool mediumUses(std::string_view medium) {
    constexpr std::string_view kUses[] = {"Activation Medium: Still Attack", "Activation Medium: Motionless", "Activation Medium: Root Attack"};
    return std::ranges::find(kUses, medium) != std::end(kUses);
}

// Media that trigger the skill, so it is not used. The others leave the casting to you ("when you use the supported skill",
// "when channeling the Supported Skill", "cast as a Spell Tangle"). ASSUMED: Preparation's ("prepares") are not used either.
inline bool mediumTriggers(std::string_view medium) {
    constexpr std::string_view kYours[] = {"Activation Medium: Lock On", "Activation Medium: Resonance Activation",
                                           "Activation Medium: Critical Strike", "Activation Medium: Channel", "Activation Medium: Tangle"};
    return !medium.empty() && !mediumUses(medium) && std::ranges::find(kYours, medium) == std::end(kYours);
}

// The calculated skill: not one something else triggers (Burst, Cold Pulse, Nether King's Divinity: autoCast, no medium).
inline bool skillUsed(const MainSkill& s) {
    if (s.triggerCanBurst || (s.autoCast && s.medium.empty())) return false;
    return mediumUses(s.medium) || (!s.neverByHand && !mediumTriggers(s.medium));
}

} // namespace tob
