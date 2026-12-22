// Shadow Strike's Shadows.
// Steps of CalcContext::run (SkillDps.cpp), in its order; CalcContext.h holds what they share.

#include "CalcContext.h"

namespace tob::calc {

// The Shadows' Tracking Area, where they look for enemies: shown only, the dummy is always inside. Only its own bonuses
// scale it, not Skill Area (tlidb Shadow Strike), except by a card's share: "100% of the increase or decrease on Skill
// Area is also applied to the Tracking Area of this skill's Shadows, up to 100%". The cap is on that share alone (owner,
// 2026-12-22). ASSUMED: the bonuses add up and scale
// the radius directly, as Skill Area does (owner, 2026-11-08).
void CalcContext::shadowTracking() {
    const double bonus = db.sum(ModType::Increased, {"ShadowTrackingArea"}, ctx);
    double shared = 0.0;
    bool capped = false;
    for (const Mod& m : db.mods()) {
        if (m.stat != "ShadowTrackingAreaShare" || !db.applies(m, ctx)) continue;
        const double share = db.sum(ModType::Increased, {"SkillArea"}, ctx) * m.value / 100.0, cap = std::stod(m.group);
        capped = capped || share >= cap;
        shared += std::min(share, cap);
    }
    const double total = bonus + shared;
    r.breakdown.add("Shadows", std::format("Shadow Tracking Area: {:+.4g}% ({:+.4g}% from Skill Area{}, {:+.4g}% from its own bonuses), "
                                           "{:.4g} m around you", total, shared, capped ? " (max)" : "", bonus,
                                           constants::kShadowTrackingRadius * std::max(0.0, 1.0 + total / 100.0)));
}

// Shadows (tlidb Shadow Strike manual, owner 2026-10-28): Shadow Quantity Shadows (none by default) attack with
// each cast, using the same skill and hits (both thrusts, Icy Blades), the same crits, ailments and on-hit effects.
// On one enemy the first Shadow deals full damage and each further one -70% additional. "Shadow Damage" bonuses
// reach only the Shadows' hits. ASSUMED: their ailments carry the same share as their hits (as the Shotgun
// Effect's later hits do).
void CalcContext::shadowAttacks() {
    const double shadows = std::max(0.0, base("ShadowQuantity"));
    if (shadows > 0.0) {
        shadowTracking();
        const double hitInc = db.sum(ModType::Increased, {"Damage", "HitDamage"}, ctx);
        const double shadowScale = (1.0 + (hitInc + db.sum(ModType::Increased, {"ShadowDamage"}, ctx)) / 100.0) /
                                   (1.0 + hitInc / 100.0) * db.more({"ShadowDamage"}, ctx);
        // A fractional count (a chance for more Shadows, averaged) fills the first, full-damage Shadow first.
        const double weight = (std::min(shadows, 1.0) + kShadowLaterHit * std::max(0.0, shadows - 1.0)) * shadowScale;
        // Recourse (owner): every hit adds a stack, and each Nth hit is a Shadow's with the bonus: per cast,
        // (1 + Shadows) hits per part, so the bonus lands on (1 + Shadows) / N of an average Shadow hit per part.
        double recourse = 0.0;
        if (const Mod* every = db.findOverride("RecourseHits", ctx); every && every->value > 0.0) {
            recourse = base("RecourseBonus") / 100.0 * (1.0 + shadows) / every->value * weight / shadows;
            r.breakdown.add("Shadows", std::format("Recourse: every {:g} hits a Shadow's hit deals +{:g}%: +{:.3f} hits' "
                                                   "worth per cast", every->value, base("RecourseBonus"), recourse));
        }
        r.hitsPerCast *= 1.0 + weight + recourse;
        shadowShare = (weight + recourse) / (1.0 + weight + recourse);
        shadowCount = shadows;
        r.shadowCount = shadows;
        r.shadowScale = shadowScale;
        projectiles *= 1.0 + shadows;   // hits landing per cast, for ailments and on-hit effects
        r.breakdown.add("Shadows", std::format("{:g} Shadows attack with each cast: the first at full damage, the rest at "
                                               "{:g}%, Shadow Damage x{:.3f}: x{:.3f} damage per cast",
                                               shadows, kShadowLaterHit * 100.0, shadowScale, 1.0 + weight + recourse));
    }
}

} // namespace tob::calc
