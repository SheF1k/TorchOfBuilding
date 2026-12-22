#pragma once
#include "tob/ModDB.h"
#include "tob/SkillDps.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tob::calc {

// Sheet rows with their sources from a given ModDB: a Synthetic Troop's or Spirit Magus' sheet (owner, 2026-11-07), whose
// numbers come from the minions' own sums. Values read as fillSheet's in calculateOnce.
struct SheetRows {
    std::vector<SheetStat>& rows;
    using Filter = std::function<bool(const Mod&)>;

    static std::string pct(double v) { return std::abs(v) >= 1000.0 ? std::format("{:.0f}%", v) : std::format("{:.4g}%", v); }
    static std::string compact(double v) {
        static const std::pair<double, const char*> kUnits[] = {{1e12, "T"}, {1e9, "B"}, {1e6, "M"}, {1e3, "K"}};
        for (const auto& [unit, suffix] : kUnits)
            if (std::abs(v) >= unit) return std::format("{:.1f}{}", v / unit, suffix);
        return std::format("{:.0f}", v);
    }
    SheetStat& add(const std::string& group, const std::string& name, const std::string& value) {
        rows.push_back({group, name, value, {}});
        return rows.back();
    }
    // Lists the sources and returns the total of their values (Base and Increased add).
    double sources(SheetStat& row, const ModDB& db, ModType type, std::initializer_list<std::string_view> stats, const EvalContext& c,
                   bool percent, const Filter& only = {}) {
        double total = 0.0;
        for (const auto& x : db.contributions(type, stats, c)) {
            if (only && !only(*x.mod)) continue;
            total += x.value;
            std::string v = type == ModType::Increased ? std::format("{:+.4g}%", x.value)
                            : type == ModType::Base     ? (percent ? std::format("{:+.4g}%", x.value) : std::format("{:+.4g}", x.value))
                                                        : std::format("{:+.4g}% additional", x.value);
            if ((type == ModType::Additional || type == ModType::Bucket) && !x.mod->group.empty() && !(x.mod->per && x.mod->per->multiplies))
                v += " (" + x.mod->group + ")";
            row.sources.push_back({x.mod->source, std::move(v)});
        }
        return total;
    }
    void bonus(const std::string& group, const std::string& name, const ModDB& db, ModType type,
               std::initializer_list<std::string_view> stats, const EvalContext& c, const Filter& only = {}) {
        SheetStat& row = add(group, name, "");
        row.value = pct(sources(row, db, type, stats, c, true, only));
    }
    void additional(const std::string& group, const std::string& name, const ModDB& db, std::initializer_list<std::string_view> stats,
                    const EvalContext& c, const Filter& only = {}) {
        SheetStat& row = add(group, name, pct((db.more(stats, c, only) - 1.0) * 100.0));
        sources(row, db, ModType::Additional, stats, c, true, only);
        sources(row, db, ModType::Bucket, stats, c, true, only);
    }
    // Only stats the build has, from `first` on: a row with nothing behind it (or only its base), or a percentage at 0, is left
    // out unless `always` keeps it.
    void keepUsed(std::size_t first, const std::function<bool(const SheetStat&)>& always) {
        std::vector<SheetStat> kept(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(first));
        for (std::size_t i = first; i < rows.size(); ++i) {
            const SheetStat& row = rows[i];
            const bool zero = row.value == "0%" || row.value == "-0%";
            if (always(row) || (!zero && std::ranges::any_of(row.sources, [](const SheetSource& x) { return x.source != "Base"; })))
                kept.push_back(row);
        }
        rows = std::move(kept);
    }
};

} // namespace tob::calc
