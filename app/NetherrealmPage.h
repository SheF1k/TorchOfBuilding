#pragma once

#include "MapLog.h"

#include "tob/Netherrealm.h"

#include <QWidget>

#include <nlohmann/json.hpp>

#include <functional>
#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QTableWidget;
class QTimer;

// Netherrealm tab (owner, 2026-12-25): the build in town against the build on a map, in DPS (always with the game's damage
// cap) and defences, for a Timemark, a map and any map modifiers, Compasses and Probes; each line's own share beside it.
// "Follow my game" takes the map from the game's log as it is entered. The map is the app's, not the build's: it is kept
// in the settings, and the build is never changed. Worked out only while the tab is shown.
class NetherrealmPage : public QWidget {
    Q_OBJECT

public:
    NetherrealmPage(const tob::GameData& data, const QString& dataDir, QWidget* parent = nullptr);
    void setBuild(const nlohmann::json& build);
    void mapEntered(const gamelog::MapEntry& map, bool still);   // from the game's log; `still`: not back in town yet
    std::function<QString()> logState;   // why the log is not read; empty when it is

    // For the window check.
    const tob::MapReport& report() const { return report_; }
    QStringList lines() const;           // the map's lines, "text | from | damage | toughness"
    QStringList rows() const;            // the comparison, "name | town | map | change"
    QString statusText() const;
    void addLine(const QString& text);   // as typed and added
    void calculate();

protected:
    void showEvent(QShowEvent* event) override;

private:
    struct Line {
        QString text;
        QString from;   // "Map", or the Compass' or Probe's name ("Compass" when several have the line)
    };
    void fillPicker();
    void addPicked();
    void changed(bool byHand);   // the map changed: kept, and worked out again soon
    int level() const;
    void takeGameMap();
    QString itemWith(const QString& line) const;   // the Compass or Probe a line of the log is from; empty for the map's own
    void learn(const QString& text);
    void showLines();
    void showReport();
    void showStatus();
    void save() const;
    void restore();

    const tob::GameData& data_;
    nlohmann::json maps_;            // netherrealm.json
    QStringList known_;              // map modifiers: the hand-kept ones, then those read from this PC's log
    nlohmann::json build_;
    std::vector<Line> lines_;
    std::optional<gamelog::MapEntry> game_;
    bool still_ = false;
    bool stale_ = true;
    bool filling_ = false;
    tob::MapReport report_;
    QCheckBox* follow_;
    QLabel* status_;
    QComboBox* timemark_;
    QComboBox* map_;
    QLabel* level_;
    QComboBox* picker_;
    QTableWidget* modifiers_;
    QTableWidget* table_;
    QLabel* note_;
    QTimer* timer_;
};
