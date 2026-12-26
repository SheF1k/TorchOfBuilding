#pragma once

#include "UpgradeOptions.h"
#include "UpgradeRules.h"

#include "tob/GameData.h"

#include <QWidget>

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <thread>

class QCheckBox;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QToolButton;
class QVBoxLayout;
class ItemCardPopup;
class KnownBuilds;
class UpgradeCard;

// Upgrades tab (revamped with the owner, 2026-12-25). "Upgrades" looks for the changes to gear and supports that give the
// most DPS together (tob/UpgradeSets.h, UpgradeOptions.h): each set is a card with what every change does on its own, and
// Apply makes it in one Undo step. "Stat weights" is what common modifier lines would add, "DPS breakdown" the DPS without
// each part of the build. Each runs on a button, on threads of its own at low priority; numbers of an older build are
// marked so, and a set of one cannot be applied.
class UpgradesPage : public QWidget {
    Q_OBJECT

public:
    UpgradesPage(const tob::GameData& data, const CraftData& craftData, UpgradeOptions::Supports supports, QWidget* parent = nullptr);
    ~UpgradesPage() override;
    void setBuild(const nlohmann::json* build);
    void showRulesNow();   // the Rules panel names what the build has now
    void buildChanged();   // marks the shown numbers as out of date

    void findUpgrades();
    void calculate();      // the stat weights and the parts
    // Crafting cost (CraftCost.h): off until ticked (kept between runs); then the page asks for prices when it is shown and
    // its own are over an hour old. `prices` empty: they could not be had, `error` says why, and the last ones stay.
    void offerPrices();    // shows the tick box: there is somewhere to ask
    void setPrices(const std::map<int, double>& prices, const QString& error);
    // A set's cost: the FE its affixes take, and how many of its changes have no price (legendaries, supports, Vorax).
    struct Cost {
        double fe = 0.0;
        int unpriced = 0;
        std::vector<std::optional<CraftEstimate>> each;   // of each change, none without a price
        std::vector<CraftUse> uses;                       // all its tries together, on average
    };
    Cost costOf(const UpgradeOptions& options, const std::vector<int>& which) const;

    // The game-style card of an item (the Gear tab's), and whether it shows the Details view; without them gear has no card.
    void setItemCards(std::function<ItemCard(const nlohmann::json&)> card, std::function<bool()> details) {
        itemCard_ = std::move(card);
        cardDetails_ = std::move(details);
    }

    // Hooks for the checks.
    void waitForTest();                 // until the run is done and shown
    bool running() const { return running_; }
    QStringList weightRows() const;     // "line | DPS | change"
    QStringList partRows() const;       // "part | kind | DPS without | worth"
    struct Shown {
        tob::UpgradeSet set;
        QStringList lines;   // "Ring 1, suffix 2: old -> new"
        QString losses;      // "Max Life -12%", empty for none
    };
    const std::vector<Shown>& sets() const { return sets_; }
    double base() const { return base_; }
    void setRules(const UpgradeRules& rules);
    const UpgradeOptions* optionsForTest() const { return options_.get(); }
    QString status() const;
    nlohmann::json withSet(std::size_t i) const;   // the build with set i made
    bool applySet(std::size_t i);                  // as its Apply button

signals:
    void applyRequested(const nlohmann::json& build);
    void pricesWanted();

protected:
    void showEvent(QShowEvent* event) override;

private:
    QWidget* upgradesTab();
    QWidget* weightsTab();
    QLayout* calculateRow(int tab);
    QWidget* partsTab();
    void start(std::function<std::function<void()>(const std::atomic<bool>& cancel)> work);
    void finish(std::uint64_t run, const std::function<void()>& show);
    void stopRun();   // and waits for it
    void setRunning(bool on);
    void showSets();
    UpgradeCard* card(std::size_t i);
    void openCard(int i);   // and closes the others; -1 for none
    void restyle();
    void setStatus(const QString& text, const QString& more = {});   // `more`: its tooltip
    QPixmap pictureOf(const UpgradeChange& change) const;
    // The hover card of set `i`'s change `k`: the item with all the set does to it, or the support.
    void showChangeCard(std::size_t i, int k, const QRect& anchor);
    void hideChangeCard();
    void fillKeepMenu();
    QWidget* costRow();
    void showRules();   // the button's count, and the rules in words while the panel is closed
    QString icon(int id) const;   // a material's picture in a label's text, its name when there is none
    QString tryText(const CraftEstimate& cost) const;   // "[FE] 3 [Matchless] 10 × ~100 tries"
    void askPrices();
    void showPriceNote();
    bool costs() const;   // ticked, and every material has a price

    const tob::GameData& data_;
    const CraftData& craftData_;
    UpgradeOptions::Supports supports_;
    const nlohmann::json* build_ = nullptr;

    std::thread thread_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    std::uint64_t run_ = 0;
    bool running_ = false;
    bool stale_ = false;            // the build changed since the sets were looked for
    bool changedInRun_ = false;     // or while the run that is going was

    std::shared_ptr<KnownBuilds> known_;   // what earlier searches worked out
    std::shared_ptr<const UpgradeOptions> options_;   // the shown sets'
    std::vector<Shown> sets_;
    double base_ = 0.0;
    std::vector<UpgradeCard*> shown_;   // the sets' cards
    int open_ = 0;
    std::function<ItemCard(const nlohmann::json&)> itemCard_;
    std::function<bool()> cardDetails_;
    ItemCardPopup* popup_ = nullptr;
    std::set<std::string> kept_;
    CraftPrices prices_;
    QString priceError_;
    bool asking_ = false;

    QPushButton* find_;
    QSpinBox* most_;
    QToolButton* rulesButton_;
    UpgradeRulesPanel* rules_;
    QLabel* rulesNote_;
    QToolButton* keep_;
    QMenu* keepMenu_;
    QWidget* costRow_;
    QCheckBox* cost_;
    QSpinBox* budget_;
    QLabel* priceNote_;
    QProgressBar* progress_;
    QLabel* status_;
    QVBoxLayout* cards_;
    QPlainTextEdit* lines_;
    QTableWidget* weights_;
    QTableWidget* parts_;
    QPushButton* calculate_[2];
    QLabel* tableStatus_[2];
};
