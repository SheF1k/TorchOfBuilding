#pragma once

#include <nlohmann/json_fwd.hpp>

#include <atomic>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace tob {

// Upgrade sets (owner, 2026-12-25): the changes to a build that give the most DPS when made together. A swap that does
// nothing, or loses DPS, on its own can be part of the best set (a legendary and the stats it scales with), so ranking
// single swaps misses it. The search knows nothing of gear or skills: the caller lists the options and makes the builds
// (app/UpgradeOptions.h). It is a search, not a proof: a set whose parts all do nothing until three or more of them are
// in can be missed.

struct UpgradeOption {
    std::string place;   // options with the same place exclude each other ("Helmet|prefix|0")
    std::string what;    // what it puts there, wherever that is: the same affix in two places is tried in the best few only
    bool big = false;    // a whole item or a support: judged again after the rest of the build has adapted to it
    std::vector<std::string> lines;   // the modifier lines it gives, to find out what wakes one that does nothing alone
    int group = 0;       // each group has its own places in what is tried together, so 180 Pactspirits do not push gear out
};

struct UpgradeSearch {
    std::vector<UpgradeOption> options;
    // The build with these options in (indexes, ascending); nullopt when they cannot go together. Run on worker threads.
    std::function<std::optional<nlohmann::json>(const std::vector<int>&)> with;
    // The build with that place emptied. Run on worker threads.
    std::function<std::optional<nlohmann::json>(const std::string& place)> without;
    // Its DPS; NaN when it cannot be worked out. With rules, `look` is called first with the build's margins (below): the
    // DPS is not needed (NaN) when it returns false. Run on worker threads.
    using Look = std::function<bool(const std::vector<double>&)>;
    std::function<double(const nlohmann::json&, const Look& look)> dps;
    // Rules a set must keep (owner, 2026-12-25: "make sure my resistance stays capped"): how far the build is above each,
    // below 0 when it breaks it, all in comparable units (points). As far past as it is, not cut off at the rule, so what a
    // change gives counts before it is needed. Changes that break one are still tried, with others that make up for it; only
    // sets that keep them all are given.
    bool rules = false;
    int maxChanges = 5;
    int threads = 4;
    std::function<void()> onThread;                      // called first by each worker thread
    std::function<void(int step, int steps)> progress;   // from the searching thread, as each step begins
    const std::atomic<bool>* cancel = nullptr;           // set: stop, and return what is found so far
};

struct UpgradeSet {
    std::vector<int> options;      // ascending
    double dps = 0.0;
    std::vector<double> alone;     // the DPS with only that option
    std::vector<double> without;   // the DPS with all the others but not it
    std::vector<bool> forRules;    // without it the set breaks a rule
    // An option that gives nothing alone but is worth having here.
    bool needsAll(double base) const;
};

struct UpgradeSets {
    double base = 0.0;
    std::vector<UpgradeSet> sets;   // the best few of each size, most DPS first; every option in one adds to it
    std::size_t runs = 0;           // builds worked out
    bool stopped = false;
};

UpgradeSets findUpgradeSets(const UpgradeSearch& search);

} // namespace tob
