#include "UpgradeTalents.h"

#include "TalentEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <string>

namespace {

constexpr int kColumns = 7, kRowsMost = 5, kMasks = 1 << kRowsMost;
constexpr std::size_t kOthers = 3;    // panels given in place of each page
constexpr int kRounds = 4;            // times a tree is measured again
constexpr double kBetter = 1e-3;      // the page's own points placed again must give this much
constexpr double kStay = 1e-7;        // a point stays where it is when another place gives as much

struct Tree {
    std::vector<int> points;           // of each cell
    std::vector<std::string> cores;    // of each picker, empty for none
    bool operator==(const Tree&) const = default;
};

struct Candidate {
    int page = 0;
    bool same = false;
    bool open = true;   // still getting better
    const nlohmann::json* board = nullptr;
    nlohmann::json panel;   // without its points and core talents
    std::vector<TalentEditor::Cell> cells;
    std::vector<std::vector<std::string>> cores;   // the ones its points reach, by picker
    int total = 0;
    Tree tree, best;
    double score = -std::numeric_limits<double>::infinity();
    double estimate = 0.0;
    std::vector<double> each;   // what a point of each cell was worth so far, the last times most
};

nlohmann::json panelWith(const Candidate& c, const Tree& tree) {
    nlohmann::json panel = c.panel;
    for (std::size_t i = 0; i < c.cells.size(); ++i)
        if (tree.points[i] > 0) panel["nodes"].push_back({c.cells[i].col, c.cells[i].row, tree.points[i]});
    for (const std::string& core : tree.cores)
        if (!core.empty()) panel["core"].push_back(core);
    return panel;
}

int pointsOf(const nlohmann::json& panel) {
    int total = 0;
    for (const auto& n : panel.value("nodes", nlohmann::json::array())) total += n[2].get<int>();
    return total;
}

const nlohmann::json* boardOf(const nlohmann::json& boards, const std::string& slug) {
    for (const auto& b : boards)
        if (b.value("slug", "") == slug) return &b;
    return nullptr;
}

Candidate candidate(const nlohmann::json& board, const nlohmann::json& now, int page, bool same) {
    Candidate c;
    c.page = page;
    c.same = same;
    c.board = &board;
    c.panel = now;
    c.panel["board"] = board.value("slug", "");
    c.panel["nodes"] = nlohmann::json::array();
    c.panel["core"] = nlohmann::json::array();
    c.total = pointsOf(now);
    c.cells = TalentEditor::cells(board, c.panel);
    c.cores = TalentEditor::cores(board, page);
    for (auto& options : c.cores) std::erase_if(options, [&](const std::string& name) { return TalentEditor::coreNeeds(board, name) > c.total; });
    c.tree.points.assign(c.cells.size(), 0);
    c.tree.cores.resize(c.cores.size());
    return c;
}

// What it has now.
Tree treeOf(const Candidate& c, const nlohmann::json& panel) {
    Tree t = c.tree;
    for (const auto& n : panel.value("nodes", nlohmann::json::array()))
        for (std::size_t i = 0; i < c.cells.size(); ++i)
            if (c.cells[i].col == n[0] && c.cells[i].row == n[1]) t.points[i] = n[2].get<int>();
    for (const auto& core : panel.value("core", nlohmann::json::array()))
        for (std::size_t k = 0; k < c.cores.size(); ++k)
            if (std::ranges::find(c.cores[k], core.get<std::string>()) != c.cores[k].end()) t.cores[k] = core.get<std::string>();
    return t;
}

// Every change to a tree that is measured: a talent emptied or filled, then each picker's other core talents.
struct Probe {
    std::size_t candidate = 0;
    int cell = -1, picker = -1;
    std::string core;
};

std::vector<Probe> probesOf(const Candidate& c, std::size_t at) {
    std::vector<Probe> out = {{at, -1, -1, {}}};
    for (int i = 0; i < static_cast<int>(c.cells.size()); ++i) out.push_back({at, i, -1, {}});
    for (int k = 0; k < static_cast<int>(c.cores.size()); ++k)
        for (const std::string& core : c.cores[static_cast<std::size_t>(k)])
            if (core != c.tree.cores[static_cast<std::size_t>(k)]) out.push_back({at, -1, k, core});
    return out;
}

Tree probed(const Candidate& c, const Probe& p) {
    Tree t = c.tree;
    if (p.cell >= 0) {
        int& points = t.points[static_cast<std::size_t>(p.cell)];
        points = points > 0 ? 0 : c.cells[static_cast<std::size_t>(p.cell)].max;
    }
    if (p.picker >= 0) t.cores[static_cast<std::size_t>(p.picker)] = p.core;
    return t;
}

// The candidates' trees measured, and each one's next: the best its points' worths give.
void measure(std::vector<Candidate*>& list, const nlohmann::json& build, const BuildScores& scores) {
    std::vector<Probe> probes;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i]->open) std::ranges::copy(probesOf(*list[i], i), std::back_inserter(probes));
    const std::vector<double> got = scores(probes.size(), [&](std::size_t k) {
        nlohmann::json b = build;
        const Candidate& c = *list[probes[k].candidate];
        b["talents"][static_cast<std::size_t>(c.page)] = panelWith(c, probed(c, probes[k]));
        return b;
    });
    std::size_t k = 0;
    while (k < probes.size()) {
        Candidate& c = *list[probes[k].candidate];
        const double now = got[k];
        if (std::isnan(now)) {   // no tree of it has a score
            c.open = false;
            for (const std::size_t mine = probes[k].candidate; k < probes.size() && probes[k].candidate == mine;) ++k;
            continue;
        }
        if (now > c.score) {
            c.score = now;
            c.best = c.tree;
        }
        std::vector<TalentWorth> worth;
        Tree next = c.tree;
        std::vector<double> bestCore(c.cores.size(), 0.0);
        std::size_t j = k + 1;
        for (; j < probes.size() && probes[j].candidate == probes[k].candidate; ++j) {
            const double change = std::isnan(got[j]) ? 0.0 : got[j] - now;
            if (probes[j].cell >= 0) {
                const std::size_t i = static_cast<std::size_t>(probes[j].cell);
                const TalentEditor::Cell& cell = c.cells[i];
                const int had = c.tree.points[i];
                worth.push_back({cell.col, cell.max, cell.need, cell.after, had > 0 ? -change / had + kStay : change / cell.max});
            } else if (double& most = bestCore[static_cast<std::size_t>(probes[j].picker)]; change > most) {
                most = change;
                next.cores[static_cast<std::size_t>(probes[j].picker)] = probes[j].core;
                if (got[j] > c.score) {   // a page as good as it stands
                    c.score = got[j];
                    c.best = probed(c, probes[j]);
                }
            }
        }
        // Half of what it was around the trees before, or two trees would lead to each other in turn.
        for (std::size_t i = 0; i < worth.size() && i < c.each.size(); ++i) worth[i].each = (worth[i].each + c.each[i]) / 2.0;
        c.each.clear();
        for (const TalentWorth& w : worth) c.each.push_back(w.each);
        next.points = bestTalents(worth, c.total);
        c.estimate = now;
        for (std::size_t i = 0; i < worth.size(); ++i) c.estimate += worth[i].each * (next.points[i] - c.tree.points[i]);
        for (double more : bestCore) c.estimate += more;
        c.open = !(next == c.tree);
        c.tree = std::move(next);
        k = j;
    }
}

