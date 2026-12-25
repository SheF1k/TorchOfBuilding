// Hits taken over time, with Injury Buffer and recovery (tob/HitSurvival.h).
//
// Injury Buffer (tlidb Injury Buffer; owner's in-game test, 2026-12-22):
// - That % of each Hit Damage taken is not deducted at once but over the next 4 s (tlidb), every 0.5 s (owner). It changes
//   neither the hit nor its size (tlidb), so it splits what is left after mitigation.
// - Sources add, up to 80% (owner: 20% and 5% are 25%). Each hit has its own 4 s, and the delayed part can kill (owner).
// - It is not damage (tlidb), so it does not hold back Energy Shield's charge (tlidb Shield).
// ASSUMED: the 8 deductions are equal, the first 0.5 s after the hit, and leave the pool as the hit does (Mana taken
// before Life, then Energy Shield, then Life).
//
// Recovery meanwhile: Life Regeneration; Energy Shield's base charge, 20% of its max a second from 2 s after the last hit
// (tlidb Shield; charge speed and interval lines are not read yet); Regain and its Restoration Over Time, once an interval.
// ASSUMED: you keep hitting, so Regain comes every interval, the first one interval after the first hit.
// Every hit lands: Evade, Block and Avoid are the averages in Defences::TypeEhp. A Barrier
// (Defences::withBarrier) absorbs its share before Injury Buffer splits the rest, once for the whole fight (ASSUMED).
#include "tob/HitSurvival.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace tob {
namespace {
constexpr int kStepsPerSecond = 100;
constexpr int kBufferTickSteps = kStepsPerSecond / 2, kBufferTicks = 8;   // every 0.5 s for 4 s
constexpr int kRestorationTickSteps = kStepsPerSecond / 10;               // Defences::regainRestorationSeconds
constexpr int kChargeDelaySteps = 2 * kStepsPerSecond;
constexpr double kChargeShare = 0.2;

int toSteps(double seconds) { return std::max(1, static_cast<int>(std::lround(seconds * kStepsPerSecond))); }

// Equal parts, one every `every` steps from `next` on.
struct Parts {
    double each;
    int left, next, every;
};

double due(std::vector<Parts>& parts, int step) {
    double sum = 0.0;
    for (Parts& p : parts)
        if (p.left > 0 && p.next == step) {
            sum += p.each;
            p.next += p.every;
            --p.left;
        }
    std::erase_if(parts, [](const Parts& p) { return p.left <= 0; });
    return sum;
}

class Fight {
public:
    explicit Fight(const Defences& d)
        : d_(d), topLife_(std::max(0.0, d.unsealedLife)), topShield_(std::max(0.0, d.maxEnergyShield)), life_(topLife_),
          shield_(topShield_), mana_(std::max(0.0, d.unsealedMana)),
          barrier_(d.barrierShield) {}

    std::optional<double> run(double hit, int every, int hits) {
        const int last = (hits - 1) * every;
        const int lifeRegain = toSteps(d_.lifeRegainInterval), shieldRegain = toSteps(d_.shieldRegainInterval);
        for (int step = 0; step <= last + kBufferTickSteps * kBufferTicks; ++step) {
            if (step > 0) recover(step);
            take(due(delayed_, step));
            if (step <= last && (step == 0 || step % every == 0)) land(hit, step);
            if (life_ <= 0.0) return static_cast<double>(step) / kStepsPerSecond;
            if (step > 0 && step % lifeRegain == 0)
                regain(life_, topLife_, d_.lifeRegain, d_.lifeRegainAsRestoration, restoringLife_, step);
            if (step > 0 && step % shieldRegain == 0)
                regain(shield_, topShield_, d_.shieldRegain, d_.shieldRegainAsRestoration, restoringShield_, step);
        }
        return std::nullopt;
    }

private:
    void land(double hit, int step) {
        const double absorbed = std::min(barrier_, hit * d_.barrierAbsorption);
        barrier_ -= absorbed;
        hit -= absorbed;
        const double held = hit * d_.injuryBuffer / 100.0;
        take(hit - held);
        if (held > 0.0) delayed_.push_back({held / kBufferTicks, kBufferTicks, step + kBufferTickSteps, kBufferTickSteps});
        lastHit_ = step;
    }
    // The pool's order (Defences::ehpPool): Mana's share while it lasts, then Energy Shield but for what bypasses it.
    void take(double amount) {
        if (amount <= 0.0) return;
        const double fromMana = std::min(mana_, amount * d_.manaBeforeLife);
        mana_ -= fromMana;
        amount -= fromMana;
        const double fromShield = std::min(shield_, amount * (1.0 - d_.energyShieldBypass));
        shield_ -= fromShield;
        life_ -= amount - fromShield;
    }
    void recover(int step) {
        life_ = std::min(topLife_, life_ + d_.lifeRegenPerSecond / kStepsPerSecond + due(restoringLife_, step));
        const double charge = step > lastHit_ + kChargeDelaySteps ? kChargeShare * topShield_ / kStepsPerSecond : 0.0;
        shield_ = std::min(topShield_, shield_ + charge + due(restoringShield_, step));
    }
    void regain(double& pool, double top, double percent, double asRestoration, std::vector<Parts>& restoring, int step) {
        const double missing = top - pool;
        pool += missing * percent / 100.0;
        if (asRestoration <= 0.0 || missing <= 0.0) return;
        const int ticks = std::max(1, toSteps(d_.regainRestorationSeconds) / kRestorationTickSteps);
        const double each = missing * asRestoration / 100.0 / ticks;
        pool = std::min(top, pool + each);   // the first tick comes at once
        if (ticks > 1) restoring.push_back({each, ticks - 1, step + kRestorationTickSteps, kRestorationTickSteps});
    }

    const Defences& d_;
    double topLife_, topShield_, life_, shield_, mana_, barrier_;
    int lastHit_ = 0;
    std::vector<Parts> delayed_, restoringLife_, restoringShield_;
};

// The biggest hit, up to `most`, that does not kill.
double biggest(const Defences& d, double most, double every, double seconds) {
    double lives = 0.0, dies = most;
    if (!timeOfDeath(d, most * (1.0 - 1e-9), every, seconds)) return most;
    for (int i = 0; i < 40; ++i) {
        const double hit = (lives + dies) / 2.0;
        (timeOfDeath(d, hit, every, seconds) ? dies : lives) = hit;
    }
    return lives;
}
} // namespace

std::optional<double> timeOfDeath(const Defences& d, double hit, double every, double seconds) {
    if (every <= 0.0) return Fight(d).run(hit, 1, 1);
    const int steps = toSteps(every);
    const int length = std::max(1, static_cast<int>(std::lround(seconds * kStepsPerSecond)));
    return Fight(d).run(hit, steps, (length - 1) / steps + 1);
}

HitSurvival hitSurvival(const Defences& d) {
    HitSurvival out;
    if (d.ehpPool <= 0.0 || d.unsealedLife <= 0.0) return out;
    out.impact = d.withBarrier(d.ehpPool / (1.0 - d.injuryBuffer / 100.0));   // at most 80%
    out.full = biggest(d, out.impact, 0.0, 0.0);
    if (d.enemyHitEvery > 0.0) out.repeated = biggest(d, out.full, d.enemyHitEvery, d.enemyFightSeconds);
    return out;
}

} // namespace tob
