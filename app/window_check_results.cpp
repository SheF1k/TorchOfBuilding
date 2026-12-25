// The window check's results area: the numbers Calcs shows, the Sheet's search box and Main's list of affixes left out.
#include "window_check.h"

#include "MainWindow.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>

#include <algorithm>
#include <functional>
#include <utility>

// Opens a results tab; the Sheet and Calcs are filled as they are opened.
static void openResults(MainWindow& w, const QString& title) {
    if (auto* tabs = w.findChild<QTabWidget*>("resultTabs"))
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->tabText(i) == title) tabs->setCurrentIndex(i);
}

// A results tab that was hidden during an edit shows the build as it is once opened, and Main follows an edit made while
// another tab is open.
static void checkHiddenTabs(windowcheck::Run& run) {
    MainWindow& w = run.w;
    auto settle = [&w] {
        while (w.recalculationWaits()) QApplication::processEvents(QEventLoop::AllEvents, 20);
    };
    auto tree = [&w](const QString& hint) {
        QLineEdit* search = windowcheck::searchBox(w, hint);
        return search ? search->parentWidget()->findChild<QTreeWidget*>() : nullptr;
    };
    QTreeWidget *sheet = tree("Search stats"), *calcs = tree("Search the calculation");
    if (!sheet || !calcs) return run.check(false, "the Sheet and Calcs exist");
    auto text = [](QTreeWidget* t) {
        QStringList out;
        for (QTreeWidgetItemIterator it(t); *it; ++it) out << (*it)->toolTip(0);
        return out.join('\n');
    };
    auto main = [&w] {
        QStringList out;
        for (const QFrame* row : w.findChildren<QFrame*>("statRow"))
            if (row->isVisibleTo(&w))
                for (const QLabel* l : row->findChildren<QLabel*>()) out << l->text();
        return out;
    };
    openResults(w, "Sheet");
    openResults(w, "Calcs");
    openResults(w, "Main");
    const QString sheetBefore = text(sheet), calcsBefore = text(calcs);
    const QStringList mainBefore = main();
    run.box->setPlainText(QString(windowcheck::kEdit) + "\n+300% additional Spell Damage");
    settle();
    const bool waits = text(sheet) == sheetBefore && text(calcs) == calcsBefore;
    const QStringList mainEdited = main();
    openResults(w, "Sheet");
    const QString sheetEdited = text(sheet);
    openResults(w, "Calcs");
    run.check(waits && sheetEdited != sheetBefore && text(calcs) != calcsBefore && mainEdited != mainBefore,
              "an edit is on Main at once, and on the Sheet and Calcs when they are opened");
    run.box->setPlainText(windowcheck::kEdit);   // with Calcs open
    settle();
    const bool calcsBack = text(calcs) == calcsBefore;
    openResults(w, "Sheet");
    const bool sheetBack = text(sheet) == sheetBefore;
    openResults(w, "Main");
    run.check(calcsBack && sheetBack && main() == mainBefore, "taking the edit back restores each of them, the open one too");
}

static void checkCalcsNumbers(MainWindow& w, const std::function<void(bool, const QString&)>& check) {
    // Calcs shows big numbers as the DPS panel does ("DPS 3.868T"), not as "3.868e+12" (alpha feedback).
    static const QRegularExpression kExponent(R"(\d(?:\.\d+)?e\+?\d)");
    static const QRegularExpression kShortDps(R"(^DPS \d+\.\d+T$)");
    openResults(w, "Calcs");
    bool exponent = false, shortDps = false;
    for (QTreeWidget* tree : w.findChildren<QTreeWidget*>())
        for (QTreeWidgetItemIterator it(tree); *it; ++it)
            for (int c = 0; c < (*it)->columnCount(); ++c) {
                exponent = exponent || kExponent.match((*it)->text(c)).hasMatch();
                shortDps = shortDps || kShortDps.match((*it)->text(c)).hasMatch();
            }
    check(!exponent && shortDps, "Calcs shows big numbers as 3.868T, not 3.868e+12");
}

