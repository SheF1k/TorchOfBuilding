#pragma once

#include <nlohmann/json.hpp>

#include <functional>
#include <set>
#include <vector>

// Talent pages for the Upgrades tab (owner, 2026-12-25): each page's points placed again, and other panels in its place with
// as many points and their best core talents. A point's worth is measured on the build and the best tree those worths give is
// worked out whole (columns and links allow only some), then measured again around that tree: what a point gives depends on
// the others. It is a search, not a proof.
struct TalentPage {
    int page = 0;
    nlohmann::json panel;
    bool same = false;   // the panel it has now, with its points placed again
};

// The scores of make(0) to make(count - 1), higher is better; NaN for a build that has none.
using BuildScores = std::function<std::vector<double>(std::size_t count, const std::function<nlohmann::json(std::size_t)>& make)>;

// `kept` pages stay. A page with an Ethereal Prism or an Inverse Image keeps its panel: only its points move.
std::vector<TalentPage> findTalentPages(const nlohmann::json& boards, const nlohmann::json& build, const std::set<int>& kept,
                                        const BuildScores& scores);

struct TalentWorth {
    int col, max, need, after;   // TalentEditor::Cell
    double each;                 // what a point in it is worth
};
// The points of each talent that are worth the most together, `total` of them (fewer when the page has no room for all).
std::vector<int> bestTalents(const std::vector<TalentWorth>& talents, int total);
