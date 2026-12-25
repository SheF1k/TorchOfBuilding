// The upgrade-set search (tob/UpgradeSets.h) on made-up options whose best sets are known.
#include "tob/UpgradeSets.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <limits>

using namespace tob;
using Catch::Approx;

namespace {

// A build is the list of what is in each place; `value` reads it.
UpgradeSearch search(std::vector<UpgradeOption> options, std::function<double(const std::vector<std::string>&)> value) {
    UpgradeSearch s;
    s.options = std::move(options);
    s.with = [all = s.options](const std::vector<int>& in) -> std::optional<nlohmann::json> {
        nlohmann::json b = {{"in", nlohmann::json::array()}};
        for (int i : in) b["in"].push_back(all[static_cast<std::size_t>(i)].what);
        return b;
    };
    s.without = [](const std::string&) -> std::optional<nlohmann::json> { return nlohmann::json{{"in", nlohmann::json::array()}}; };
    s.dps = [value](const nlohmann::json& b, const UpgradeSearch::Look&) {
        std::vector<std::string> in;
        for (const char* key : {"in", "extra_lines"})
            if (b.contains(key))
                for (const auto& w : b[key]) in.push_back(w.get<std::string>());
        return value(in);
    };
    return s;
}

bool has(const std::vector<std::string>& in, const char* what) { return std::ranges::find(in, what) != in.end(); }

std::vector<std::string> names(const UpgradeSearch& s, const UpgradeSet& set) {
    std::vector<std::string> out;
    for (int i : set.options) out.push_back(s.options[static_cast<std::size_t>(i)].what);
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace

TEST_CASE("Upgrade sets: an item that loses alone wins with the stat it needs") {
    // The item loses 20%; the stat does nothing without it; together they are x2.4. Forty other stats add 1-5%.
    std::vector<UpgradeOption> options = {{"Helmet", "item", true, {}}, {"Ring", "stat", false, {"stat"}}};
    for (int i = 0; i < 40; ++i) {
        const std::string w = "small " + std::to_string(i);
        options.push_back({"place " + std::to_string(i), w, false, {w}});
    }
    UpgradeSearch s = search(options, [](const std::vector<std::string>& in) {
        double d = 100.0;
        if (has(in, "item")) d *= has(in, "stat") ? 2.4 : 0.8;
        for (const std::string& w : in)
            if (w.starts_with("small ")) d *= 1.01 + 0.001 * std::stoi(w.substr(6));
        return d;
    });
    s.maxChanges = 2;
    const UpgradeSets r = findUpgradeSets(s);
    REQUIRE_FALSE(r.sets.empty());
    CHECK(r.base == Approx(100.0));
    CHECK(names(s, r.sets[0]) == std::vector<std::string>{"item", "stat"});
    CHECK(r.sets[0].dps == Approx(240.0));
    CHECK(r.sets[0].needsAll(r.base));
    CHECK(r.sets[0].alone[0] == Approx(80.0));
    CHECK(r.sets[0].alone[1] == Approx(100.0));
    CHECK(r.sets[0].without[1] == Approx(80.0));
}

TEST_CASE("Upgrade sets: many good options of one group leave the others their places") {
    // Sixty Pactspirits give 50%; one item gives 10%, but x4 with the stat it needs.
    std::vector<UpgradeOption> options = {{"Helmet", "item", true, {}, 0}, {"Ring", "stat", false, {"stat"}, 0}};
    for (int i = 0; i < 60; ++i) options.push_back({"pact", "pact " + std::to_string(i), true, {}, 2});
    UpgradeSearch s = search(options, [](const std::vector<std::string>& in) {
        double d = 100.0;
        if (has(in, "item")) d *= has(in, "stat") ? 4.0 : 1.1;
        for (const std::string& w : in)
            if (w.starts_with("pact ")) d *= 1.5 + 0.001 * std::stoi(w.substr(5));
        return d;
    });
    s.maxChanges = 3;
    const UpgradeSets r = findUpgradeSets(s);
    REQUIRE_FALSE(r.sets.empty());
    CHECK(names(s, r.sets[0]) == std::vector<std::string>{"item", "pact 59", "stat"});
}

TEST_CASE("Upgrade sets: two stats that only work together are found") {
    std::vector<UpgradeOption> options;
    for (int i = 0; i < 30; ++i) {
        const std::string w = "dead " + std::to_string(i);
        options.push_back({"place " + std::to_string(i), w, false, {w}});
    }
    UpgradeSearch s = search(options, [](const std::vector<std::string>& in) {
        return has(in, "dead 7") && has(in, "dead 21") ? 150.0 : 100.0;
    });
    s.maxChanges = 3;
    const UpgradeSets r = findUpgradeSets(s);
    REQUIRE(r.sets.size() == 1);   // what adds nothing is left out of the bigger sets
    CHECK(names(s, r.sets[0]) == std::vector<std::string>{"dead 21", "dead 7"});
}

TEST_CASE("Upgrade sets: one change a place, never more than asked, and what cannot go together stays apart") {
    std::vector<UpgradeOption> options;
    for (int i = 0; i < 12; ++i) {
        const std::string w = "stat " + std::to_string(i);
        options.push_back({"place " + std::to_string(i % 4), w, false, {w}});
    }
    UpgradeSearch s = search(options, [](const std::vector<std::string>& in) {
        double d = 100.0;
        for (const std::string& w : in) d *= 1.05 + 0.01 * std::stoi(w.substr(5));
        return d;
    });
    // The two best, stats 11 and 10, exclude each other though their places differ.
    s.with = [with = s.with](const std::vector<int>& in) -> std::optional<nlohmann::json> {
        if (std::ranges::find(in, 10) != in.end() && std::ranges::find(in, 11) != in.end()) return std::nullopt;
        return with(in);
    };
    s.maxChanges = 3;
    const UpgradeSets r = findUpgradeSets(s);
    REQUIRE_FALSE(r.sets.empty());
    CHECK(names(s, r.sets[0]) == std::vector<std::string>{"stat 11", "stat 8", "stat 9"});
    for (const UpgradeSet& set : r.sets) {
        CHECK(set.options.size() <= 3);
        std::vector<std::string> places;
        for (int i : set.options) places.push_back(options[static_cast<std::size_t>(i)].place);
        std::sort(places.begin(), places.end());
        CHECK(std::ranges::adjacent_find(places) == places.end());
        for (double d : set.without) CHECK(d < set.dps);
    }
}

TEST_CASE("Upgrade sets: a stopped search and a build with no DPS give no sets") {
    std::vector<UpgradeOption> options = {{"a", "x", false, {"x"}}};
    UpgradeSearch s = search(options, [](const std::vector<std::string>& in) { return in.empty() ? 100.0 : 200.0; });
    std::atomic<bool> stop{true};
    s.cancel = &stop;
    CHECK(findUpgradeSets(s).stopped);
    CHECK(findUpgradeSets(s).sets.empty());
    s.cancel = nullptr;
    CHECK(findUpgradeSets(s).sets.size() == 1);
    s.dps = [](const nlohmann::json&, const UpgradeSearch::Look&) { return 0.0; };
    CHECK(findUpgradeSets(s).sets.empty());
}

TEST_CASE("Upgrade sets: rules are kept, and what a strong change breaks is mended by another") {
    // The best item takes 30 points of resistance; a small affix gives 35 back for a little DPS, another 20 for none; the
    // second best item takes nothing.
    std::vector<UpgradeOption> options = {{"Chest", "strong", true, {}}, {"Helmet", "safe", true, {}},
                                          {"Ring|a", "resistance", false, {"resistance"}}, {"Ring|b", "less resistance", false, {"less resistance"}}};
    for (int i = 0; i < 60; ++i) {
        const std::string w = "small " + std::to_string(i);
        options.push_back({"place " + std::to_string(i), w, false, {w}});
    }
    UpgradeSearch s = search(options, [](const std::vector<std::string>& in) {
        double d = 100.0;
        if (has(in, "strong")) d *= 3.0;
        if (has(in, "safe")) d *= 1.5;
        if (has(in, "resistance")) d *= 0.95;
        for (const std::string& w : in)
            if (w.starts_with("small ")) d *= 1.01;
        return d;
    });
    const auto marginOf = [](const nlohmann::json& b) {
        double m = 0.0;
        for (const auto& w : b["in"]) m += w == "strong" ? -30.0 : w == "resistance" ? 35.0 : w == "less resistance" ? 20.0 : 0.0;
        return m;
    };
    s.maxChanges = 2;
    CHECK(names(s, findUpgradeSets(s).sets.at(0)) == std::vector<std::string>{"safe", "strong"});   // no rules
    const auto plain = s.dps;
    // The DPS is asked for with the margins first, and left out where they say it is not needed.
    std::atomic<int> looked{0}, worked{0};
    const auto ruled = [&](std::function<double(const nlohmann::json&)> margin) {
        return [&looked, &worked, margin = std::move(margin), plain](const nlohmann::json& b, const UpgradeSearch::Look& look) {
            ++looked;
            if (!look({margin(b)})) return std::numeric_limits<double>::quiet_NaN();
            ++worked;
            return plain(b, look);
        };
    };
    s.rules = true;
    s.dps = ruled(marginOf);
    for (int most : {1, 2, 3}) {
        s.maxChanges = most;
        const UpgradeSets r = findUpgradeSets(s);
        REQUIRE_FALSE(r.sets.empty());
        for (const UpgradeSet& set : r.sets) CHECK(marginOf(*s.with(set.options)) >= 0.0);
        const std::vector<std::string> best = names(s, r.sets[0]);
        if (most == 1) CHECK(best == std::vector<std::string>{"safe"});
        if (most == 2) {
            CHECK(best == std::vector<std::string>{"resistance", "strong"});
            CHECK(r.sets[0].forRules == std::vector<bool>{false, true});   // it loses DPS, and stays for the rule
            CHECK(r.sets[0].without[1] > r.sets[0].dps);
        }
        if (most == 3) CHECK(best == std::vector<std::string>{"resistance", "safe", "strong"});
    }
    CHECK(worked < looked);
    // Two mends when one is not enough, and nothing when no change can.
    s.dps = ruled([&](const nlohmann::json& b) { return marginOf(b) - (has(b["in"].get<std::vector<std::string>>(), "strong") ? 20.0 : 0.0); });
    CHECK(names(s, findUpgradeSets(s).sets.at(0)) == std::vector<std::string>{"less resistance", "resistance", "strong"});
    s.dps = ruled([](const nlohmann::json&) { return -10.0; });
    CHECK(findUpgradeSets(s).sets.empty());
}

TEST_CASE("Upgrade sets: a search cut short gives at least the best single changes stacked") {
    // Twenty changes worth 1-20% each; the search is stopped as soon as every one has been measured alone.
    std::vector<UpgradeOption> options;
    for (int i = 0; i < 20; ++i) {
        const std::string w = "stat " + std::to_string(i);
        options.push_back({"place " + std::to_string(i), w, false, {w}});
    }
    UpgradeSearch s = search(options, [](const std::vector<std::string>& in) {
        double d = 100.0;
        for (const std::string& w : in) d *= 1.01 + 0.01 * std::stoi(w.substr(5));
        return d;
    });
    std::atomic<bool> stop{false};
    std::atomic<int> calls{0};
    s.dps = [&, plain = s.dps](const nlohmann::json& b, const UpgradeSearch::Look& look) {
        if (++calls == 21) stop = true;   // the build as it is, and the twenty
        return plain(b, look);
    };
    s.cancel = &stop;
    s.threads = 1;
    s.maxChanges = 3;
    const UpgradeSets r = findUpgradeSets(s);
    CHECK(r.stopped);
    REQUIRE_FALSE(r.sets.empty());
    CHECK(names(s, r.sets[0]) == std::vector<std::string>{"stat 17", "stat 18", "stat 19"});
    CHECK(r.sets[0].dps == Approx(100.0 * 1.18 * 1.19 * 1.20));
}
