// The window check's language run, third part (TOB_UITEST_LANGUAGE=results): the Summary tab and the results beside the build.
#include "window_check_language.h"

#include "Lang.h"
#include "MainWindow.h"
#include "NotesPage.h"

#include <nlohmann/json.hpp>

#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QTabWidget>
#include <QTextEdit>

namespace {

using namespace langcheck;

// Brings the results tab holding `page` to the front.
void showResult(MainWindow& w, const QWidget* page) {
    auto* results = w.findChild<QTabWidget*>("resultTabs");
    for (int i = 0; results && i < results->count(); ++i)
        if (results->widget(i) == page || results->widget(i)->isAncestorOf(page)) results->setCurrentIndex(i);
    QApplication::processEvents();
}

void save(QWidget& widget, const QString& shots, const QString& name) {
    QApplication::processEvents();
    if (!shots.isEmpty()) widget.grab().save(QDir(shots).filePath(name + ".png"));
}

// Notes, on a tab without any and beside another tab's; what is stored stays as typed.
void checkNotes(MainWindow& w, const Check& check, const QString& shots) {
    auto* notes = w.findChild<NotesPage*>("notesPage");
    check(notes != nullptr, "the Notes tab is there");
    if (!notes) return;
    showResult(w, notes);
    showTab(w, "hero");
    checkPage(*notes, "Notes", check, true, 12);
    check(!english(notes->editor()->placeholderText()) && notes->editor()->placeholderText().size() > 20,
          "an empty note says what it is for: " + notes->editor()->placeholderText());
    notes->editor()->insertPlainText("x");
    showTab(w, "gear");
    checkPage(*notes, "Notes beside another tab's", check, true, 13);
    save(w, shots, "notes");
    showTab(w, "hero");
    notes->editor()->clear();
    check(notes->notedTabs() == 0, "the note is gone again");
}

} // namespace

void windowcheck::languageResults(MainWindow& w, const Check& check, QStringList& lines) {
    check(lang::running() == qEnvironmentVariable("TOB_LANG") && !lang::english(), "the app runs in the language asked for: " + lang::running());
    const QString shots = qEnvironmentVariable("TOB_LANGUAGE_SHOT");   // as in language()
    if (!shots.isEmpty()) useRealFonts(w);
    checkNotes(w, check, shots);
    Q_UNUSED(lines);
}
