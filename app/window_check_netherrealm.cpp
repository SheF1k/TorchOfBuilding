// The window check's netherrealm area: the Netherrealm tab, by hand and following the game's log.
#include "window_check.h"

#include "GameLogWatcher.h"
#include "MainWindow.h"
#include "NetherrealmPage.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>

namespace {

struct Tab {
    NetherrealmPage* page;
    QCheckBox* follow;
    QComboBox* timemark;
    QPushButton* clear;
};

void byHand(const Tab& tab, const windowcheck::Check& check, QStringList& lines) {
    tab.follow->setChecked(false);
    tab.clear->click();
    tab.timemark->setCurrentText("TM8");
    tab.page->calculate();
    const tob::MapReport bare = tab.page->report();
    check(bare.town.dps > 0.0 && std::abs(bare.map.dps / bare.town.dps - 1.0) < 1e-9 && !tab.page->rows().isEmpty(),
          "Netherrealm: a map without modifiers leaves the DPS as it is in town");
    check(bare.town.dps <= bare.town.uncappedDps && bare.town.dps <= 15e12, "Netherrealm: DPS is shown with the game's damage cap");
    tab.page->addLine("Sinful Plunder Compass");
    tab.page->addLine("Novel Compass");
    tab.page->calculate();
    const tob::MapReport with = tab.page->report();
    check(tab.page->lines().size() == 2 && tab.page->lines().first().contains("Sinful Plunder Compass | -30.0%") &&
              std::abs(with.map.uncappedDps / bare.map.uncappedDps - 0.7) < 1e-6 && std::abs(with.lifeFactor - 1.1) < 1e-9,
          "Netherrealm: Compasses add their lines about the fight, -30% damage and +10% monster Life");
    lines << "     Netherrealm: " + tab.page->rows().mid(0, 6).join("; ");
    tab.page->addLine("-50% additional Mana Regeneration Speed for you");
    tab.page->calculate();
    check(tab.page->lines().last().contains("Not counted"), "Netherrealm: a modifier the calculation lacks says so");
    tab.clear->click();
    check(tab.page->lines().isEmpty(), "Netherrealm: Clear empties the map");
}

// The owner's Singing Sand (tests/gamelog/netherrealm_map.log), written in two goes as the game does, then town again.
void following(MainWindow& w, const Tab& tab, const windowcheck::Check& check, QStringList& lines) {
    QString fixture;
    for (QDir dir(QCoreApplication::applicationDirPath()); fixture.isEmpty(); dir.cdUp()) {
        if (dir.exists("tests/gamelog/netherrealm_map.log")) fixture = dir.filePath("tests/gamelog/netherrealm_map.log");
        if (dir.isRoot()) break;
    }
    QFile source(fixture);
    check(w.gameLogWatcher() && source.open(QIODevice::ReadOnly), "Netherrealm: the fixture log is found");
    if (!w.gameLogWatcher() || !source.isOpen()) return;
    const QByteArray run = source.readAll();
    const qsizetype town = run.lastIndexOf("\n", run.size() - 2) + 1;   // the last line: back in town
    QDir settingsDir(qEnvironmentVariable("TOB_SETTINGS_DIR"));
    settingsDir.mkpath("maplog");
    QSettings settings;
    const QVariant folderBefore = settings.value("gameLogDir");
    settings.setValue("gameLogDir", settingsDir.filePath("maplog"));
    QFile log(settingsDir.filePath("maplog/UE_game.log"));
    log.open(QIODevice::WriteOnly | QIODevice::Truncate);
    auto write = [&](const QByteArray& text) {
        log.write(text);
        log.flush();
        w.gameLogWatcher()->poll();
    };
    write("[2026.12.25-07.00.00:000][  0]LogInit: started\n");
    tab.timemark->setCurrentText("TM1");
    tab.follow->setChecked(true);
    check(tab.page->statusText() == "Waiting for you to enter a Netherrealm map", "Netherrealm: Follow my game waits for a map");
    write(run.left(town / 2 + 7));   // in the middle of a line
    check(tab.page->lines().isEmpty(), "Netherrealm: a map still being written waits");
    write(run.mid(town / 2 + 7, town - town / 2 - 7));
    tab.page->calculate();
    lines << "     Netherrealm, in game: " + tab.page->statusText() + "; " + tab.page->lines().join("; ").replace('\n', ' ');
    check(tab.page->statusText() == "On the map: Glacial Abyss, TM8" && tab.timemark->currentText() == "TM8" &&
              tab.page->lines().size() == 6 && tab.page->lines().first().startsWith("-30% additional Cold Damage for you"),
          "Netherrealm: entering a map in game shows its Timemark and modifiers");
    check(tab.page->report().map.defences.fireEhp.dotEhp < tab.page->report().town.defences.fireEhp.dotEhp * 0.51,
          "Netherrealm: the map's Affliction halves the damage over time survived");
    write(run.mid(town));
    check(tab.page->statusText() == "Your last map: Glacial Abyss, TM8" && tab.page->lines().size() == 6,
          "Netherrealm: back in town the last map stays");
    tab.timemark->setCurrentText("TM7");
    check(!tab.follow->isChecked() && tab.page->statusText() == "Map set by hand" && tab.page->lines().size() == 6,
          "Netherrealm: a change by hand stops following");
    // A Profound TM8 map with a Compass and a Probe (the owner's, netherrealm_compass.log).
    QFile second(QFileInfo(fixture).dir().filePath("netherrealm_compass.log"));
    check(second.open(QIODevice::ReadOnly), "Netherrealm: the Compass fixture is found");
    write(second.readAll());
    tab.follow->setChecked(true);
    tab.page->calculate();
    const QString all = tab.page->lines().join("; ").replace('\n', ' ');
    lines << "     Netherrealm, Compass and Probe: " + tab.page->statusText() + "; " + all;
    check(tab.page->statusText() == "On the map: Glacial Abyss, Profound TM8" && all.contains("Sinful Plunder Compass | -30.0%") &&
              all.contains("Flourishing Profound Probe | -25.0%") && all.contains("Fervor Rating"),
          "Netherrealm: the Compass and Probe used on a map are named, with their share");
    tab.timemark->setCurrentText("TM7");
    log.close();
    settings.setValue("gameLogDir", folderBefore);
    w.gameLogWatcher()->poll();
}

} // namespace

void windowcheck::netherrealm(Run& run) {
    Tab tab{run.w.findChild<NetherrealmPage*>(), run.w.findChild<QCheckBox*>("netherrealmFollow"),
            run.w.findChild<QComboBox*>("netherrealmTimemark"), run.w.findChild<QPushButton*>("netherrealmClear")};
    auto* tabs = run.w.findChild<QTabWidget*>("resultTabs");
    run.check(tab.page && tab.follow && tab.timemark && tab.clear && tabs, "the Netherrealm tab exists");
    if (!tab.page || !tab.follow || !tab.timemark || !tab.clear || !tabs) return;
    QWidget* was = tabs->currentWidget();
    tabs->setCurrentWidget(tab.page);
    QApplication::processEvents();
    byHand(tab, run.check, run.lines);
    following(run.w, tab, run.check, run.lines);
    // Dev: TOB_NETHERREALM_SHOT=<png> saves the tab as shown.
    if (const QString shot = qEnvironmentVariable("TOB_NETHERREALM_SHOT"); !shot.isEmpty()) {
        tab.page->calculate();
        QApplication::processEvents();
        tab.page->grab().save(shot);
    }
    tab.clear->click();
    tabs->setCurrentWidget(was);
}
