#include "tob/UpgradeSets.h"
#include "tob/Upgrades.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <thread>
#include <tuple>

namespace tob {
namespace {

constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
constexpr double kSame = 1e-7;       // a relative change below this is no change
constexpr double kWorth = 1e-3;      // an option that adds less than this to a set is left out of it
constexpr std::size_t kSmall = 30;   // affixes in the pool, by what they give over an empty place
constexpr std::size_t kWoken = 16;   // and those that do nothing alone, but do with something else
constexpr std::size_t kPlaces = 2;   // places tried for each
constexpr std::size_t kBig = 40;     // items and supports in the pool
constexpr std::size_t kMoreSmall = 12, kMoreWoken = 6, kMoreBig = 12;   // the same for each group after the first
constexpr std::size_t kVersions = 2; // of one item in one place, by its random lines
constexpr std::size_t kWakers = 6;   // items and supports whose partners are looked for one by one
constexpr std::size_t kLanes[] = {16, 8, 6, 4};   // sets carried on from size 1, 2, 3, 4 and up
constexpr std::size_t kShown = 4;    // sets given of each size
constexpr double kKept = 0.05;       // points a rule may be missed by: rounding
constexpr std::size_t kLawful = 16;  // with rules: items and supports in the pool that break none
constexpr std::size_t kMends = 6;    // changes tried to mend a set that breaks one: this many that do it at once, and in part

constexpr std::size_t kStackTries = 16;   // sets worked out to stack the best single changes

using Key = std::vector<int>;

struct State {
    Key options;
    double dps = 0.0;
    std::vector<double> margins;   // empty without rules
    double missing() const {       // how far it breaks the rules, together
        double sum = 0.0;
        for (double m : margins)
            if (m < -kKept) sum -= m;
        return sum;
    }
};

bool better(const State& a, const State& b) { return a.dps != b.dps ? a.dps > b.dps : a.options < b.options; }

class Search {
public:
    explicit Search(const UpgradeSearch& s) : s_(s) {}

    UpgradeSets run() {
        step();
        if (const auto now = s_.with({})) {
            out_.base = s_.dps(*now, [&](const std::vector<double>& m) { base_ = m; return true; });
        }
        ++out_.runs;
        if (!(out_.base > 0.0)) return out_;
        for (std::size_t i = 0; i < s_.options.size(); ++i) all_.push_back(static_cast<int>(i));
        singles();
        stack();
        if (!stopped()) {
            step();
            wake();
        }
        if (!stopped()) grow();
        step();
        for (State& s : stacked_)   // added last, so the search runs as it would without them
            if (seen_.insert(s.options).second) keep(std::move(s));
        report();
        out_.stopped = stopped();
        return std::move(out_);
    }

private:
    const UpgradeOption& at(int i) const { return s_.options[static_cast<std::size_t>(i)]; }
    double single(int i) const { return single_[static_cast<std::size_t>(i)]; }
    bool stopped() const { return s_.cancel && *s_.cancel; }
    void step() {
        if (s_.progress) s_.progress(step_, 4 + std::max(0, s_.maxChanges - 1));
        ++step_;
    }

    // Its DPS, and its margins when there are rules. NaN when it cannot be made, or when `left` more changes cannot mend a
    // rule it breaks: it is then neither given nor carried on, so its DPS is not worked out. `left` -1: its DPS in any case.
    double dpsOf(const std::optional<nlohmann::json>& build, std::vector<double>* margins = nullptr, int left = 0) const {
        if (!build) return kNone;
        return s_.dps(*build, [&](const std::vector<double>& m) {
            if (!margins) return true;
            *margins = m;
            const State s{{}, 0.0, m};
            return left < 0 || most_.empty() || s.missing() == 0.0 || mendable(s, left);
        });
    }