constexpr double kNo = -std::numeric_limits<double>::infinity();

// The best way to a number of points and a set of full talents after one column.
struct Step {
    double value = kNo;
    int before = 0, mask = 0;   // the points and the full talents of the column before
    std::array<int, kRowsMost> points{};
};

}  // namespace

std::vector<int> bestTalents(const std::vector<TalentWorth>& talents, int total) {
    std::vector<std::vector<int>> columns(kColumns);
    std::vector<int> bit(talents.size());
    for (int i = 0; i < static_cast<int>(talents.size()); ++i) {
        auto& column = columns[static_cast<std::size_t>(talents[static_cast<std::size_t>(i)].col)];
        bit[static_cast<std::size_t>(i)] = static_cast<int>(column.size());
        column.push_back(i);
    }
    const auto index = [](int points, int mask) { return static_cast<std::size_t>(points * kMasks + mask); };
    const std::size_t states = index(total, kMasks);
    std::vector<std::vector<Step>> steps(kColumns, std::vector<Step>(states));
    std::vector<double> from(states, kNo);
    from[index(0, 0)] = 0.0;
    for (int c = 0; c < kColumns; ++c) {
        const std::vector<int>& column = columns[static_cast<std::size_t>(c)];
        std::vector<Step>& to = steps[static_cast<std::size_t>(c)];
        for (int before = 0; before <= total; ++before)
            for (int mask = 0; mask < kMasks; ++mask) {
                const double start = from[index(before, mask)];
                if (start == kNo) continue;
                Step step{0.0, before, mask, {}};
                // Each talent of the column empty or full, one of them partly filled.
                const std::function<void(std::size_t, int, int, double, bool)> put = [&](std::size_t k, int spent, int full, double value, bool partial) {
                    if (k == column.size()) {
                        Step& s = to[index(before + spent, full)];
                        if (value > s.value) {
                            s = step;
                            s.value = value;
                        }
                        return;
                    }
                    step.points[k] = 0;
                    put(k + 1, spent, full, value, partial);
                    const TalentWorth& t = talents[static_cast<std::size_t>(column[k])];
                    if (before < t.need || (t.after >= 0 && !(mask >> bit[static_cast<std::size_t>(t.after)] & 1))) return;
                    for (int p = partial ? t.max : 1; p <= t.max && before + spent + p <= total; ++p) {
                        step.points[k] = p;
                        put(k + 1, spent + p, p == t.max ? full | 1 << k : full, value + p * t.each, partial || p < t.max);
                    }
                    step.points[k] = 0;
                };
                put(0, 0, 0, start, false);
            }
        for (std::size_t s = 0; s < states; ++s) from[s] = to[s].value;
    }
    std::vector<int> out(talents.size(), 0);
    int points = total, mask = 0;
    double most = kNo;
    for (; points > 0; --points) {
        for (int m = 0; m < kMasks; ++m)
            if (from[index(points, m)] > most) most = from[index(points, m)], mask = m;
        if (most > kNo) break;
    }
    for (int c = kColumns - 1; c >= 0 && points > 0; --c) {
        const Step& s = steps[static_cast<std::size_t>(c)][index(points, mask)];
        const std::vector<int>& column = columns[static_cast<std::size_t>(c)];
        for (std::size_t k = 0; k < column.size(); ++k) out[static_cast<std::size_t>(column[k])] = s.points[k];
        points = s.before;
        mask = s.mask;
    }
    return out;
}

