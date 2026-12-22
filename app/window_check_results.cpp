// The window check's results area: the numbers Calcs shows, and the search boxes of the Sheet and the Affixes tab.
#include "window_check.h"

#include "MainWindow.h"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTreeWidget>

#include <functional>
#include <utility>

static void checkCalcsNumbers(MainWindow& w, const std::function<void(bool, const QString&)>& check) {
    // Calcs shows big numbers as the DPS panel does ("DPS 3.868T"), not as "3.868e+12" (alpha feedback).
    static const QRegularExpression kExponent(R"(\d(?:\.\d+)?e\+?\d)");
    static const QRegularExpression kShortDps(R"(^DPS \d+\.\d+T$)");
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
}
