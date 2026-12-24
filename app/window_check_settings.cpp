// The window check's settings area: the Settings window (owner, 2026-12-24) holds every app setting, its panes and the
// default roll's slider and box work together, and the menus it replaced are gone.
#include "window_check.h"

#include "CraftDialog.h"
#include "MainWindow.h"
#include "SettingsDialog.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>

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
    check(names.mid(0, 3) == QStringList({"General", "Theme", "Performance"}), "with its panes on the left: " + names.join(", "));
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