static void checkSearches(MainWindow& w, const std::function<void(bool, const QString&)>& check) {
    // Search: the Sheet keeps matching rows and the rows above them.
    openResults(w, "Sheet");
    QLineEdit* sheetSearch = windowcheck::searchBox(w, "Search stats");
    QTreeWidget* sheet = sheetSearch ? sheetSearch->parentWidget()->findChild<QTreeWidget*>() : nullptr;
    check(sheet != nullptr, "the Sheet has a search box");
    if (sheet) {
        auto visibleLeaves = [sheet] {
            int shown = 0, hidden = 0;
            std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* item) {
                (item->isHidden() ? hidden : shown) += item->childCount() == 0 ? 1 : 0;
                for (int i = 0; i < item->childCount(); ++i) walk(item->child(i));
            };
            for (int g = 0; g < sheet->topLevelItemCount(); ++g) walk(sheet->topLevelItem(g));
            return std::pair{shown, hidden};
        };
        const auto [allShown, allHidden] = visibleLeaves();
        sheetSearch->setText("cast speed");
        const auto [shown, hidden] = visibleLeaves();
        bool matchOpen = false;
        for (QTreeWidgetItem* item : sheet->findItems("Cast Speed", Qt::MatchContains | Qt::MatchRecursive))
            if (!item->isHidden()) matchOpen = matchOpen || (item->parent() && item->parent()->isExpanded());
        check(allHidden == 0 && shown > 0 && hidden > 0 && matchOpen,
              QString("Sheet search keeps %1 of %2 rows, opened to the match").arg(shown).arg(allShown));
        sheetSearch->clear();
        check(visibleLeaves().second == 0, "clearing the Sheet search shows every row again");
    }
    openResults(w, "Main");
}

// Main's note of affixes left out: there only when some are, and its link lists them with their source and reason.
static void checkUnsupported(windowcheck::Run& run) {
    MainWindow& w = run.w;
    auto settle = [&w] {
        windowcheck::wait(50);
        while (w.recalculationWaits()) QApplication::processEvents(QEventLoop::AllEvents, 20);
    };
    auto note = [&w]() -> QLabel* {
        for (QLabel* l : w.findChildren<QLabel*>())
            if (l->isVisibleTo(&w) && l->text().contains("href='unsupported'")) return l;
        return nullptr;
    };
    openResults(w, "Main");
    run.check(!note(), "no note of affixes left out while every affix is read");
    const QString before = run.box->toPlainText(), line = "+5% Unreadable Line";
    run.box->setPlainText(before + "\n" + line);
    settle();
    QLabel* label = note();
    run.check(label && label->text().contains("1 affix is"), "an affix that is not read gives Main its note");
    if (label) {
        emit label->linkActivated("unsupported");
        auto* dialog = w.findChild<QDialog*>("unsupportedAffixes");
        auto* table = dialog ? dialog->findChild<QTableWidget*>() : nullptr;
        run.check(table && table->rowCount() == 1 && table->item(0, 0)->text() == line && !table->item(0, 1)->text().isEmpty() &&
                      !table->item(0, 2)->text().isEmpty(),
                  "its link lists the affix with its source and reason");
        if (const QString dir = qEnvironmentVariable("TOB_RESULTS_SHOTS"); dialog && !dir.isEmpty()) {
            w.grab().save(QDir(dir).filePath("note.png"));
            dialog->grab().save(QDir(dir).filePath("unsupported.png"));
        }
        if (dialog) dialog->close();
    }
    run.box->setPlainText(before);
    settle();
    run.check(!note(), "the note goes once the affix does");
}

// The Max hit (crit) button: off at the start, and it turns the Max hit column to crits and back.
static void checkMaxHitButton(MainWindow& w, const std::function<void(bool, const QString&)>& check) {
    auto* button = w.findChild<QPushButton*>("maxHitCrit");
    check(button && !button->isChecked(), "Max hit shows a normal hit by default");
    if (!button) return;
    auto grid = [&w] {   // every text on show
        QStringList texts;
        for (QLabel* l : w.findChildren<QLabel*>())
            if (l->isVisibleTo(&w)) texts << l->text();
        return texts;
    };
    const QStringList normal = grid();
    button->click();
    const QStringList crit = grid();
    const QString one = ">Max hit<", other = ">Max hit (crit)<";   // the column's header
    check(normal.join('\n').contains(one) && !crit.join('\n').contains(one) && crit.join('\n').contains(other),
          "the button turns Max hit to hits that crit");
    button->click();
    check(grid() == normal, "and back to normal hits");
    // Her Module's Minions are immune to damage (Modularization: Sever).
    const QString all = normal.join('\n');
    check(all.contains("Your Minions: the biggest hit each survives") && all.contains("Ratlin Stormer Captain<") && all.contains(">Immune<"),
          "your Minions' Life and max hits show under yours");
    check(all.contains("They take 4.3 % of each hit on you, and live through that part"), "and that they live through what they take for you");
}

