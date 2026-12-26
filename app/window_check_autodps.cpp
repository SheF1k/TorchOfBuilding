// The window check's autodps area: Settings > Auto-update DPS. Off, an edit is still an Undo step and autosaved, the results
// wait for Recalculate under a bar that says so, and nothing worked out for the build before is shown as current.
#include "window_check.h"

#include "DummyPage.h"
#include "Editors.h"
#include "LoadoutBar.h"
#include "MainWindow.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QTabWidget>

void windowcheck::autodps(Run& run) {
    MainWindow& w = run.w;
    const Check& check = run.check;
    auto* setting = windowcheck::setting(w, "settingAutoDps");
    auto* bar = w.findChild<QWidget*>("staleBar");
    auto* text = w.findChild<QLabel*>("staleText");
    auto* button = w.findChild<QPushButton*>("recalculate");
    auto* loadouts = w.findChild<LoadoutBar*>("loadoutBar");
    auto* skills = w.findChild<SkillsEditor*>();
    auto* dummy = w.findChild<DummyPage*>("dummyPage");
    check(setting && bar && text && button && loadouts && skills && dummy, "Settings has Auto-update DPS, and the results a Recalculate button");
    if (!setting || !bar || !text || !button || !loadouts || !skills || !dummy) return;
    auto settle = [&w] {
        while (w.recalculationWaits()) QApplication::processEvents(QEventLoop::AllEvents, 20);
    };
    auto headline = [&w] {   // the big DPS figure
        for (const QLabel* l : w.findChildren<QLabel*>())
            if (l->text().contains("xx-large") && l->isVisibleTo(&w)) return l->text();
        return QString();
    };
    auto stale = [&] { return text->text().startsWith("Out of date") && button->isEnabled() && !bar->isHidden(); };
    const QString edit = QString(kEdit) + "\n+300% additional Spell Damage";
    const QString before = headline();
    check(setting->isChecked() && bar->isHidden() && !before.isEmpty(), "Auto-update DPS is on by default, with no bar");
    const QString undoText = run.box->toPlainText();

    setting->setChecked(false);
    check(!bar->isHidden() && !button->isEnabled() && !stale() && !QSettings().value("autoUpdateDps", true).toBool(),
          "off, the bar shows, the results are still current and the choice is remembered");
    loadouts->waitForDps();
    run.box->setPlainText(edit);
    settle();
    check(stale() && headline() == before, "an edit leaves the DPS as it was, marked out of date");
    // Dev: TOB_AUTODPS_SHOT=<png> saves the window then.
    if (const QString shot = qEnvironmentVariable("TOB_AUTODPS_SHOT"); !shot.isEmpty()) w.grab().save(shot);
    const bool noDps = !loadouts->dps().at(loadouts->active()) && !loadouts->picker()->currentText().contains("  -  ");
    check(noDps, "the loadout bar shows no DPS of the build before the edit");
    const QString autosave = QDir(qEnvironmentVariable("TOB_SETTINGS_DIR")).filePath("autosave.json");
    wait(600);
    QFile saved(autosave);
    check(saved.open(QIODevice::ReadOnly) && saved.readAll().contains("+300% additional Spell Damage"), "the edit is autosaved without a calculation");
    saved.close();

    run.undo->trigger();
    settle();
    check(run.box->toPlainText() == undoText && stale() && headline() == before, "Undo takes that edit back alone, without a calculation");
    run.redo->trigger();
    settle();
    check(run.box->toPlainText() == edit && stale(), "Redo brings it again");

    button->click();
    const QString edited = headline();
    check(edited != before && !stale() && !button->isEnabled(), "Recalculate works out the build as it is");
    run.undo->trigger();
    settle();
    for (QShortcut* s : w.findChildren<QShortcut*>())
        if (s->key() == QKeySequence(Qt::Key_F5)) emit s->activated();
    check(headline() == before && !stale(), "so does F5, back at the first DPS");

    run.box->setPlainText(edit);
    settle();
    const bool wasStale = stale();
    dummy->recount();
    check(wasStale && !stale() && headline() == edited, "a Dummy run works the build out first");
    dummy->stop();
    run.undo->trigger();
    settle();
    const bool again = stale();
    setting->setChecked(true);
    check(again && bar->isHidden() && headline() == before, "switching it on works the results out at once and hides the bar");
    run.box->setPlainText(edit);
    settle();
    const bool follows = headline() == edited;
    run.undo->trigger();
    settle();
    check(follows && headline() == before && QSettings().value("autoUpdateDps").toBool(), "on again, the DPS follows each edit");
}