    // make(i)'s DPS for 0 to count - 1, side by side; NaN for one that cannot be made or was not reached.
    // `margins`: each one's, when there are rules; `left`: how many changes can still be added to i.
    std::vector<double> each(std::size_t count, const std::function<std::optional<nlohmann::json>(std::size_t)>& make,
                             std::vector<std::vector<double>>* margins = nullptr, const std::function<int(std::size_t)>& left = {}) {
        if (margins) margins->assign(count, {});
        std::vector<double> value(count, kNone);
        std::atomic<std::size_t> next{0};
        auto work = [&] {
            if (s_.onThread) s_.onThread();
            useOneThread();
            for (std::size_t i; !stopped() && (i = next++) < count;) {
                try {
                    value[i] = dpsOf(make(i), margins ? &(*margins)[i] : nullptr, left ? left(i) : 0);
                } catch (const std::exception&) {   // a build that cannot be worked out is no upgrade
                }
            }
        };
        std::vector<std::thread> threads;
        const std::size_t n = std::min<std::size_t>(count, static_cast<std::size_t>(std::max(1, s_.threads)));
        for (std::size_t t = 0; t < n; ++t) threads.emplace_back(work);
        for (std::thread& t : threads) t.join();
        out_.runs += count;
        return value;
    }

    // Each option alone, and what it gives over its place emptied (own_): that leaves out what it would replace.
    void singles() {
        step();
        single_ = each(all_.size(), [&](std::size_t i) { return s_.with({static_cast<int>(i)}); }, &alone_);
        std::vector<std::string> places;
        for (const UpgradeOption& o : s_.options) places.push_back(o.place);
        std::sort(places.begin(), places.end());
        places.erase(std::unique(places.begin(), places.end()), places.end());
        const std::vector<double> empty = each(places.size(), [&](std::size_t i) { return s_.without(places[i]); });
        for (int i : all_) {
            const double from = empty[static_cast<std::size_t>(std::lower_bound(places.begin(), places.end(), at(i).place) - places.begin())];
            own_.push_back(from > 0.0 ? single(i) / from - 1.0 : kNone);
            if (!std::isnan(single(i))) keep({{i}, single(i), alone_[static_cast<std::size_t>(i)]});
        }
    }

    // The best single changes made one after another, each kept when it adds DPS: a handful of runs, also after a stop, so
    // a search cut short never gives less than that. One the margins say breaks a rule further is not tried.
    void stack() {
        std::vector<int> order;
        for (int i : all_)
            if (single(i) > out_.base * (1.0 + kSame)) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return single(a) != single(b) ? single(a) > single(b) : a < b; });
        State now{{}, out_.base, base_};
        std::size_t tries = 0;
        for (int i : order) {
            if (static_cast<int>(now.options.size()) >= s_.maxChanges || tries >= kStackTries) break;
            if (std::ranges::any_of(now.options, [&](int o) { return at(o).place == at(i).place; })) continue;
            State then = now;
            for (std::size_t r = 0; r < then.margins.size(); ++r) then.margins[r] += gives(i, r);
            if (then.missing() > now.missing() + kKept) continue;
            Key k = now.options;
            k.insert(std::ranges::upper_bound(k, i), i);
            if (!now.options.empty()) ++tries;
            then = now.options.empty() ? State{k, single(i), alone_[static_cast<std::size_t>(i)]} : known(k);
            if (!(then.dps > now.dps * (1.0 + kWorth)) || then.missing() > now.missing() + kKept) continue;
            now = std::move(then);
            if (now.options.size() > 1 && now.missing() == 0.0) stacked_.push_back(now);
        }
    }

