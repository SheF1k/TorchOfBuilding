// The window check's wording area: every text the window holds (labels, buttons, tabs, boxes, lists, trees, menus, hints,
// tooltips) starts with a capital letter (Wording.h has the rule; owner, 2026-12-24).
#include "window_check.h"

#include "MainWindow.h"
#include "Wording.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSet>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextDocumentFragment>
#include <QTreeWidget>

namespace {

struct Walk {
    QSet<QString> seen;
    QStringList bad, cut;
    int count = 0;

    void add(const char* kind, const QWidget* at, const QString& text) {
        QString plain = Qt::mightBeRichText(text) ? QTextDocumentFragment::fromHtml(text).toPlainText() : text;
        plain = plain.trimmed();
        if (plain.isEmpty()) return;
        ++count;
        if (wording::capital(plain) == plain) return;
        if (qstrcmp(kind, "title") == 0 && plain.contains(".json")) return;   // a build's file name, as it was saved
        QString where;
        for (const QWidget* w = at; w && where.isEmpty(); w = w->parentWidget())
            if (!w->objectName().isEmpty() && !w->objectName().startsWith("qt_")) where = w->objectName();
        const QString line = QString("%1 in %2: \"%3\"").arg(kind, where, plain.left(110).replace('\n', ' '));
        if (seen.contains(line)) return;
        seen.insert(line);
        bad << line;
    }

    void items(const QAbstractItemModel* m, const QModelIndex& parent, const QWidget* at) {
        for (int r = 0; r < m->rowCount(parent); ++r)
            for (int c = 0; c < m->columnCount(parent); ++c) {
                const QModelIndex i = m->index(r, c, parent);
                add("item", at, i.data(Qt::DisplayRole).toString());
                // A Sheet source is nested on its ": ", never on one inside its brackets.
                if (const QString t = i.data().toString(); qobject_cast<const QTreeWidget*>(at) && t.count('(') != t.count(')')) cut << t;
                add("item tip", at, i.data(Qt::ToolTipRole).toString());
                if (c == 0) items(m, i, at);
            }
    }

    void widget(const QWidget* w) {
        add("tooltip", w, w->toolTip());
        if (auto* l = qobject_cast<const QLabel*>(w)) add("label", w, l->text());
        if (auto* b = qobject_cast<const QAbstractButton*>(w)) add("button", w, b->text());
        if (auto* g = qobject_cast<const QGroupBox*>(w)) add("group", w, g->title());
        if (auto* e = qobject_cast<const QLineEdit*>(w)) add("hint", w, e->placeholderText());
        if (auto* e = qobject_cast<const QPlainTextEdit*>(w)) add("hint", w, e->placeholderText());
        if (auto* t = qobject_cast<const QTabBar*>(w))
            for (int i = 0; i < t->count(); ++i) add("tab", w, t->tabText(i)), add("tab tip", w, t->tabToolTip(i));
        if (auto* c = qobject_cast<const QComboBox*>(w))
            for (int i = 0; i < c->count(); ++i) add("choice", w, c->itemText(i)), add("choice tip", w, c->itemData(i, Qt::ToolTipRole).toString());
        if (auto* v = qobject_cast<const QAbstractItemView*>(w); v && v->model()) {
            items(v->model(), {}, w);
            for (int i = 0; i < v->model()->columnCount(); ++i) add("header", w, v->model()->headerData(i, Qt::Horizontal).toString());
        }
        if (w->isWindow()) add("title", w, w->windowTitle());
        for (const QAction* a : w->actions()) add("action", w, a->text());
    }
};

}  // namespace

void windowcheck::wording(Run& run) {
    MainWindow& w = run.w;
    Walk walk;
    auto walkAll = [&] {
        while (w.recalculationWaits()) QApplication::processEvents(QEventLoop::AllEvents, 20);
        QApplication::processEvents();
        for (const QWidget* c : QApplication::allWidgets()) walk.widget(c);
    };
    setting(w, "settingRestart");   // makes the Settings window
    auto* all = w.findChild<QAbstractButton*>("showAll");   // the Config rows most builds do not need
    if (all && !all->isChecked()) all->click();
    for (QTabWidget* tabs : w.findChildren<QTabWidget*>()) {   // some are filled as they are opened
        const int open = tabs->currentIndex();
        for (int i = 0; i < tabs->count(); ++i) {
            tabs->setCurrentIndex(i);
            walkAll();
        }
        tabs->setCurrentIndex(open);
    }
    if (all && all->isChecked()) all->click();
    for (const QString& line : walk.bad) run.lines << "     lowercase: " + line;
    walk.cut.removeDuplicates();
    run.check(walk.cut.isEmpty(), "no Sheet or Calcs row is cut inside its brackets" + (walk.cut.isEmpty() ? QString() : ": " + walk.cut.first()));
    run.check(walk.count > 1000 && walk.bad.isEmpty(),
              QString("every text starts with a capital letter (%1 texts, %2 do not)").arg(walk.count).arg(walk.bad.size()));
}