std::vector<TalentPage> findTalentPages(const nlohmann::json& boards, const nlohmann::json& build, const std::set<int>& kept,
                                        const BuildScores& scores) {
    std::vector<TalentPage> out;
    const nlohmann::json talents = build.value("talents", nlohmann::json::array());
    std::vector<Candidate> all;
    std::map<int, double> now;   // the score of each page as it is
    std::vector<std::size_t> current;
    for (int page = 0; page < static_cast<int>(std::min<std::size_t>(talents.size(), 4)); ++page) {
        const nlohmann::json& panel = talents[static_cast<std::size_t>(page)];
        const nlohmann::json* board = boardOf(boards, panel.value("board", ""));
        if (!board || kept.contains(page) || pointsOf(panel) == 0) continue;
        const bool fitted = panel.contains("prism") || panel.contains("inverse");
        for (int k = 0; k < 2; ++k) {   // from the tree it has, and from none
            Candidate c = candidate(*board, panel, page, true);
            const nlohmann::json prism = panel.value("prism", nlohmann::json::object());
            if (prism.contains("core_replace")) {   // the prism's own core talent: any one picked stands for it
                c.panel["core"] = panel.value("core", nlohmann::json::array());
                c.cores.clear();
                c.tree.cores.clear();
            }
            if (k == 0) {
                c.tree = treeOf(c, panel);
                current.push_back(all.size());
            }
            all.push_back(std::move(c));
        }
        if (fitted) continue;
        for (const std::string& slug : TalentEditor::otherPanels(talents, page))
            if (const nlohmann::json* other = boardOf(boards, slug)) all.push_back(candidate(*other, panel, page, false));
    }
    std::vector<Candidate*> list;
    for (Candidate& c : all) list.push_back(&c);
    measure(list, build, scores);
    for (std::size_t i : current) now[all[i].page] = all[i].score;
    // The page's own trees and the best few other panels go on. An empty page's score is no tree's.
    std::map<int, std::vector<Candidate*>> others;
    list.clear();
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (std::ranges::find(current, i) == current.end()) all[i].score = -std::numeric_limits<double>::infinity();
        if (all[i].same) list.push_back(&all[i]);
        else if (all[i].open) others[all[i].page].push_back(&all[i]);
    }
    for (auto& [page, of] : others) {
        std::ranges::stable_sort(of, std::ranges::greater{}, &Candidate::estimate);
        for (std::size_t k = 0; k < std::min(kOthers, of.size()); ++k) list.push_back(of[k]);
    }
    for (int round = 0; round < kRounds; ++round) measure(list, build, scores);
    // The last trees, not measured yet.
    std::erase_if(list, [](const Candidate* c) { return c->tree.points.empty(); });
    const std::vector<double> last = scores(list.size(), [&](std::size_t k) {
        nlohmann::json b = build;
        b["talents"][static_cast<std::size_t>(list[k]->page)] = panelWith(*list[k], list[k]->tree);
        return b;
    });
    std::map<int, const Candidate*> own;
    std::vector<const Candidate*> given;
    for (std::size_t k = 0; k < list.size(); ++k) {
        Candidate& c = *list[k];
        if (last[k] > c.score) {
            c.score = last[k];
            c.best = c.tree;
        }
        if (!std::isfinite(c.score)) continue;
        if (!c.same) given.push_back(&c);
        else if (const Candidate*& best = own[c.page]; c.score > now[c.page] + kBetter && (!best || c.score > best->score)) best = &c;
    }
    for (const auto& [page, c] : own)
        if (c) given.push_back(c);
    const QStringList before = TalentEditor::problems(build, boards);
    for (const Candidate* c : given) {
        TalentPage p{c->page, panelWith(*c, c->best), c->same};
        nlohmann::json b = {{"talents", talents}, {"character_level", build.value("character_level", 100)}};
        b["talents"][static_cast<std::size_t>(c->page)] = p.panel;
        const QStringList after = TalentEditor::problems(b, boards);
        if (std::ranges::all_of(after, [&](const QString& s) { return before.contains(s); })) out.push_back(std::move(p));
    }
    return out;
}
