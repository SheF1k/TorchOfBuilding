#pragma once

#include "CraftCost.h"
#include "CraftDialog.h"

#include "tob/UpgradeSets.h"

#include <nlohmann/json.hpp>

#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The changes the Upgrades tab tries (owner, 2026-12-25: gear and supports first; talents, Pactspirits and memories
// later), for tob::findUpgradeSets: another affix in each prefix and suffix place of the worn crafted items, a legendary
// in each worn slot, and another support on the main skill and the "Full DPS" skills.
//   Affixes: the best tier the item's level can craft (T1 at most) at the Default roll; the item's own affix is offered
//   again only when it is a lower tier. Not on a corroded item: only its Energy and Blending can still change (owner,
//   2026-12-25).
//   Legendaries: uncorroded at the Default roll, each of its random lines tried; a weapon only of the worn one's type; not
//   one that is worn already, nor one that replaces the main skill. A belt's Blending stays.
//   Supports: SkillsEditor::supportOptions.
struct UpgradeChange {
    enum class Kind { Affix, Legendary, Support };
    Kind kind = Kind::Affix;
    QString where;   // "Ring 1, suffix 2", "Homing Frost Bolt, support 3"
    QString from;    // what is there now, empty for nothing
    QString to;
    QString place;    // "Ring 1 suffix", "Homing Frost Bolt"
    QString title;    // `to` without its tier or random lines
    QString detail;   // a legendary's random lines
    std::string slot;        // the worn item's slot ("Ring 1")
    std::string side;        // an affix: "prefix" or "suffix"
    int at = 0;              // its place there, or the support's slot
    nlohmann::json entry;    // the affix in the craft block, the whole item, or the support
    std::string library;     // an affix's: "Basic", "Advanced", "Ultimate"
    std::optional<CraftJob> craft;   // an affix's, but on a Vorax limb (crafted with organs: not costed)
    std::vector<std::string> lines;
    std::string skillKind;   // a support's skill: "active" or "passive", and its place there
    int skill = 0;
};

class UpgradeOptions {
public:
    using Supports = std::function<std::vector<nlohmann::json>(const std::string& kind, int index, int slot)>;
    // What can be kept as it is: a worn slot ("Helmet") or a skill ("active|0"), with its name.
    using Parts = std::vector<std::pair<std::string, QString>>;
    static Parts parts(const nlohmann::json& build);
    // In `kept`: none of that kind is offered, or no affix in place of one with a resistance.
    static constexpr const char *kNoLegendaries = "legendaries", *kNoAffixes = "affixes", *kNoSupports = "supports",
                                *kResistanceAffixes = "resistances";

    // Made on the window's thread (the Crafter reads the worn items); `kept` parts are left alone.
    UpgradeOptions(const CraftData& data, const nlohmann::json& skills, const nlohmann::json& build, const Supports& supports,
                   const std::set<std::string>& kept);

    const std::vector<UpgradeChange>& changes() const { return changes_; }
    std::vector<tob::UpgradeOption> searchOptions() const;
    // Worn items whose affixes are not tried: not made by the Crafter, so where each line belongs is not known.
    const nlohmann::json* wornItem(const std::string& slot) const;   // null for an empty slot
    const QStringList& unread() const { return unread_; }
    const QStringList& corroded() const { return corroded_; }   // worn crafted items whose affixes cannot change any more

    // The build with these changes, for the DPS (its inventory is left out); nullopt when they cannot go together. Safe on
    // worker threads, as is without().
    std::optional<nlohmann::json> with(const std::vector<int>& which) const;
    std::optional<nlohmann::json> without(const std::string& place) const;
    // `build` (the one these were made from) with the changes made: a changed item is a new one in the inventory, worn, and
    // the old one stays there. Null when they cannot go together.
    nlohmann::json applied(const nlohmann::json& build, const std::vector<int>& which) const;

private:
    struct Worn {
        nlohmann::json item;
        nlohmann::json sections;   // CraftDialog::lineSections; null when not known
        const nlohmann::json* type = nullptr;
    };
    void addAffixes(const std::string& slot, const Worn& worn);
    void addLegendaries(const std::string& slot, const Worn* worn);
    void addSupports(const std::string& kind, int index, const Supports& supports);
    const nlohmann::json* typeOf(const nlohmann::json& item) const;
    std::optional<nlohmann::json> itemWith(const Worn& worn, const std::vector<const UpgradeChange*>& affixes) const;
    // The changed items by slot and the changed skills; false when the changes cannot go together.
    bool make(const std::vector<int>& which, std::map<std::string, nlohmann::json>& items, nlohmann::json& skills) const;

    bool supportsFit(const std::string& kind, int index, const nlohmann::json& skills) const;

    const CraftData& data_;
    const nlohmann::json& skills_;
    nlohmann::json build_;   // without what the DPS does not read
    std::map<std::string, Worn> worn_;
    std::set<std::string> wornLegendaries_;
    std::vector<UpgradeChange> changes_;
    QStringList unread_, corroded_;
    bool keepResistances_ = false;
    mutable std::mutex fitsLock_;
    mutable std::map<std::string, bool> fits_;
};