    // The options that do nothing alone, and which of them do something once others are in. All their lines go on the
    // build at once: one whose absence then changes nothing never matters. The same on top of each big change finds the
    // ones it wakes.
    void wake() {
        std::map<std::string, int> asleep;   // what -> its best place
        for (int i : all_)
            if (!at(i).big && !at(i).lines.empty() && !std::isnan(single(i)) && !(std::abs(own_[static_cast<std::size_t>(i)]) > kSame)) {
                const auto [it, added] = asleep.try_emplace(at(i).what, i);
                if (!added && single(i) > single(it->second)) it->second = i;
            }
        std::vector<int> sleepers;
        for (const auto& [what, i] : asleep) sleepers.push_back(i);
        if (sleepers.empty()) return;
        // The build with `options` and every sleeper's lines, but not those of `left`.
        auto awake = [&](const Key& options, int left) -> std::optional<nlohmann::json> {
            std::optional<nlohmann::json> b = s_.with(options);
            if (!b) return b;
            nlohmann::json& extra = (*b)["extra_lines"];
            if (!extra.is_array()) extra = nlohmann::json::array();
            for (int i : sleepers)
                if (i != left)
                    for (const std::string& l : at(i).lines) extra.push_back(l);
            return b;
        };
        const std::size_t n = sleepers.size();
        const std::vector<double> plain = each(n + 1, [&](std::size_t k) { return awake({}, k < n ? sleepers[k] : -1); });
        for (std::size_t k = 0; k < n; ++k)
            if (std::abs(plain[k] / plain[n] - 1.0) > kSame) woken_.push_back({sleepers[k], std::abs(plain[k] / plain[n] - 1.0)});

        std::vector<int> big = bigOnes(all_.size(), all_.size());
        std::set<std::string> once;   // each in its best place
        std::erase_if(big, [&](int i) { return !once.insert(at(i).what).second; });
        const std::vector<double> with = each(big.size(), [&](std::size_t k) { return awake({big[k]}, -1); });
        std::vector<std::pair<double, int>> wakers;   // how much more the sleepers give with it than without it
        for (std::size_t k = 0; k < big.size(); ++k)
            if (const double more = (with[k] / single(big[k])) / (plain[n] / out_.base) - 1.0; more > kWorth) wakers.push_back({more, big[k]});
        std::sort(wakers.begin(), wakers.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        if (wakers.size() > kWakers) wakers.resize(kWakers);
        if (wakers.empty() || stopped()) return;
        const std::vector<double> less = each(wakers.size() * (n + 1), [&](std::size_t k) {
            return awake({wakers[k / (n + 1)].second}, k % (n + 1) < n ? sleepers[k % (n + 1)] : -1);
        });
        std::vector<Key> starts;
        for (std::size_t w = 0; w < wakers.size(); ++w) {
            const double full = less[w * (n + 1) + n];
            std::vector<std::pair<double, int>> partners;
            for (std::size_t k = 0; k < n; ++k)
                if (const double loss = 1.0 - less[w * (n + 1) + k] / full; loss > kWorth) partners.push_back({loss, sleepers[k]});
            std::sort(partners.rbegin(), partners.rend());
            if (partners.size() > 4) partners.resize(4);
            for (std::size_t a = 0; a < partners.size(); ++a) {
                woken_.push_back({partners[a].second, partners[a].first});
                starts.push_back({wakers[w].second, partners[a].second});
                for (std::size_t b = a + 1; b < partners.size(); ++b)
                    starts.push_back({wakers[w].second, partners[a].second, partners[b].second});
            }
        }
        tryAll(std::move(starts));
    }

    // The big options, most DPS first.
    std::vector<int> bigOnes(std::size_t most, std::size_t mostOfMore) const {
        std::vector<int> big;
        for (int i : all_)
            if (at(i).big && !std::isnan(single(i))) big.push_back(i);
        std::sort(big.begin(), big.end(), [&](int a, int b) { return single(a) != single(b) ? single(a) > single(b) : a < b; });
        std::map<std::pair<std::string, std::string>, std::size_t> versions;   // a legendary's random lines: its best few
        std::erase_if(big, [&](int i) { return ++versions[{at(i).place, at(i).what}] > kVersions; });
        // With rules, also the best that break none by themselves.
        std::size_t lawful = 0;
        std::vector<int> out, more;
        std::map<int, std::size_t> taken;
        for (int i : big) {
            if (taken[at(i).group] < (at(i).group == 0 ? most : mostOfMore)) out.push_back(i), ++taken[at(i).group];
            else if (s_.rules && lawful < kLawful && lawfulAlone(i)) more.push_back(i), ++lawful;
        }
        out.insert(out.end(), more.begin(), more.end());
        return out;
    }

    // What each set is tried with next: the best affixes and the woken ones, in their best few places, and the big ones.
    std::vector<int> pool() const {
        std::map<std::string, std::vector<int>> places;
        std::map<std::string, double> worth;
        for (int i : all_) {
            if (at(i).big || std::isnan(single(i))) continue;
            places[at(i).what].push_back(i);
            double& w = worth[at(i).what];
            if (const double own = own_[static_cast<std::size_t>(i)]; own > w) w = own;
        }
        std::vector<std::pair<double, std::string>> order, woken;
        for (const auto& [what, w] : worth)
            if (w > kSame) order.push_back({w, what});
        for (const auto& [i, w] : woken_) woken.push_back({w, at(i).what});
        std::vector<int> out = bigOnes(kBig, kMoreBig);
        std::set<std::string> in;
        for (auto [list, most, mostOfMore] : {std::tuple{&order, kSmall, kMoreSmall}, std::tuple{&woken, kWoken, kMoreWoken}}) {
            std::sort(list->rbegin(), list->rend());
            std::map<int, std::size_t> taken;
            for (const auto& [w, what] : *list) {
                std::vector<int>& spots = places[what];
                const int group = at(spots.front()).group;
                if (taken[group] >= (group == 0 ? most : mostOfMore) || !in.insert(what).second) continue;
                ++taken[group];
                std::sort(spots.begin(), spots.end(), [&](int a, int b) { return single(a) != single(b) ? single(a) > single(b) : a < b; });
                std::size_t lawful = 0;   // with rules, as many more places where it breaks none
                for (std::size_t k = 0; k < spots.size(); ++k)
                    if (k < kPlaces || (s_.rules && lawful < kPlaces && lawfulAlone(spots[k]) && ++lawful)) out.push_back(spots[k]);
            }
        }
        return out;
    }

    void keep(State s) {
        auto& of = bySize_[s.options.size()];
        of.push_back(std::move(s));
    }

    // Works out each set not seen yet, and keeps it.
    void tryAll(std::vector<Key> sets) {
        std::erase_if(sets, [&](Key& k) {
            std::sort(k.begin(), k.end());
            if (static_cast<int>(k.size()) > std::max(1, s_.maxChanges)) return true;
            for (std::size_t a = 0; a < k.size(); ++a)
                for (std::size_t b = a + 1; b < k.size(); ++b)
                    if (k[a] == k[b] || at(k[a]).place == at(k[b]).place) return true;
            return !seen_.insert(k).second;
        });
        std::vector<std::vector<double>> margins;
        const std::vector<double> value = each(sets.size(), [&](std::size_t i) { return s_.with(sets[i]); }, &margins,
                                               [&](std::size_t i) { return s_.maxChanges - static_cast<int>(sets[i].size()); });
        for (std::size_t i = 0; i < sets.size(); ++i)
            if (!std::isnan(value[i])) keep({std::move(sets[i]), value[i], std::move(margins[i])});
    }

    bool lawfulAlone(int i) const { return State{{i}, 0.0, alone_[static_cast<std::size_t>(i)]}.missing() == 0.0; }

    // What option i does to the margins, on its own; it is taken to do about the same in any set.
    double gives(int i, std::size_t rule) const {
        const std::vector<double>& m = alone_[static_cast<std::size_t>(i)];
        return rule < m.size() && rule < base_.size() ? m[rule] - base_[rule] : 0.0;
    }

    // The changes to try next on a set that breaks a rule: those that should mend it at the least DPS lost, and those that
    // should mend the most of it for later ones to finish.
    std::vector<int> mends(const State& s) const {
        struct Mend {
            double score;
            int option;
        };
        std::vector<Mend> whole, part;
        const double missing = s.missing();
        for (int i : all_) {
            if (std::isnan(single(i)) || std::ranges::any_of(s.options, [&](int o) { return at(o).place == at(i).place; })) continue;
            State then = s;
            for (std::size_t r = 0; r < then.margins.size(); ++r) then.margins[r] += gives(i, r);
            const double left = then.missing(), dps = single(i) / out_.base;
            if (left >= missing - kKept) continue;
            if (left == 0.0) whole.push_back({dps, i});
            part.push_back({(1.0 - left / missing) * dps, i});
        }
        std::vector<int> out;
        std::set<std::pair<std::string, std::string>> in;   // place, what: a legendary's versions once
        for (std::vector<Mend>* list : {&whole, &part}) {
            std::sort(list->begin(), list->end(), [](const Mend& a, const Mend& b) { return a.score != b.score ? a.score > b.score : a.option < b.option; });
            std::size_t taken = 0;
            for (const Mend& m : *list) {
                if (taken >= kMends) break;
                if (!in.insert({at(m.option).place, at(m.option).what}).second) continue;
                out.push_back(m.option);
                ++taken;
            }
        }
        return out;
    }

    // Whether `left` more changes could mend it, each rule taken by itself with the change that gives it most.
    bool mendable(const State& s, int left) const {
        for (std::size_t r = 0; r < s.margins.size(); ++r)
            if (s.margins[r] < -kKept && s.margins[r] + left * most_[r] < -kKept) return false;
        return true;
    }

    // The sets of one size to carry on from: the best, but at most two with the same big changes, so an item that is
    // behind until the rest has adapted to it is still carried on.
    // With rules, as many that keep them all and as many that break one but can be mended.
    std::vector<State> lanes(std::size_t size) {
        if (!s_.rules) return lanes(size, [](const State&) { return true; });
        std::vector<State> out = lanes(size, [](const State& s) { return s.missing() == 0.0; });
        const int left = s_.maxChanges - static_cast<int>(size);
        std::vector<State> broken = lanes(size, [&](const State& s) { return s.missing() > 0.0 && mendable(s, left); });
        out.insert(out.end(), broken.begin(), broken.end());
        return out;
    }

    std::vector<State> lanes(std::size_t size, const std::function<bool(const State&)>& in) {
        std::vector<State>& of = bySize_[size];
        std::sort(of.begin(), of.end(), better);
        const std::size_t most = kLanes[std::min(size, std::size(kLanes)) - 1];
        std::vector<State> out;
        std::map<Key, int> same;
        for (const State& s : of) {
            if (out.size() >= most) break;
            if (!in(s)) continue;
            Key big;
            for (int i : s.options)
                if (at(i).big) big.push_back(i);
            if (++same[big] <= 2) out.push_back(s);
        }
        return out;
    }

    void grow() {
        const std::vector<int> next = pool();
        most_.assign(base_.size(), 0.0);
        for (int i : all_)
            for (std::size_t r = 0; r < base_.size(); ++r)
                if (!std::isnan(single(i))) most_[r] = std::max(most_[r], gives(i, r));
        for (int size = 1; size < s_.maxChanges && !stopped(); ++size) {
            step();
            std::vector<Key> sets;
            for (const State& s : lanes(static_cast<std::size_t>(size))) {
                const auto add = [&](int i) {
                    Key k = s.options;
                    k.push_back(i);
                    sets.push_back(std::move(k));
                };
                // The last change of a set that breaks a rule has to mend it.
                const bool broken = s.missing() > 0.0;
                if (broken) std::ranges::for_each(mends(s), add);
                if (!broken || size + 1 < s_.maxChanges) std::ranges::for_each(next, add);
            }
            tryAll(std::move(sets));
        }
    }

    // The best of each size that are not the same set with one part changed, each with only the options that add to it.
    void report() {
        std::vector<State> picked;
        for (auto& [size, of] : bySize_) {
            std::sort(of.begin(), of.end(), better);
            std::vector<const State*> chosen;
            for (const State& s : of) {
                if (chosen.size() >= kShown || s.dps <= out_.base * (1.0 + kWorth)) break;
                if (s.missing() > 0.0) continue;
                const bool close = std::ranges::any_of(chosen, [&](const State* c) {
                    std::size_t shared = 0;
                    for (int i : s.options)
                        shared += std::ranges::any_of(c->options, [&](int j) { return at(i).what == at(j).what; });
                    return size == 1 ? shared == 1 : shared * 2 > size;
                });
                if (!close) chosen.push_back(&s);
            }
            for (const State* s : chosen) picked.push_back(*s);
        }
        std::set<Key> given;
        for (State& s : picked) {
            UpgradeSet set;
            for (;;) {   // one that adds nothing goes, the least useful first
                set.without.clear();
                set.forRules.clear();
                std::vector<double> usable;   // what is left without it, when that keeps the rules
                for (std::size_t k = 0; k < s.options.size(); ++k) {
                    Key rest = s.options;
                    rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(k));
                    const State left = known(rest);
                    set.without.push_back(left.dps);
                    set.forRules.push_back(left.missing() > 0.0);
                    usable.push_back(set.forRules.back() ? kNone : left.dps);
                }
                const auto most = std::max_element(usable.begin(), usable.end(), [](double a, double b) {
                    return (std::isnan(a) ? -1.0 : a) < (std::isnan(b) ? -1.0 : b);
                });
                if (s.options.size() < 2 || std::isnan(*most) || *most < s.dps * (1.0 - kWorth)) break;
                s.dps = *most;
                s.options.erase(s.options.begin() + (most - usable.begin()));
            }
            if (s.dps <= out_.base * (1.0 + kWorth) || !given.insert(s.options).second) continue;
            set.options = s.options;
            set.dps = s.dps;
            for (int i : s.options) set.alone.push_back(single(i));
            out_.sets.push_back(std::move(set));
        }
        std::stable_sort(out_.sets.begin(), out_.sets.end(), [](const UpgradeSet& a, const UpgradeSet& b) { return a.dps > b.dps; });
    }