// The hero trait's figures: the same rows on Main and in the Sheet (the check's build is a Sage: her Elixirs' uptimes).
static void checkTraitStats(MainWindow& w, const std::function<void(bool, const QString&)>& check) {
    openResults(w, "Sheet");
    QLineEdit* search = windowcheck::searchBox(w, "Search stats");
    QTreeWidget* sheet = search ? search->parentWidget()->findChild<QTreeWidget*>() : nullptr;
    QStringList sheetRows;
    if (sheet)
        for (int g = 0; g < sheet->topLevelItemCount(); ++g)
            if (QTreeWidgetItem* group = sheet->topLevelItem(g); group->text(0).startsWith("Hero Trait Effects"))
                for (int i = 0; i < group->childCount(); ++i) sheetRows << group->child(i)->text(0);
    openResults(w, "Main");
    QStringList names;
    bool heading = false;
    for (const QLabel* l : w.findChildren<QLabel*>()) heading = heading || (l->isVisibleTo(&w) && l->text().contains("Hero Trait Effects"));
    for (const QFrame* row : w.findChildren<QFrame*>("statRow"))
        if (row->isVisibleTo(&w))
            for (const QLabel* l : row->findChildren<QLabel*>()) names << QString(l->text()).remove(QRegularExpression("<[^>]*>"));
    bool all = !sheetRows.isEmpty();
    for (const QString& r : sheetRows)
        all = all && std::any_of(names.begin(), names.end(), [&](const QString& n) { return !n.isEmpty() && r.startsWith(n); });
    check(heading && all, QString("the hero trait's %1 figures are on Main and in the Sheet").arg(sheetRows.size()));
}

// Main gives the DPS and the Defences half its height each: more Full DPS skills make the DPS list scroll, and take
// nothing from the Defences (owner, 2026-12-24: five skills left them two rows).
static void checkMainHalves(MainWindow& w, const std::function<void(bool, const QString&)>& check) {
    openResults(w, "Main");
    auto* list = w.findChild<QScrollArea*>("dpsList");
    auto* button = w.findChild<QPushButton*>("maxHitCrit");
    auto* parts = list ? list->widget()->findChild<QFrame*>("statRows") : nullptr;   // the first in the list
    if (!list || !button || !parts) return check(false, "Main has its DPS list and Defences");
    QWidget* defences = button->parentWidget();
    const int before = defences->height();
    const bool shown = !parts->isHidden();
    std::vector<QFrame*> extra;
    for (int i = 0; i < 12; ++i) {   // as twelve more skills would be
        extra.push_back(new QFrame);
        extra.back()->setFixedHeight(28);
        parts->layout()->addWidget(extra.back());
    }
    parts->show();
    windowcheck::wait(50);
    const int after = defences->height();
    if (const QString dir = qEnvironmentVariable("TOB_RESULTS_SHOTS"); !dir.isEmpty()) w.grab().save(QDir(dir).filePath("main.png"));
    const int half = defences->parentWidget()->height() / 2;
    check(before == after && after >= half - 20 && list->verticalScrollBar()->maximum() > 0,
          QString("twelve more Full DPS skills leave the Defences their half (%1 px, then %2, of %3)").arg(before).arg(after).arg(2 * half));
    for (QFrame* f : extra) delete f;
    parts->setVisible(shown);
    windowcheck::wait(50);
}

void windowcheck::results(Run& run) {
    checkMainHalves(run.w, run.check);
    checkTraitStats(run.w, run.check);
    checkMaxHitButton(run.w, run.check);
    checkCalcsNumbers(run.w, run.check);
    checkSearches(run.w, run.check);
    checkUnsupported(run);
    checkHiddenTabs(run);
}
