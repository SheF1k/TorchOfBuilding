// The window check's language run, third part (TOB_UITEST_LANGUAGE=results): the Summary tab and the results beside the build.
#include "window_check_language.h"

#include "Lang.h"
#include "MainWindow.h"
#include "NotesPage.h"
#include "SummaryPage.h"
#include "Editors.h"
#include "FollowerEditor.h"
#include "GearView.h"
#include "HeroEditor.h"
#include "PactEditor.h"
#include "SlateEditor.h"
#include "TalentEditor.h"

#include <nlohmann/json.hpp>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEnterEvent>
#include <QLabel>
#include <QPointer>
#include <QTabWidget>
#include <QTextEdit>
#include <QScrollBar>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <set>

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

// The Summary with every section, its pictures' cards, one with nothing chosen; the player's layout as it was.
void checkSummary(MainWindow& w, const Check& check, QStringList& lines, const QString& shots) {
    showTab(w, "summary");
    auto* page = w.findChild<SummaryPage*>("summaryPage");
    check(page != nullptr, "the Summary tab is there");
    if (!page) return;
    page->showAllSections();
    windowcheck::wait(300);   // a new size draws it again after a pause
    page->refreshNow();
    checkPage(*page, "the Summary", check, true, 60);
    save(w, shots, "summary");
    std::set<QString> left;
    int cards = 0;
    const auto look = [&] {
        QApplication::processEvents();
        page->waitForDps();
        QApplication::processEvents();
        for (QWidget* top : QApplication::topLevelWidgets()) {
            if (top == &w || !top->isVisible()) continue;
            if (++cards; cards % 12 == 1) save(*top, shots, QString("summary_card_%1").arg(cards));
            for (const QString& t : textsIn(*top, true))
                if (english(t)) left.insert(t);
        }
    };
    std::vector<QPointer<QWidget>> targets;   // drawn again, the page's pictures are new ones
    for (QWidget* c : page->findChildren<QWidget*>("summaryHover")) targets.push_back(c);
    for (const QPointer<QWidget>& c : targets) {
        if (!c) continue;
        const QVariant point = c->property("hoverPoint");
        const QPointF at = point.isValid() ? QPointF(point.toPoint()) : QPointF(c->rect().center());
        QEnterEvent enter(at, at, c->mapToGlobal(at));
        QApplication::sendEvent(c, &enter);
        look();
        QEvent leave(QEvent::Leave);
        if (c) QApplication::sendEvent(c, &leave);
        for (QWidget* top : QApplication::topLevelWidgets())
            if (top != &w && top->isVisible()) top->hide();
    }
    std::vector<QPointer<ItemTile>> tiles;
    for (ItemTile* tile : page->findChildren<ItemTile*>("summaryGear")) tiles.push_back(tile);
    for (const QPointer<ItemTile>& tile : tiles) {
        if (!tile || tile->id() <= 0) continue;
        emit tile->hovered();
        look();
        if (tile) emit tile->left();
    }
    for (const QString& t : left) lines << "     in English: " + t;
    check(cards > 20 && left.size() <= 3, QString("the Summary's %1 cards: %2 texts in English").arg(cards).arg(left.size()));
    page->setSectionCollapsed("Hero", true);
    checkPage(*page, "the Summary, a section folded", check, true, 50);
    page->resetSections();

    const nlohmann::json none = nlohmann::json::object();
    SummaryPage empty({w.findChild<HeroEditor*>(), w.findChild<SkillsEditor*>(), w.findChild<GearEditor*>(), w.findChild<TalentEditor*>(),
                       w.findChild<SlateEditor*>(), w.findChild<PactEditor*>(), w.findChild<FollowerEditor*>(), &none, &none});
    empty.showAllSections();
    empty.setBuild(&none);
    empty.refreshNow();
    checkPage(empty, "the Summary of an empty build", check, false, 30);
    empty.resetSections();
    page->refreshNow();
    const auto* undo = windowcheck::action(w, lang::running() == "ru" ? QString::fromUtf8("Отменить") : QString::fromUtf8("撤销"));
    check(undo && !undo->isEnabled(), "the Summary changes nothing in the build");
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

// Every row of a results tree for each skill it can be shown for: its texts, values and hover texts. `most` is how many may
// be in English (what tlidb has no translation of).
void checkTree(MainWindow& w, const QString& tree, const QString& what, int least, int most, const Check& check, QStringList& lines, const QString& shots) {
    auto* page = w.findChild<QTreeWidget*>(tree);
    auto* skill = w.findChild<QComboBox*>("sheetSkill");
    check(page && skill, what + " is there");
    if (!page || !skill) return;
    showResult(w, page);
    std::set<QString> seen, left;
    const int before = skill->currentIndex();
    for (int s = 0; s < skill->count(); ++s) {
        skill->setCurrentIndex(s);
        QApplication::processEvents();
        for (QTreeWidgetItemIterator it(page); *it; ++it) {
            const QString shown = (*it)->text(0) + " | " + (*it)->data(0, Qt::UserRole).toString();
            if (!seen.insert(shown).second) continue;
            if (english(shown)) left.insert(shown + "   <- " + (*it)->data(0, Qt::UserRole + 1).toString() + " | " + (*it)->data(0, Qt::UserRole + 2).toString());
        }
    }
    skill->setCurrentIndex(before);
    page->expandAll();
    save(w, shots, tree);
    if (!shots.isEmpty()) {
        page->verticalScrollBar()->setValue(page->verticalScrollBar()->maximum() / 2);
        save(w, shots, tree + "_2");
    }
    for (const QString& t : left) lines << "     in English: " + t;
    check(static_cast<int>(seen.size()) >= least && static_cast<int>(left.size()) <= most,
          QString("%1's %2 rows over %3 skills: %4 in English").arg(what).arg(seen.size()).arg(skill->count()).arg(left.size()));
}

} // namespace

void windowcheck::languageResults(MainWindow& w, const Check& check, QStringList& lines) {
    check(lang::running() == qEnvironmentVariable("TOB_LANG") && !lang::english(), "the app runs in the language asked for: " + lang::running());
    const QString shots = qEnvironmentVariable("TOB_LANGUAGE_SHOT");   // as in language()
    if (!shots.isEmpty()) useRealFonts(w);
    checkSummary(w, check, lines, shots);
    checkNotes(w, check, shots);
    checkTree(w, "sheetTree", "the Sheet", 200, 0, check, lines, shots);
    checkTree(w, "calcsTree", "Calcs", 40, 0, check, lines, shots);
}