    // A set's DPS and margins, worked out now when not known (also after a stop: a handful of runs).
    State known(const Key& k) {
        if (k.empty()) return {k, out_.base, base_};
        if (k.size() == 1) return {k, single(k[0]), alone_[static_cast<std::size_t>(k[0])]};
        ++out_.runs;
        State out{k, kNone, {}};
        try {
            out.dps = dpsOf(s_.with(k), &out.margins, -1);
        } catch (const std::exception&) {
        }
        return out;
    }

    const UpgradeSearch& s_;
    UpgradeSets out_;
    int step_ = 0;
    std::vector<int> all_;
    std::vector<double> single_, own_;
    std::vector<double> base_, most_;            // the margins of the build as it is, and the most one change gives each
    std::vector<std::vector<double>> alone_;     // each option's margins, alone
    std::vector<std::pair<int, double>> woken_;
    std::map<std::size_t, std::vector<State>> bySize_;
    std::set<Key> seen_;
    std::vector<State> stacked_;
};

} // namespace

bool UpgradeSet::needsAll(double base) const {
    if (options.size() < 2) return false;
    return std::ranges::any_of(alone, [&](double d) { return !(d > base * (1.0 + kSame)); });
}

UpgradeSets findUpgradeSets(const UpgradeSearch& search) { return Search(search).run(); }

} // namespace tob
