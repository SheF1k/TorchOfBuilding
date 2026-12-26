// The window check's import area: an import's checks marked on their tab, and Import from Game's price-checked items.
#include "window_check.h"

#include "CheckColour.h"
#include "Editors.h"
#include "FollowerEditor.h"
#include "GameItemsDialog.h"
#include "GameLogWatcher.h"
#include "HeroEditor.h"
#include "MainWindow.h"
#include "SlateEditor.h"
#include "Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>

// TOB_UITEST_IMPORT_SHOT=<folder>: the window on the Gear tab with an import's checks in each theme
// (import_marks_<theme>.png); the theme and tab are put back after.
static void saveImportShots(QWidget& w, QTabWidget* tabs, int gear) {
    const QString dir = qEnvironmentVariable("TOB_UITEST_IMPORT_SHOT");
    if (dir.isEmpty()) return;
    const int was = tabs->currentIndex();
    const QString wasTheme = theme::current().id;
    tabs->setCurrentIndex(gear);
    for (const theme::Tokens& t : theme::all())
        if (auto* a = windowcheck::setting(w, "theme_" + t.id)) {
            a->click();
            QApplication::processEvents();
            w.grab().save(QDir(dir).filePath("import_marks_" + t.id + ".png"));
        }
    if (auto* a = windowcheck::setting(w, "theme_" + wasTheme)) a->click();
    tabs->setCurrentIndex(was);
    QApplication::processEvents();
}

// An import's checks (owner, 2026-12-04): an amber banner on the tab, the tab's name in amber with an amber "!", until
// the banner is dismissed; the other tabs stay plain.
static void checkImportMarks(QWidget& w, const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    const QColor amber = checkcolour::colour();
    for (const theme::Tokens& t : theme::all()) {
        lines << QString("     check colour %1: contrast %2 on the %3 window").arg(t.check.name()).arg(theme::contrast(t.check, t.window), 0, 'f', 2).arg(t.name);
        check(theme::contrast(t.check, t.window) >= 3.0, "the check colour reads on the " + t.name + " theme");
    }
    auto* window = qobject_cast<MainWindow*>(&w);
    auto* tabs = w.findChild<QTabWidget*>("editTabs");
    int gear = -1, hero = -1;
    for (int i = 0; tabs && i < tabs->count(); ++i) {
        if (tabs->tabText(i) == "Gear") gear = i;
        if (tabs->tabText(i) == "Hero") hero = i;
    }
    check(window && gear >= 0 && hero >= 0, "the editing tabs have Gear and Hero");
    if (!window || gear < 0 || hero < 0) return;
    auto marked = [tabs, amber](int i) {
        return tabs->tabBar()->tabTextColor(i) == amber && !tabs->tabIcon(i).isNull() && !tabs->tabToolTip(i).isEmpty();
    };
    auto plain = [tabs](int i) { return !tabs->tabBar()->tabTextColor(i).isValid() && tabs->tabIcon(i).isNull(); };
    check(plain(gear) && plain(hero), "no tab is marked before an import");
    window->showImportChecks("Gear", {"A line to check by hand"});
    QApplication::processEvents();
    QPushButton* dismiss = tabs->widget(gear)->findChild<QPushButton*>("importDismiss");
    check(marked(gear) && plain(hero) && dismiss && !dismiss->parentWidget()->isHidden(),
          "an import's checks show on their tab, and only that tab is marked in amber");
    saveImportShots(w, tabs, gear);
    if (dismiss) dismiss->click();
    QApplication::processEvents();
    check(plain(gear) && dismiss && dismiss->parentWidget()->isHidden(), "Dismiss hides the checks and clears the tab's mark");
    window->showImportChecks("Hero", {"Another line"});
    window->showImportChecks("Hero", {});
    check(plain(hero), "an import with nothing to check leaves its tab plain");
}

