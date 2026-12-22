// The window check's results area: the numbers Calcs shows, and the search boxes of the Sheet and the Affixes tab.
#include "window_check.h"

#include "MainWindow.h"

#include <QApplication>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>

#include <functional>
#include <utility>

// Opens a results tab; the Sheet, Calcs and Affixes are filled as they are opened.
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
    openResults(w, "Affixes");
    QLineEdit* lineSearch = windowcheck::searchBox(w, "Search affixes");
    QTableWidget* table = lineSearch ? lineSearch->parentWidget()->findChild<QTableWidget*>() : nullptr;
    if (lineSearch && table) {
        for (QComboBox* c : lineSearch->parentWidget()->findChildren<QComboBox*>()) c->setCurrentText("All");
        const int all = table->rowCount();
        lineSearch->setText("Spell Damage");
        bool every = table->rowCount() > 0;
        for (int r = 0; r < table->rowCount(); ++r)
            every = every && (table->item(r, 1)->text().contains("Spell Damage", Qt::CaseInsensitive) ||
                              table->item(r, 2)->text().contains("Spell Damage", Qt::CaseInsensitive) ||
                              table->item(r, 3)->text().contains("Spell Damage", Qt::CaseInsensitive));
        check(every && table->rowCount() < all,
              QString("Affixes search keeps %1 of %2 affixes, all matching").arg(table->rowCount()).arg(all));
    } else {
        check(false, "the Affixes tab has a search box");
    }
    openResults(w, "Main");
}

// The Crit max hit button: off at the start, and it turns the Max hit column to crits and back.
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
}

void windowcheck::results(Run& run) {
    checkMaxHitButton(run.w, run.check);
    checkCalcsNumbers(run.w, run.check);
    checkSearches(run.w, run.check);
    checkHiddenTabs(run);
}
