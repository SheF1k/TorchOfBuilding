#pragma once

#include "tob/Defence.h"

#include <QFrame>
#include <QStringList>

#include <array>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QSpinBox;

// What the Upgrades tab's sets must keep, and what they may change (owner, 2026-12-25: "make sure my resistance stays
// capped or don't change resistances"). The search tries to make up for what a change takes away (tob/UpgradeSets.h).
struct UpgradeRules {
    enum Resistance { AnyResistance, NotLower, Capped };   // what applies no lower than now; the lines' total at the max or over
    static constexpr int kAny = -1;   // else the most % it may fall: 0, 5, 10, 20
    int elemental = AnyResistance, erosion = AnyResistance;
    int life = kAny, shield = kAny, speed = kAny;   // speed: % points of Movement Speed
    int maxHit = 0;   // the biggest normal hit survived, of every damage type, at least this; 0: any
    bool affixes = true, legendaries = true, supports = true;
    bool memories = false, pacts = false, talents = false;   // owner, 2026-12-25: not unless asked for
    bool keepResistanceAffixes = false;

    QStringList inWords() const;            // "Elemental Resistance at the cap": the ones set
    bool restricts() const;                 // any set but the kinds of change added
    std::set<std::string> kept() const;     // for UpgradeOptions
    // What the rules read of a build's defences: small, so the Upgrades tab can remember it for each build it tried.
    struct Kept {
        double sealed = 0.0, maxLife = 0.0, maxEnergyShield = 0.0, movementSpeed = 0.0;
        tob::Defences::Resistance fire, cold, lightning, erosion;
        std::array<double, 5> maxHits{};   // hitsOf's order
        Kept() = default;
        explicit Kept(const tob::Defences& d);
    };
    // How far a build is above each rule (tob::UpgradeSearch::margins), `now` the build as it is. Always there: passive
    // skills must not seal more than all Mana or Life, unless they do now.
    std::function<std::vector<double>(const Kept&)> margins(const Kept& now) const;

    // The damage type with the smallest Max hit, and that hit.
    static std::pair<const char*, double> weakest(const tob::Defences& d);

    void load();         // from and to the settings
    void save() const;
};

class UpgradeRulesPanel : public QFrame {
    Q_OBJECT

public:
    explicit UpgradeRulesPanel(QWidget* keep, QWidget* parent = nullptr);   // `keep`: the button for items and skills to keep
    const UpgradeRules& rules() const { return rules_; }
    void setRules(const UpgradeRules& rules);
    void setNow(const tob::Defences& now);   // the build as it is, named beside the rule that takes a number
    void restyle();

signals:
    void changed();
    void shown();

protected:
    void showEvent(QShowEvent* e) override;

private:
    void read();
    UpgradeRules rules_;
    QComboBox *elemental_, *erosion_, *life_, *shield_, *speed_;
    QSpinBox* maxHit_;
    QLabel* maxHitNow_;
    QCheckBox *affixes_, *legendaries_, *supports_, *memories_, *pacts_, *talents_, *keepResistances_;
};
