// The window check's runs on how the app starts (each a start of its own, not an area): with no build named, and after a
// crash.
#include "window_check.h"

#include "MainWindow.h"
#include "SummaryPage.h"
#include "Theme.h"

#include <QAction>
#include <QApplication>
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
    // A fresh install opens in the Game theme, listed first under View > Theme (owner, 2026-12-06).
    const QMenu* themes = w.findChild<QMenu*>("themeMenu");
    check(theme::current().id == "game" && themes && !themes->actions().isEmpty() &&
              themes->actions().first()->objectName() == "theme_game" && themes->actions().first()->isChecked(),
          "a fresh install opens in the Game theme, first under View > Theme");
}

// TOB_UITEST_RECOVER: the settings folder holds an autosave ("+7% Cast Speed"); the window comes up with it, unsaved.
void windowcheck::recovery(MainWindow& w, const Check& check, QStringList&) {
    const auto* box = w.findChild<QPlainTextEdit*>("extraLines");
    check(box && box->toPlainText() == "+7% Cast Speed" && w.windowTitle().contains('*'),
          "an autosave left by a crash is offered back and loads unsaved");
}
