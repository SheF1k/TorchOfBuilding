// The window check's themes area: the colours of every theme read, and the Main tab's rows are at full height. Switching
// the live window through the themes is a run of its own (TOB_UITEST_THEMES).
#include "window_check.h"

#include "MainWindow.h"
#include "Theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFrame>
#include <QLabel>
#include <QTabWidget>

// The Main tab's rows (StatRows, owner 2026-12-06): boxes with the App style's corners, none squeezed below its height
// (a list longer than its place scrolls).
static void checkStatRows(QWidget& w, const std::function<void(bool, const QString&)>& check, QStringList& lines, const QString& when) {
    int rows = 0;
    QStringList squeezed;
    for (QFrame* row : w.findChildren<QFrame*>("statRow")) {
        if (!row->isVisible()) continue;
        ++rows;
        // Its full height at its width (a name may wrap in a narrow panel).
        const int full = row->hasHeightForWidth() ? row->heightForWidth(row->width()) : row->sizeHint().height();
        if (row->height() < full) squeezed << QString("%1 of %2 px: %3").arg(row->height()).arg(full).arg(row->findChild<QLabel*>()->text());
    }
    lines << QString("     Main tab rows %1: %2, squeezed %3").arg(when).arg(rows).arg(squeezed.size());
    for (const QString& s : squeezed) lines << "     squeezed " + s;
    check(rows >= 10 && squeezed.isEmpty(), "the Main tab's DPS and defence rows show at full height " + when);
}

// Themes (owner, 2026-12-06): the colours that carry meaning (the amber check colour, errors, DPS gains and losses) read on
// each theme's window and hover cards, and text reads. Arithmetic only, so the window check runs it for every theme; the
// live switching is its own run (themeSwitches), made after a change to a theme (owner: keep the checks quick).
static void checkThemeColours(const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    for (const theme::Tokens& t : theme::all()) {
        lines << QString("     theme %1: check colour %2, error %3, gain %4, loss %5 on the window; gain %6, loss %7 on cards")
                     .arg(t.id)
                     .arg(theme::contrast(t.check, t.window), 0, 'f', 2)
                     .arg(theme::contrast(t.error, t.window), 0, 'f', 2)
                     .arg(theme::contrast(t.gain, t.window), 0, 'f', 2)
                     .arg(theme::contrast(t.loss, t.window), 0, 'f', 2)
                     .arg(theme::contrast(t.gain, t.cardBottom), 0, 'f', 2)
                     .arg(theme::contrast(t.loss, t.cardBottom), 0, 'f', 2);
        check(theme::contrast(t.check, t.window) >= 3.0 && theme::contrast(t.error, t.window) >= 3.0, "the check colour and errors read on the " + t.name + " window");
        check(theme::contrast(t.gain, t.window) >= 3.0 && theme::contrast(t.loss, t.window) >= 3.0 && theme::contrast(t.gain, t.cardBottom) >= 3.0 &&
                  theme::contrast(t.loss, t.cardBottom) >= 3.0,
              "DPS gains and losses read on the " + t.name + " window and cards");
        check(theme::contrast(t.text, t.window) >= 7.0 && theme::contrast(t.muted, t.window) >= 3.0 && theme::contrast(t.cardText, t.cardBottom) >= 7.0 &&
                  theme::contrast(t.cardMuted, t.cardBottom) >= 3.0,
              "text and muted text read on the " + t.name + " window and cards");
    }
}

void windowcheck::themes(Run& run) {
    checkThemeColours(run.check, run.lines);
    checkStatRows(run.w, run.check, run.lines, "as opened");
}

// TOB_UITEST_THEMES=<id>[,<id>...] or "all": View > Theme and View > App style switch the look at once
// and are saved, for the themes named (the first also in Square and Soft), the Main tab's rows rebuilt at full height;
// TOB_UITEST_THEME_SHOT=<folder> saves the window and the Sheet tab in each named theme and both styles.
void windowcheck::themeSwitches(MainWindow& w, const Check& check, QStringList& lines) {
    const QString wasTheme = theme::current().id;
    const theme::Shape wasShape = theme::shape();
    check(theme::saved() == wasTheme && theme::savedShape() == wasShape, "the saved theme and App style are the ones shown");
    checkStatRows(w, check, lines, "at the start");
    const QString shots = qEnvironmentVariable("TOB_UITEST_THEME_SHOT");
    QStringList wanted = qEnvironmentVariable("TOB_UITEST_THEMES").split(',', Qt::SkipEmptyParts);
    if (wanted.contains("all"))
        for (const theme::Tokens& t : theme::all()) wanted << t.id;
    bool first = true;
    for (const theme::Tokens& t : theme::all()) {
        if (!wanted.contains(t.id)) continue;
        auto* action = w.findChild<QAction*>("theme_" + t.id);
        check(action != nullptr, "View > Theme has " + t.name);
        if (!action) continue;
        action->trigger();
        QApplication::processEvents();
        check(theme::current().id == t.id && theme::saved() == t.id && QApplication::palette().color(QPalette::Window) == t.window &&
                  w.palette().color(QPalette::Window) == t.window && action->isChecked(),
              t.name + " applies at once and is saved");
        // Both App styles on the first theme named (every theme with its screenshots): a switch re-styles the whole window.
        if (shots.isEmpty() && !first) continue;
        first = false;
        for (const theme::Shape shape : {theme::Shape::Square, theme::Shape::Soft}) {
            auto* style = w.findChild<QAction*>("appStyle_" + theme::shapeId(shape));
            check(style != nullptr, "View > App style has " + theme::shapeName(shape));
            if (!style) continue;
            style->trigger();
            QApplication::processEvents();
            const bool square = shape == theme::Shape::Square;
            check(theme::shape() == shape && theme::savedShape() == shape && style->isChecked() &&
                      qApp->styleSheet().contains(square ? "border-radius: 0px" : "border-radius: 4px") &&
                      theme::radius() == (square ? 0 : 6) && theme::pill(20) == (square ? 0 : 10),
                  theme::shapeName(shape) + " applies at once and is saved (" + t.name + ")");
            if (!shots.isEmpty()) {
                w.grab().save(QDir(shots).filePath("theme_" + t.id + "_" + theme::shapeId(shape) + ".png"));
                if (auto* results = w.findChild<QTabWidget*>("resultTabs")) {   // and the Sheet tab
                    const int was = results->currentIndex();
                    for (int i = 0; i < results->count(); ++i)
                        if (results->tabText(i) == "Sheet") results->setCurrentIndex(i);
                    QApplication::processEvents();
                    results->grab().save(QDir(shots).filePath("sheet_" + t.id + "_" + theme::shapeId(shape) + ".png"));
                    results->setCurrentIndex(was);
                }
            }
        }
    }
    if (auto* a = w.findChild<QAction*>("appStyle_" + theme::shapeId(wasShape))) a->trigger();
    if (auto* a = w.findChild<QAction*>("theme_" + wasTheme)) a->trigger();
    QApplication::processEvents();
    check(theme::current().id == wasTheme && theme::shape() == wasShape, "the theme and App style are put back");
    checkStatRows(w, check, lines, "after the switches rebuilt them");
    check(!wanted.isEmpty(), "TOB_UITEST_THEMES names a theme (or all)");
}
