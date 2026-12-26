// The window check's settings area: the Settings window (owner, 2026-12-24) holds every app setting, its panes and the
// default roll's slider and box work together, and the menus it replaced are gone.
#include "window_check.h"

#include "BuildFiles.h"
#include "CraftDialog.h"
#include "DummyPage.h"
#include "Effects.h"
#include "GameLogWatcher.h"
#include "MainWindow.h"
#include "Preferences.h"
#include "SettingsDialog.h"
#include "SummaryPage.h"
#include "Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <array>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>

namespace {

using windowcheck::Check;

QByteArray textOf(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly | QIODevice::Text) ? file.readAll() : QByteArray();
}
void pick(QComboBox* box, int value) { box->setCurrentIndex(box->findData(value)); }

// Saving through a temporary file, and the versions Save keeps (BuildFiles.h).
void checkBuildFiles(const Check& check) {
    const QDir dir(prefs::dataFolder());
    const QString path = dir.filePath("saved.json");
    bool ok = buildfiles::write(path, "one\n");
    check(ok && textOf(path) == "one\n" && dir.entryList({"saved*"}, QDir::Files) == QStringList{"saved.json"},
          "a build file is written whole, with no temporary file left");
    for (const char* text : {"two\n", "two\n", "three\n", "four\n"}) {
        ok = ok && buildfiles::backUp(path, text, 2) && buildfiles::write(path, text);
        windowcheck::wait(5);   // backups are named to the millisecond
    }
    const QDir kept(buildfiles::backupsFolderOf(path));
    const QStringList names = kept.entryList({"*.json"}, QDir::Files, QDir::Name);
    check(ok && names.size() == 2 && textOf(kept.filePath(names[0])) == "two\n" && textOf(kept.filePath(names[1])) == "three\n",
          "Save keeps the versions it replaces, the newest 2 of 3 when 2 are kept, none for the same text");
    check(names.size() == 2 && buildfiles::isBackup(kept.filePath(names[0])) && !buildfiles::isBackup(path), "a backup is told from a build");
    // A folder in the file's place: it cannot be replaced.
    dir.mkpath("folder.json/inside");
    QString why;
    check(!buildfiles::write(dir.filePath("folder.json"), "x", &why) && !why.isEmpty(), "a save that fails says so: " + why);
}

// Maximized the first time, then as it was left.
void checkPlace(const Check& check) {
    QSettings().remove("window/geometry");
    QWidget first;
    prefs::placeWindow(first);
    check(first.isMaximized(), "the window opens maximized the first time");
    QWidget left;
    left.setGeometry(40, 60, 500, 400);
    prefs::keepWindow(left);
    QWidget again;
    prefs::placeWindow(again);
    check(!again.isMaximized() && again.geometry() == left.geometry(), "then where and as big as it was left");
    QSettings().remove("window/geometry");
}

