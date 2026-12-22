// The window check's loadouts area: the Build Loadouts bar and Edit Loadouts.
#include "window_check.h"

#include "LoadoutBar.h"
#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QKeySequence>
#include <QShortcut>
#include <QTabWidget>
#include <QTableWidget>

// Build Loadouts (owner, 2026-11-22): the bar above the results panel; a new loadout, Ctrl+1 and Ctrl+Tab switch, each
// one Undo step; Edit Loadouts lists each one's Full DPS. Undone back to the build as opened.
static void checkLoadouts(QWidget& w, QAction* undo, const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    auto* bar = w.findChild<LoadoutBar*>("loadoutBar");
    QTabWidget* results = nullptr;
    if (bar)
        for (QTabWidget* t : bar->parentWidget()->findChildren<QTabWidget*>(Qt::FindDirectChildrenOnly))
            if (t->tabText(0) == "Main") results = t;
    check(bar && results && bar->picker()->itemText(bar->picker()->count() - 1) == "Edit Loadouts..." && bar->count() == 1,
          "the Build Loadouts drop-down sits above the results panel, with Default and Edit Loadouts...");
    if (!bar || !undo) return;
    bar->addNew(true);
    QApplication::processEvents();
    check(bar->count() == 2 && bar->active() == 1 && undo->isEnabled() && w.windowTitle().contains('*'),
          "New Copy adds a loadout, makes it active and marks the build unsaved");
    // Ctrl+1 and Ctrl+Tab by their shortcuts: offscreen, sent key presses reach them or not by which widget has the
    // focus (a sent Ctrl+digit never does), so this checks what each one does, not Qt's key handling.
    auto press = [&w](const QKeySequence& keys) {
        for (QShortcut* sc : w.findChildren<QShortcut*>())
            if (sc->key() == keys) emit sc->activated();
        QApplication::processEvents();
    };
    press(QKeySequence(QKeyCombination(Qt::ControlModifier, Qt::Key_1)));
    const int afterCtrl1 = bar->active();
    press(QKeySequence(QKeyCombination(Qt::ControlModifier, Qt::Key_Tab)));
    check(afterCtrl1 == 0 && bar->active() == 1, "Ctrl+1 switches to the first loadout, Ctrl+Tab to the next");
    emit bar->picker()->activated(bar->picker()->count() - 1);   // Edit Loadouts...
    LoadoutDialog* dialog = nullptr;
    for (QWidget* top : QApplication::topLevelWidgets())
        if (auto* d = qobject_cast<LoadoutDialog*>(top); d && d->isVisible()) dialog = d;
    bar->waitForDps();
    QApplication::processEvents();
    const auto dps = bar->dps();
    bool shown = dialog && dialog->table()->rowCount() == 2;
    for (int r = 0; shown && r < 2; ++r) {
        lines << "     loadout: " + dialog->table()->item(r, 0)->text() + " | " + dialog->table()->item(r, 1)->text() + " | " +
                     dialog->table()->item(r, 2)->text() + " | " + dialog->table()->item(r, 3)->text();
        shown = dps[r] && *dps[r] > 0 && dialog->table()->item(r, 1)->text().endsWith("T");
    }
    check(shown, "Edit Loadouts lists both loadouts with their Full DPS");
    if (dialog) dialog->hide();
    undo->trigger();   // the Ctrl+Tab
    undo->trigger();   // the Ctrl+1
    QApplication::processEvents();
    check(bar->count() == 2 && bar->active() == 1, "Undo takes loadout switches back one at a time");
    undo->trigger();   // New Copy
    QApplication::processEvents();
    check(bar->count() == 1, "Undo takes a new loadout back");
}

void windowcheck::loadouts(Run& run) { checkLoadouts(run.w, run.undo, run.check, run.lines); }
