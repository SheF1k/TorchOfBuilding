// The window check's runs on how the app starts (each a start of its own, not an area): with no build named, and after a
// crash.
#include "window_check.h"

#include "MainWindow.h"
#include "Preferences.h"
#include "SummaryPage.h"
#include "Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSettings>

#include <map>

// A fresh build's Summary keeps every section's empty slots (owner, 2026-12-06: a bare "No ..." line in each left a
// sparse page): the hero and its traits, the skill slots, the follower's three, the talent pages, the Pactspirit chains.
static void checkFreshSummary(QWidget& w, const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    auto* page = w.findChild<SummaryPage*>();
    if (!page) return check(false, "the fresh build's Summary shows its empty slots (no Summary page)");
    page->refreshNow();
    QApplication::processEvents();
    std::map<QString, int> empty;
    for (QFrame* box : page->findChildren<QFrame*>()) {
        if (box->objectName() != "summarySection" && box->objectName() != "summaryConfig") continue;
        const auto* head = box->findChild<QLabel*>("summaryJump");
        if (!head) continue;
        int n = 0;
        for (QWidget* c : box->findChildren<QWidget*>("summaryPicture")) n += c->isVisibleTo(page) ? 1 : 0;
        empty[head->property("tab").toString()] = n;
    }
    QStringList seen;
    for (const auto& [tab, n] : empty) seen << QString("%1 %2").arg(tab).arg(n);
    lines << "     fresh Summary, empty slots: " + seen.join(", ");
    // Hero 1 + 8, Skills 9, Follower 4, Talents 4 + 5, Pactspirits 3 x 7, Slates the empty board.
    check(empty["Hero"] >= 9 && empty["Skills"] >= 9 && empty["Follower"] >= 4 && empty["Talents"] >= 9 && empty["Pactspirits"] >= 21 &&
              empty["Slates"] >= 1,
          "a fresh build's Summary keeps every section's empty slots");
    if (const QString dir = qEnvironmentVariable("TOB_SUMMARY_SHOT"); !dir.isEmpty())
        if (QWidget* content = page->findChild<QWidget*>("summaryContent")) content->grab().save(QDir(dir).filePath("summary_fresh.png"));
}

// TOB_UITEST_FRESH: the window opens as the app does with no build named, on a fresh, clean new build (owner,
// 2026-11-10), with nothing added to Recent.
void windowcheck::freshStart(MainWindow& w, const Check& check, QStringList& lines) {
    const QAction* undo = action(w, "Undo");
    // A package with a start build (data/start_build.txt) opens on it instead, as clean.
    const QString shipped = w.property("startBuild").toString();
    const QString start = shipped.isEmpty() ? QString("Untitled build") : shipped;
    lines << "     start: " + w.windowTitle();
    check(w.windowTitle().startsWith(start + " - ") && undo && !undo->isEnabled(),
          shipped.isEmpty() ? "the app starts on a fresh new build, clean, with nothing to undo"
                            : "the app starts on the package's start build (" + shipped + "), clean, with nothing to undo");
    const QStringList recent = QSettings().value("recentBuilds").toStringList();
    check(shipped.isEmpty() ? recent.isEmpty() : recent.size() == 1 && QFileInfo(recent[0]).fileName() == shipped,
          shipped.isEmpty() ? "starting adds nothing to Recent" : "starting adds only the start build to Recent");
    if (shipped.isEmpty()) checkFreshSummary(w, check, lines);
    // A fresh install opens in the Game theme, listed first under Settings > Theme (owner, 2026-12-06).
    const auto* game = setting(w, "theme_game");
    check(theme::current().id == "game" && theme::all().front().id == "game" && game && game->isChecked(),
          "a fresh install opens in the Game theme, first under Settings > Theme");
}

// TOB_UITEST_REOPEN (with TOB_UITEST_FRESH: the app's own start): the settings ask for the last build, and Recent's first is
// gone from the disk (tools/window_check.ps1 writes them).
void windowcheck::reopenStart(MainWindow& w, const Check& check, QStringList&) {
    const QAction* undo = action(w, "Undo");
    check(w.windowTitle().startsWith("Mia_Sage_2.json - ") && undo && !undo->isEnabled(), "the app starts on the last build that is still there: " + w.windowTitle());
}

// TOB_UITEST_RESTART (with TOB_UITEST_FRESH): an unsaved edit, a bigger interface and Restart now; the app that comes up
// has both.
void windowcheck::restart(MainWindow& w, const Check& check, QStringList& lines) {
    auto* box = w.findChild<QPlainTextEdit*>("extraLines");
    if (prefs::scale() == 100) {
        box->setPlainText("+8% Cast Speed");
        setting(w, "settingRestart");   // makes the Settings window
        auto* size = w.findChild<QComboBox*>("settingScale");
        size->setCurrentIndex(size->findData(150));
        setting(w, "settingRestart")->click();
        return;
    }
    lines << QString("     at 150% the window needs %1 x %2").arg(w.minimumSizeHint().width()).arg(w.minimumSizeHint().height());
    check(w.minimumSizeHint().height() + 32 <= 825, "at 125% the window fits a 1080p screen (1920 x 1032 above the taskbar)");
    check(prefs::runningScale() == 150 && qAbs(w.devicePixelRatioF() - 1.5) < 0.01, "a restart applies the interface size");
    check(!qEnvironmentVariableIsSet("QT_SCALE_FACTOR"), "and leaves nothing for the apps it starts");
    check(box && box->toPlainText() == "+8% Cast Speed" && w.windowTitle().contains('*'), "the unsaved build is back after it");
}

// TOB_UITEST_RECOVER: the settings folder holds an autosave ("+7% Cast Speed"); the window comes up with it, unsaved.
void windowcheck::recovery(MainWindow& w, const Check& check, QStringList&) {
    const auto* box = w.findChild<QPlainTextEdit*>("extraLines");
    check(box && box->toPlainText() == "+7% Cast Speed" && w.windowTitle().contains('*'),
          "an autosave left by a crash is offered back and loads unsaved");
}