void checkNewSettings(MainWindow& w, SettingsDialog* dialog, const Check& check) {
    auto* start = dialog->findChild<QComboBox*>("settingStart");
    auto* autosave = dialog->findChild<QComboBox*>("settingAutosave");
    auto* scale = dialog->findChild<QComboBox*>("settingScale");
    auto* backups = dialog->findChild<QSpinBox*>("settingBackups");
    auto* watch = dialog->findChild<QCheckBox*>("settingWatchLog");
    auto* folder = dialog->findChild<QLabel*>("settingBuildsFolder");
    auto* restart = dialog->findChild<QWidget*>("settingRestart");
    auto* mode = dialog->findChild<QComboBox*>("settingDummyMode");
    auto* speed = dialog->findChild<QComboBox*>("settingDummySpeed");
    auto* seconds = dialog->findChild<QSpinBox*>("settingDummySeconds");
    auto* runs = dialog->findChild<QSpinBox*>("settingDummyRuns");
    auto* cap = dialog->findChild<QCheckBox*>("settingDummyCap");
    auto* use = dialog->findChild<QComboBox*>("settingUpgradesUse");
    auto* page = w.findChild<DummyPage*>("dummyPage");
    auto* summary = w.findChild<SummaryPage*>();
    const bool all = start && autosave && scale && backups && watch && folder && restart && mode && speed && seconds && runs && cap && use && page && summary;
    check(all, "the start, builds, size, log and Dummy settings are there");
    if (!all) return;
    auto* pageSeconds = page->findChild<QSpinBox*>("dummySeconds");
    auto* pageSpeed = page->findChild<QComboBox*>("dummySpeed");
    auto* pageMode = page->findChild<QComboBox*>("dummyMode");
    auto* pageRuns = page->findChild<QSpinBox*>("dummyRuns");
    auto* pageCap = page->findChild<QCheckBox*>("dummyCap");
    auto usual = [&] {
        return start->currentData() == 0 && autosave->currentData() == 60 && scale->currentData() == 100 && backups->value() == 10 &&
               watch->isChecked() && mode->currentData() == 0 && speed->currentData() == 1 && seconds->value() == 60 && runs->value() == 200 &&
               !cap->isChecked() && use->currentData() == 1 && restart->parentWidget()->isHidden() &&
               pageSeconds->value() == 60 && pageSpeed->currentData() == 1 && pageMode->currentIndex() == 0 && pageRuns->value() == 200 && !pageCap->isChecked();
    };
    check(usual(), "each starts at its default");

    pageRuns->setValue(150);   // the player's own on the tab
    seconds->setValue(90);
    pick(speed, 5);
    pick(mode, 1);
    cap->setChecked(true);
    check(pageSeconds->value() == 90 && pageSpeed->currentData() == 5 && pageMode->currentIndex() == 1 && pageCap->isChecked() && pageRuns->value() == 150,
          "Dummy defaults reach the open tab, which keeps what was picked there");
    const DummyPage fresh(true);
    check(fresh.findChild<QSpinBox*>("dummySeconds")->value() == 90 && fresh.findChild<QComboBox*>("dummySpeed")->currentData() == 5 &&
              fresh.findChild<QSpinBox*>("dummyRuns")->value() == 200,
          "a new Dummy page starts with them");

    pick(start, 1);
    pick(autosave, 300);
    backups->setValue(3);
    pick(scale, 125);
    pick(use, 0);
    check(!prefs::lightUpgrades(), "Find upgrades can take more of the processor");
    bool fits = true;   // on small and big processors alike
    for (const auto& [has, light, normal] : {std::array{2, 1, 2}, {4, 1, 3}, {8, 2, 6}, {12, 3, 9}, {16, 4, 12}, {32, 8, 16}, {64, 8, 16}})
        fits = fits && prefs::upgradeThreads(has, true) == light && prefs::upgradeThreads(has, false) == normal;
    check(fits, "its threads follow what the processor has");
    check(prefs::reopenLast() && prefs::autosaveSeconds() == 300 && prefs::backups() == 3 && prefs::scale() == 125, "each is remembered");
    check(!restart->parentWidget()->isHidden(), "a new size offers a restart");
    watch->setChecked(false);
    check(!prefs::watchGameLog(), "the game log watch can be turned off");

    const QString usualFolder = folder->text();
    const QString own = QDir(prefs::dataFolder()).filePath("mine");
    QDir().mkpath(own);
    prefs::setBuildsFolder(own);
    dialog->refresh();
    check(folder->text() == QDir::toNativeSeparators(own), "the builds folder is the one chosen");
    prefs::setBuildsFolder(own + "/gone");
    dialog->refresh();
    check(folder->text().startsWith("Not found") && folder->text().endsWith(usualFolder), "one that is gone falls back on the usual, and says so");

    // Everything back, the answers kept.
    QSettings().setValue("gameLogDir", "C:/somewhere");
    QSettings().setValue("feedback/shareBuilds", "no");
    QSettings().setValue("update/skip", "9.9.9");
    defaultroll::setPercent(40);
    summary->setSectionHidden("Gear", true);
    summary->setSectionCollapsed("Hero", true);
    if (auto* light = dialog->findChild<QAbstractButton*>("theme_light")) light->click();
    if (auto* square = dialog->findChild<QAbstractButton*>("appStyle_square")) square->click();
    if (auto* sparks = dialog->findChild<QAbstractButton*>("settingTalentEffects")) sparks->setChecked(false);
    const bool changed = theme::current().id == "light" && theme::shape() == theme::Shape::Square && !effects::talentPage();
    dialog->resetToDefaults();
    pageRuns->setValue(200);
    check(changed && usual() && folder->text() == usualFolder && theme::current().id == "game" && theme::shape() == theme::Shape::Soft &&
              effects::talentPage() && defaultroll::percent() == 100 && !summary->sectionHidden("Gear") && summary->sectionHidden("Config") &&
              !summary->sectionCollapsed("Hero") && !QSettings().contains("update/skip"),
          "Reset to defaults puts every setting back");
    check(QSettings().value("gameLogDir").toString() == "C:/somewhere" && QSettings().value("feedback/shareBuilds").toString() == "no",
          "but keeps the game folder and the Privacy choice");
    QSettings().remove("gameLogDir");
    QSettings().remove("feedback/shareBuilds");
}