// Import from Game on a Hero Memory inventory and on the Slates tab: each lists only its own kind (the slate and the
// memory searched after the gear) and adds the ticked one to its inventory, one Undo step.
static void checkGameItemsTabs(QWidget& w, QAction* undo, int first, const std::function<void(bool, const QString&)>& check) {
    auto* hero = w.findChild<HeroEditor*>();
    auto* slates = w.findChild<SlateEditor*>();
    QDialog* progress = hero ? hero->memoryInventoryDialog(2) : nullptr;
    QPushButton* fromGame = nullptr;
    for (QPushButton* b : progress ? progress->findChildren<QPushButton*>() : QList<QPushButton*>())
        if (b->text() == "Import from game...") fromGame = b;
    check(hero && slates && fromGame, "Import from Game: a Hero Memory inventory and the Slates tab have the button");
    if (!hero || !slates || !fromGame) return;
    // The hover cards of a slate and a memory that are not in the build.
    const auto& items = qobject_cast<MainWindow*>(&w)->gameItems();
    const ItemCard card = slates->cardFor(items[static_cast<std::size_t>(first + 2)].item);
    hero->showCardFor(items[static_cast<std::size_t>(first + 3)].item, {"a check"}, QRect(100, 100, 40, 40));
    hero->hideCard();
    check(card.name == "Goddess of Deception's Divinity (L)" && card.rows.size() == 5,
          "Import from Game: a price-checked slate's card, with its five talent nodes");
    auto pickAndAdd = [](int index, int& shown) {
        QTimer::singleShot(0, [index, &shown] {
            auto* dialog = qobject_cast<GameItemsDialog*>(QApplication::activeModalWidget());
            shown = dialog ? dialog->shown() : -1;
            if (!dialog) return;
            dialog->pick(index, true);
            dialog->accept();
        });
    };
    const int memoriesBefore = hero->inventoryTilesForTest(2);
    int shown = -1;
    pickAndAdd(first + 3, shown);
    fromGame->click();
    hero->memoryInventoryDialog(2);   // its tiles again (the dialog is not shown here)
    check(shown == 11 && hero->inventoryTilesForTest(2) == memoriesBefore + 1,
          "Import from Game on a memory inventory lists the price-checked memory and adds it");
    undo->trigger();
    hero->memoryInventoryDialog(2);   // the inventory as the build has it now
    check(hero->inventoryTilesForTest(2) == memoriesBefore, "Import from Game: one Undo takes the memory back");
    hero->memoryInventoryDialog(2)->close();
    const int slatesBefore = static_cast<int>(slates->inventoryForTest().size());
    shown = -1;
    pickAndAdd(first + 2, shown);
    emit slates->importFromGame();
    check(shown == 13 && slates->inventoryForTest().size() == slatesBefore + 1 &&
              slates->inventoryForTest().contains("Goddess of Deception's Divinity (L)"),
          "Import from Game on the Slates tab lists the price-checked slate and adds it");
    undo->trigger();
    check(static_cast<int>(slates->inventoryForTest().size()) == slatesBefore, "Import from Game: one Undo takes the slate back");
}

// Import from Game on the Follower tab: a price-checked Tartarus skill goes into the open slot with its supports, only
// where it fits (a Lone Wolf skill on a Lone Wolf follower); one Undo step each.
static void checkGameItemsFollower(QWidget& w, QAction* undo, int first, const std::function<void(bool, const QString&)>& check) {
    auto* follower = w.findChild<FollowerEditor*>();
    if (!follower) return;
    const QString before = follower->followerName();
    follower->chooseFollower(0, "Tartarus: Thunder Spike III");   // Selene, a Lone Wolf
    follower->openSlot(1);
    auto equip = [&](int index) {
        int shown = -1;
        QTimer::singleShot(0, [index, &shown] {
            auto* dialog = qobject_cast<GameItemsDialog*>(QApplication::activeModalWidget());
            shown = dialog ? dialog->shown() : -1;
            if (!dialog) return;
            dialog->pick(index, true);
            dialog->accept();
        });
        emit follower->importFromGame();
        return shown;
    };
    const int shown = equip(first + 16);   // Tartarus: Frost Spike III
    const bool equipped = follower->slotSkills().value(1) == "Tartarus: Frost Spike III";
    follower->openSlot(2);
    equip(first + 15);   // Origin Tartarus: Ice Shot III, a Witch Rat skill
    check(shown == 6 && equipped && follower->slotSkills().value(2) != "Origin Tartarus: Ice Shot III",
          "Import from Game on the Follower tab equips a price-checked Tartarus skill in the open slot, only where it fits");
    follower->openSlot(-1);
    equip(first + 14);   // the Legendary Witch Rat letter
    check(follower->followerName() == "Witch Rat Follower" && follower->slotSkills().value(0) == "Tartarus: Swift Shadow Raid III",
          "Import from Game: a price-checked follower becomes the follower, with its Initial Skill");
    undo->trigger();
    undo->trigger();
    undo->trigger();
    follower->openSlot(-1);
    check(follower->followerName() == before, "Import from Game: Undo takes the equipped skill and the follower change back");
}

