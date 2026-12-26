#include "CraftCost.h"

#include <QLocale>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr int kFe = 100300, kFlameSand = 100200, kPrecious = 200028, kMatchless = 200029, kUltimate = 200030;

// One-handed weapons and armour; a try's materials and its rates for each affix at T1 and T2 (0: that tier never comes).
struct Recipe {
    const char* library;
    int from, to;   // item level
    std::vector<std::pair<int, int>> uses;
    double t1, t2;
};

const std::vector<Recipe>& recipes() {
    static const std::vector<Recipe> all = {
        {"Basic", 76, 85, {{kFlameSand, 5}, {kPrecious, 1}}, 0.0, 0.0350},
        {"Basic", 86, 99, {{kFe, 1}, {kPrecious, 5}}, 0.0333, 0.1167},
        {"Basic", 100, 120, {{kFe, 1}, {kPrecious, 10}}, 0.0100, 0.0350},
        {"Advanced", 76, 85, {{kFlameSand, 15}, {kMatchless, 1}}, 0.0, 0.0350},
        {"Advanced", 86, 99, {{kFe, 3}, {kMatchless, 5}}, 0.0333, 0.1167},
        {"Advanced", 100, 120, {{kFe, 3}, {kMatchless, 10}}, 0.0100, 0.0350},
        {"Ultimate", 100, 120, {{kFe, 30}, {kUltimate, 1}}, 0.0500, 0.1750},
    };
    return all;
}

} // namespace

QString craftMaterialName(int id) {
    switch (id) {
        case kFe: return "Flame Elementium";
        case kFlameSand: return "Flame Sand";
        case kPrecious: return "Precious Ember";
        case kMatchless: return "Matchless Ember";
        default: return "Ultimate Ember";
    }
}

bool CraftPrices::complete() const {
    return std::ranges::all_of(recipes(), [&](const Recipe& r) {
        return std::ranges::all_of(r.uses, [&](const auto& use) { return use.first == kFe || fe.contains(use.first); });
    });
}

std::optional<CraftEstimate> estimateCraft(const CraftJob& job, const CraftPrices& prices) {
    for (const Recipe& r : recipes()) {
        if (job.library != r.library || job.itemLevel < r.from || job.itemLevel > r.to) continue;
        CraftEstimate out;
        if (job.tier == 1) out.chance = r.t1;
        else if (job.tier == 2) out.chance = std::max(0.0, 1.0 - r.t1 * std::max(0, job.rivalsT1)) * r.t2;
        if (!(out.chance > 0.0)) return std::nullopt;
        const int times = job.twoHanded ? 2 : 1;
        for (const auto& [id, count] : r.uses) {
            const auto price = prices.fe.find(id);
            if (id != kFe && price == prices.fe.end()) return std::nullopt;
            const double n = count * times;
            out.uses.push_back({id, n, n * (id == kFe ? 1.0 : price->second)});
            out.perTry += out.uses.back().fe;
        }
        return out;
    }
    return std::nullopt;
}

QString aboutText(double n) {
    const double step = n > 0.0 ? std::pow(10.0, std::floor(std::log10(n)) - 1.0) : 1.0;
    const double shown = std::round(n / step) * step;
    return "~" + QLocale(QLocale::English).toString(shown, 'f', shown < 1.0 ? 2 : shown < 10.0 ? 1 : 0);
}

QString feText(double fe) { return aboutText(fe) + " FE"; }