// Off, a search the game adds to its log is not read, then or after turning it on again.
void checkWatch(const Check& check) {
    QFile source("tests/gamelog/price_checks.log");
    const bool found = source.open(QIODevice::ReadOnly);
    const QByteArray searches = source.readAll();
    const QString path = QDir(prefs::dataFolder()).filePath("watched.log");
    auto add = [&](const QByteArray& text) {
        QFile log(path);
        if (log.open(QIODevice::WriteOnly | QIODevice::Append)) log.write(text);
    };
    add("start\n");
    int seen = 0;
    GameLogWatcher watcher([path] { return path; }, false);
    QObject::connect(&watcher, &GameLogWatcher::priceChecked, &watcher, [&] { ++seen; });
    add(searches);
    watcher.poll();
    watcher.setWatching(true);
    watcher.poll();
    const int whileOff = seen;
    add(searches);
    watcher.poll();
    check(found && whileOff == 0 && seen > 0, QString("the game log is read only while watched (%1 price checks)").arg(seen));
}

}  // namespace

void windowcheck::settings(Run& run) {
    MainWindow& w = run.w;
    const Check& check = run.check;
    auto* open = w.findChild<QAction*>("openSettings");
    check(open, "the toolbar has Settings");
    if (!open) return;
    open->trigger();
    QApplication::processEvents();
    auto* dialog = w.findChild<SettingsDialog*>("settingsDialog");
    check(dialog && dialog->isVisible(), "it opens the Settings window");
    if (!dialog) return;
    auto* panes = dialog->findChild<QListWidget*>("settingsPanes");
    QStringList names;
    for (int i = 0; panes && i < panes->count(); ++i) names << panes->item(i)->text();
    check(names.mid(0, 6) == QStringList({"General", "Builds", "Crafting", "Theme", "Dummy", "Performance"}), "with its panes on the left: " + names.join(", "));
    QStringList missing;
    for (const char* name : {"settingAutoDps", "settingTalentEffects", "settingSlateAnimations", "settingCheckUpdates", "settingLinkScheme",
                             "theme_game", "appStyle_soft"})
        if (!dialog->findChild<QAbstractButton*>(name)) missing << name;
    check(missing.isEmpty(), "every setting of the old menus is there " + missing.join(", "));
    bool menus = false;
    for (const QToolButton* b : w.findChildren<QToolButton*>())
        menus = menus || (b->menu() && (b->text() == "View" || b->text() == "Settings"));
    check(!menus, "the View and Settings menus are gone");

    auto* slider = dialog->findChild<QSlider*>("defaultRollSlider");
    auto* box = dialog->findChild<QSpinBox*>("defaultRollBox");
    check(slider && box && slider->value() == 100 && box->value() == 100 && defaultroll::percent() == 100, "the default roll starts at 100%");
    if (!slider || !box) return;
    box->setValue(70);
    check(slider->value() == 70 && defaultroll::percent() == 70 && QSettings().value("defaultRoll").toInt() == 70,
          "typing a default roll moves the slider and is remembered");
    slider->setValue(85);
    check(box->value() == 85 && defaultroll::percent() == 85, "the slider moves the box");
    slider->setValue(100);
    checkNewSettings(w, dialog, check);
    checkBuildFiles(check);
    checkPlace(check);
    checkWatch(check);

    // Dev: TOB_SETTINGS_SHOT=<folder> saves each pane.
    if (const QString dir = qEnvironmentVariable("TOB_SETTINGS_SHOT"); !dir.isEmpty())
        for (const QString& name : names) {
            dialog->showPane(name);
            QApplication::processEvents();
            dialog->grab().save(QDir(dir).filePath("settings_" + name + ".png"));
        }
    dialog->close();
    open->trigger();
    check(w.findChildren<SettingsDialog*>().size() == 1 && dialog->isVisible(), "it opens again as the same window");
    dialog->close();
}