// Import from Game (owner, 2026-12-06): price checks the game writes to its log while the app is open (the owner's two
// searches, tests/gamelog/price_checks.log, written in two goes as the game does) fill a list the Gear tab's Import from
// Game adds from (its gear only), ticked items in one Undo step; a search still being written waits. The list is never
// in the build.
static void checkGameItems(QWidget& w, QAction* undo, const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    auto* window = qobject_cast<MainWindow*>(&w);
    auto* gear = w.findChild<GearEditor*>();
    QString fixture;
    for (QDir dir(QCoreApplication::applicationDirPath()); fixture.isEmpty(); dir.cdUp()) {
        if (dir.exists("tests/gamelog/price_checks.log")) fixture = dir.filePath("tests/gamelog/price_checks.log");
        if (dir.isRoot()) break;
    }
    QFile source(fixture);
    check(window && gear && window->gameLogWatcher() && source.open(QIODevice::ReadOnly), "Import from Game: the window reads the game's log, and the fixture log is found");
    if (!window || !gear || !window->gameLogWatcher() || !source.isOpen()) return;
    const QByteArray searches = source.readAll();
    // A game folder of the check's own: TOB_SETTINGS_DIR keeps the owner's settings untouched.
    QDir settingsDir(qEnvironmentVariable("TOB_SETTINGS_DIR"));
    settingsDir.mkpath("game");
    QSettings settings;
    const QVariant folderBefore = settings.value("gameLogDir");
    settings.setValue("gameLogDir", settingsDir.filePath("game"));
    QFile log(settingsDir.filePath("game/UE_game.log"));
    log.open(QIODevice::WriteOnly | QIODevice::Truncate);
    log.write("[2026.12.06-14.00.00:000][  0]LogInit: a price check made before the app opened is not read\n");
    log.flush();
    window->gameLogWatcher()->poll();   // the log's end, where reading starts
    const std::size_t before = window->gameItems().size();
    const int split = searches.indexOf("----Socket SendMessage End----") - 200;   // the first search, half written
    log.write(searches.left(split));
    log.flush();
    window->gameLogWatcher()->poll();
    check(window->gameItems().size() == before, "Import from Game: a search still being written waits");
    log.write(searches.mid(split));
    log.flush();
    window->gameLogWatcher()->poll();
    const auto& items = window->gameItems();
    const bool read = items.size() == before + 43 && items[before + 31].item.value("name", "") == "Ralph's Laws" && items[before + 33].item.value("name", "") == "Memory of Progress" && items[before + 15].item.value("name", "") == "Origin Tartarus: Ice Shot III" && items[before + 8].item.value("name", "") == "Nether King's Divinity" && items[before + 5].item.value("name", "") == "Fallen Starlight (Lv86)" && items[before + 4].item.value("name", "") == "Memory of Progress" && items[before].item.value("name", "") == "Dark Gaze Scepter" &&
                      items[before + 1].item.value("name", "") == "Coldness Tracer's Tear" && items[before].notes.isEmpty() &&
                      items[before + 2].item.value("name", "") == "Goddess of Deception's Divinity (L)" &&
                      items[before + 3].item.value("name", "") == "Memory of Progress";
    lines << QString("     price-checked: %1 item(s)").arg(items.size() - before);
    check(read, "Import from Game: the price checks become a Dark Gaze Scepter, a Coldness Tracer's Tear, a Goddess of "
                "Deception slate and two Memories of Progress");
    log.close();
    settings.setValue("gameLogDir", folderBefore);
    if (!read) return;
    const int inventoryBefore = static_cast<int>(gear->inventoryLabels().size());
    int shown = -1;
    QTimer::singleShot(0, [&] {
        auto* dialog = qobject_cast<GameItemsDialog*>(QApplication::activeModalWidget());
        shown = dialog ? dialog->shown() : -1;
        if (!dialog) return;
        dialog->pick(static_cast<int>(before), true);
        dialog->pick(static_cast<int>(before) + 1, true);
        // Dev: TOB_UITEST_IMPORT_SHOT=<folder> also saves the list as shown.
        if (const QString dir = qEnvironmentVariable("TOB_UITEST_IMPORT_SHOT"); !dir.isEmpty()) {
            QApplication::processEvents();
            dialog->grab().save(QDir(dir).filePath("import_from_game.png"));
        }
        dialog->accept();
    });
    emit gear->importFromGame();
    check(shown == 13 && static_cast<int>(gear->inventoryLabels().size()) == inventoryBefore + 2 &&
              items[before].added && items[before + 1].added,
          "Import from Game lists the price-checked items and adds the ticked ones to the inventory");
    undo->trigger();
    check(static_cast<int>(gear->inventoryLabels().size()) == inventoryBefore, "Import from Game: one Undo takes both items back");
    checkGameItemsTabs(w, undo, static_cast<int>(before), check);
    checkGameItemsFollower(w, undo, static_cast<int>(before), check);
}

void windowcheck::gameImport(Run& run) {
    checkImportMarks(run.w, run.check, run.lines);
    checkGameItems(run.w, run.undo, run.check, run.lines);
}
