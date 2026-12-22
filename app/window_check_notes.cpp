// The window check's notes area: the Notes tab.
#include "window_check.h"

#include "MainWindow.h"
#include "NotesPage.h"
#include "ShareCode.h"
#include "Theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>

// The Notes tab (owner, 2026-12-06): the open editing tab's notes beside the results, with a formatting bar. Typing is
// one Undo step per pause, each formatting button one step; the notes go into the autosave and the share code, are kept
// per editing tab, and are read back in a safe subset. Everything done here is undone at the end.
static void checkNotes(QWidget& w, QAction* undo, QAction* redo, const std::function<void(bool, const QString&)>& check,
                       QStringList& lines) {
    for (const auto& [name, hex] : NotesPage::colours())
        for (const theme::Tokens& t : theme::all())
            check(theme::contrast(QColor(hex), t.paper) >= 2.9, "the notes' " + name + " reads on the " + t.name + " theme");
    const QString dirty = "<p>x<img src=\"file:///C:/Windows/win.ini\"><a href=\"https://example.com\">link</a> "
                          "<span style=\"color:#123456; font-size:40pt\">y</span><span style=\"color:#d64541\">z</span>"
                          "</p><table><tr><td>cell</td></tr></table>";
    const QString clean = NotesPage::sanitise(dirty);
    lines << "     sanitised note: " + clean;
    check(!clean.contains("img") && !clean.contains("href") && !clean.contains("123456") && !clean.contains("font-size") &&
              !clean.contains("table") && clean.contains("color:#d64541") && clean.contains("link") && !clean.contains("<u>") &&
              clean.endsWith("<p>cell</p>"),
          "a note keeps its text and the tab's colours; pictures, links, tables and other styles are dropped");
    auto* notes = w.findChild<NotesPage*>("notesPage");
    auto* tabs = w.findChild<QTabWidget*>("editTabs");
    auto* results = w.findChild<QTabWidget*>("resultTabs");
    int hero = -1, gear = -1;
    for (int i = 0; tabs && i < tabs->count(); ++i) {
        if (tabs->tabText(i) == "Hero") hero = i;
        if (tabs->tabText(i) == "Gear") gear = i;
    }
    check(notes && results && results->indexOf(notes) >= 0 && hero >= 0 && gear >= 0, "the results panel has a Notes tab");
    if (!notes || !results || results->indexOf(notes) < 0 || hero < 0 || gear < 0) return;
    const int notesTab = results->indexOf(notes);
    auto wait = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    QTextEdit* edit = notes->editor();
    auto type = [edit](const QString& text) {
        for (const QChar c : text) {
            const bool enter = c == '\n';
            QKeyEvent press(QEvent::KeyPress, enter ? int(Qt::Key_Return) : int(c.toUpper().unicode()), Qt::NoModifier,
                            enter ? QString("\r") : QString(c));
            QApplication::sendEvent(edit, &press);
        }
        QApplication::processEvents();
    };
    auto stored = [edit] { return NotesPage::toStored(*edit->document()); };
    auto press = [notes](const char* name) {
        if (auto* b = notes->findChild<QToolButton*>(name)) b->click();
        QApplication::processEvents();
    };
    const int wasEditTab = tabs->currentIndex(), wasResultTab = results->currentIndex();
    tabs->setCurrentIndex(hero);
    results->setCurrentIndex(notesTab);
    QApplication::processEvents();
    check(notes->tab() == "hero" && notes->findChild<QLabel*>("notesHeading")->text().contains("Hero") &&
              edit->toPlainText().isEmpty() && results->tabText(notesTab) == "Notes",
          "the Notes tab shows the open editing tab's notes (Hero, none yet)");
    edit->setFocus();
    type("Take  Sage\n\nBelt");
    check(w.windowTitle().contains('*') && undo->isEnabled() && results->tabText(notesTab) == "Notes (1)",
          "typing a note marks the build unsaved and the tab counts it");
    wait(1400);   // past the notes' pause (1 s) and an autosave (TOB_AUTOSAVE_MS)
    QFile file(QDir(qEnvironmentVariable("TOB_SETTINGS_DIR")).filePath("autosave.json"));
    nlohmann::json autosave;
    if (file.open(QIODevice::ReadOnly)) autosave = nlohmann::json::parse(file.readAll().toStdString(), nullptr, false);
    std::string heroNote;
    if (autosave.is_object() && autosave.contains("build") && autosave["build"].contains("notes"))
        heroNote = autosave["build"]["notes"].value("hero", "");
    lines << "     hero note: " + QString::fromStdString(heroNote);
    check(heroNote == "<p>Take  Sage</p><p style=\"-qt-paragraph-type:empty\"></p><p>Belt</p>",
          "the autosave holds the note, as typed, as the build's notes.hero");
    if (autosave.is_object()) {
        const QString code = sharecode::encode(autosave["build"]);
        const auto back = sharecode::decode(code);
        lines << QString("     share code with notes: %1 characters").arg(code.size());
        check(back && (*back)["notes"] == autosave["build"]["notes"], "a share code carries the notes");
    }
    edit->selectAll();
    press("notesBold");
    press("notesColourAmber");
    press("notesBullets");
    const QString formatted = stored();
    lines << "     formatted: " + formatted;
    check(formatted.startsWith("<ul><li><b><span style=\"color:#b87a00\">Take  Sage</span></b></li>") &&
              formatted.endsWith("</li></ul>"),
          "Bold, Amber and List format the selection");
    undo->trigger();
    QApplication::processEvents();
    check(!stored().contains("<ul>") && stored().contains("color:#b87a00"), "Undo takes back one formatting button");
    redo->trigger();
    QApplication::processEvents();
    check(stored() == formatted, "Redo brings it back");
    edit->selectAll();
    press("notesClear");
    check(stored() == "<p>Take  Sage</p><p style=\"-qt-paragraph-type:empty\"></p><p>Belt</p>",
          "Clear formatting leaves plain text");
    undo->trigger();
    for (int i = 0; i < 3; ++i) undo->trigger();   // List, Amber, Bold
    QApplication::processEvents();
    const QString plain = stored();
    undo->trigger();   // the typing
    QApplication::processEvents();
    check(plain == heroNote.c_str() && edit->toPlainText().isEmpty() && results->tabText(notesTab) == "Notes",
          "the typed note was one Undo step");
    for (int i = 0; i < 4; ++i) redo->trigger();
    QApplication::processEvents();
    check(stored() == formatted, "Redo brings the note and its formatting back");
    tabs->setCurrentIndex(gear);
    QApplication::processEvents();
    auto* others = notes->findChild<QLabel*>("notesOthers");
    check(notes->tab() == "gear" && edit->toPlainText().isEmpty() && others && others->text().endsWith("Hero"),
          "the Gear tab has notes of its own, and the other tabs' notes are named");
    type("Gear note");
    wait(1100);
    tabs->setCurrentIndex(hero);
    QApplication::processEvents();
    check(stored() == formatted && results->tabText(notesTab) == "Notes (2)", "back on Hero, its note is as it was");
    for (int i = 0; i < 5; ++i) undo->trigger();   // the Gear note, List, Amber, Bold, the Hero note
    QApplication::processEvents();
    check(notes->notedTabs() == 0 && results->tabText(notesTab) == "Notes", "Undo takes every note back");
    tabs->setCurrentIndex(wasEditTab);
    results->setCurrentIndex(wasResultTab);
    QApplication::processEvents();
}

void windowcheck::notes(Run& run) { checkNotes(run.w, run.undo, run.redo, run.check, run.lines); }
