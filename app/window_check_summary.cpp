// The window check's summary area: the Summary tab, its pictures' hover cards and its layout.
#include "window_check.h"

#include "Editors.h"
#include "MainWindow.h"
#include "SlateEditor.h"
#include "SummaryPage.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QEnterEvent>
#include <QFrame>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QScreen>
#include <QSettings>
#include <QTabWidget>
#include <QTextEdit>

// The Summary tab's hovers: each kind of picture (by section) shows its source tab's card, a new window, while hovered.
static void checkSummaryHovers(QWidget& w, SummaryPage* page, const std::function<void(bool, const QString&)>& check,
                               QStringList& lines) {
    auto shownWindows = [&w] {
        int n = 0;
        for (QWidget* top : QApplication::topLevelWidgets()) n += top != &w && top->isVisible() ? 1 : 0;
        return n;
    };
    QStringList missing;
    for (QFrame* section : page->findChildren<QFrame*>("summarySection")) {
        auto* head = section->findChild<QLabel*>("summaryJump");
        const QString tab = head ? head->property("tab").toString() : QString();
        QWidget* target = nullptr;
        for (QWidget* c : section->findChildren<QWidget*>("summaryHover"))
            if (!target && (c->findChild<QLabel*>() || c->property("hoverPoint").isValid()) && c->toolTip().isEmpty() && tab != "Config")
                target = c;
        for (ItemTile* tile : section->findChildren<ItemTile*>("summaryGear"))
            if (!target && tile->id() > 0) target = tile;
        if (!target) continue;
        for (QWidget* top : QApplication::topLevelWidgets())
            if (top != &w && top->isVisible()) top->hide();   // the last section's card, still fading out
        const int before = shownWindows();
        if (auto* tile = qobject_cast<ItemTile*>(target)) emit tile->hovered();
        else {
            // The slate board's card needs the pointer on a slate (its "hoverPoint").
            const QVariant point = target->property("hoverPoint");
            const QPointF at = point.isValid() ? QPointF(point.toPoint()) : QPointF(target->width() / 2.0, target->height() / 2.0);
            QEnterEvent enter(at, at, target->mapToGlobal(at));
            QApplication::sendEvent(target, &enter);
        }
        QApplication::processEvents();
        const int after = shownWindows();
        // Dev: TOB_SUMMARY_SHOT=<folder> saves each card shown (the DPS lines worked out first) and the page.
        if (const QString dir = qEnvironmentVariable("TOB_SUMMARY_SHOT"); !dir.isEmpty()) {
            page->waitForDps();
            QApplication::processEvents();
            for (QWidget* top : QApplication::topLevelWidgets())
                if (top != &w && top->isVisible()) top->grab().save(QDir(dir).filePath("summary_card_" + tab + ".png"));
            if (QWidget* content = page->findChild<QWidget*>("summaryContent")) content->grab().save(QDir(dir).filePath("summary.png"));
            page->grab().save(QDir(dir).filePath("summary_page.png"));   // with the bar above it
        }
        QEvent leave(QEvent::Leave);
        if (auto* tile = qobject_cast<ItemTile*>(target)) emit tile->left();
        else QApplication::sendEvent(target, &leave);
        QApplication::processEvents();
        lines << QString("     Summary hover (%1): %2 card window(s) shown").arg(tab).arg(after - before);
        if (after <= before) missing << tab;
    }
    page->waitForDps();
    check(missing.isEmpty(), "hovering the Summary's pictures shows their tabs' cards" +
                                 (missing.isEmpty() ? QString() : " (none for " + missing.join(", ") + ")"));
}

// An item card stays wholly on the screen, also beside a tile low on it (owner, 2026-12-24: a slate's card ran off the
// bottom). Every slate's and worn item's card, in both views, with the DPS lines' place.
static void checkCardsOnScreen(QWidget& w, SummaryPage* page, const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    auto* popup = page->findChild<ItemCardPopup*>("summaryItemCard");
    auto* slates = w.findChild<SlateEditor*>();
    auto* gear = w.findChild<GearEditor*>();
    if (!popup || !slates || !gear) return check(false, "the Summary has its item card");
    const QRect area = w.screen()->availableGeometry();
    const QRect low(area.center().x(), area.bottom() - 40, 34, 34);
    std::vector<ItemCard> cards;
    for (int r = 0; r < 6; ++r)
        for (int c = 0; c < 6; ++c)
            if (const int i = slates->slateAtCell(c, r); i >= 0) cards.push_back(slates->slateCard(i, {c, r}));
    for (const QString& slot : GearEditor::wornSlots())
        if (const long long id = gear->wornId(slot)) cards.push_back(gear->cardFor(id));
    // Short and long cards in turn: the pointer slides from slate to slate with the card up, or finds it hidden.
    ItemCard tall = cards.empty() ? ItemCard{} : cards.front();
    tall.name = "A long card";
    for (int i = 0; i < 6; ++i) tall.rows.push_back({.text = "+15% additional damage taken by enemies in proximity, a line long enough to wrap"});
    std::vector<ItemCard> turns;
    for (const ItemCard& card : cards) {
        turns.push_back(card);
        turns.push_back(tall);
    }
    QStringList off;
    const bool details = popup->details();
    for (const bool hidden : {true, false})
        for (const bool detailed : {false, true})
            for (const ItemCard& card : turns) {
                popup->setDetails(detailed);
                if (hidden) popup->hide();
                popup->showCard(card, low);
                const int first = popup->height();
                QApplication::processEvents();
                const int needs = popup->layout()->totalHeightForWidth(popup->width());
                if (!area.contains(popup->frameGeometry()) || popup->height() != first || popup->height() < needs)
                    off << QString("%1 (%2): %3 px high, then %4, needs %5, bottom %6 of %7").arg(card.name, hidden ? "hidden before" : "up before")
                               .arg(first).arg(popup->height()).arg(needs).arg(popup->geometry().bottom()).arg(area.bottom());
            }
    popup->setDetails(details);
    popup->hide();
    for (const QString& o : off) lines << "     off the screen: " + o;
    check(!cards.empty() && off.isEmpty(), QString("the item cards stay on the screen beside a tile low on it (%1 of %2 did not)").arg(off.size()).arg(4 * turns.size()));
}

// The Summary's layout (owner, 2026-12-06): a click on a section's title bar folds it to that bar and back, a hidden
// section is left out until shown again, and both are kept in the app's settings, not the build.
static void checkSummaryLayout(QWidget& w, QAction* undo, const std::function<void(bool, const QString&)>& check) {
    auto* page = w.findChild<SummaryPage*>("summaryPage");
    if (!page) return;
    auto box = [page](const QString& tab) -> QFrame* {
        for (QFrame* f : page->findChildren<QFrame*>())
            if ((f->objectName() == "summarySection" || f->objectName() == "summaryConfig") && f->property("tab") == tab) return f;
        return nullptr;
    };
    auto bodyShown = [&box, page](const QString& tab) {
        QFrame* f = box(tab);
        QWidget* body = f ? f->findChild<QWidget*>("summaryBody") : nullptr;
        return body && body->isVisibleTo(page);
    };
    const bool undoBefore = undo->isEnabled();
    QFrame* skills = box("Skills");
    QWidget* head = skills ? skills->findChild<QWidget*>("summaryHeader") : nullptr;
    bool folded = false, unfolded = false;
    if (head) {
        auto click = [&head] {   // the title bar of the page as drawn now (each click draws it anew)
            for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                const QPointF at(4, head->height() / 2.0);
                QMouseEvent e(type, at, head->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(head, &e);
            }
            QApplication::processEvents();
        };
        click();
        folded = page->sectionCollapsed("Skills") && box("Skills") && !bodyShown("Skills") &&
                 QSettings().value("summaryCollapsed").toStringList().contains("Skills");
        head = box("Skills") ? box("Skills")->findChild<QWidget*>("summaryHeader") : nullptr;
        if (head) click();
        unfolded = !page->sectionCollapsed("Skills") && bodyShown("Skills");
    }
    check(folded && unfolded, "a click on a Summary section's title bar folds it to the bar, and again unfolds it (kept in the settings)");
    // The x box at the title bar's right hides it.
    if (QWidget* close = box("Pactspirits") ? box("Pactspirits")->findChild<QWidget*>("summaryClose") : nullptr) {
        for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            const QPointF at(close->width() / 2.0, close->height() / 2.0);
            QMouseEvent e(type, at, close->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(close, &e);
        }
        QApplication::processEvents();
    }
    auto showBox = [page](const QString& tab) -> QCheckBox* {
        for (QCheckBox* b : page->findChildren<QCheckBox*>("summaryShow"))
            if (b->property("tab") == tab) return b;
        return nullptr;
    };
    const QStringList hiddenNow = QSettings().value("summaryHidden").toStringList();
    const bool gone = !box("Pactspirits") && hiddenNow.contains("Pactspirits") && hiddenNow.contains("Config") && showBox("Pactspirits") &&
                      !showBox("Pactspirits")->isChecked();
    // The bar's box shows it again, and unticked hides it.
    if (QCheckBox* b = showBox("Pactspirits")) b->setChecked(true);
    const bool back = box("Pactspirits") != nullptr;
    if (QCheckBox* b = showBox("Hero")) b->setChecked(false);
    check(back && !box("Hero") && page->sectionHidden("Hero"), "the Summary's bar of boxes shows and hides its sections");
    page->showAllSections();
    check(box("Config") != nullptr, "the Summary's hidden-at-first Config shows again with the hidden sections");
    check(gone && box("Pactspirits") && bodyShown("Pactspirits") && undo->isEnabled() == undoBefore,
          "a Summary section's x box hides it, left out until shown again, and neither changes the build");
}

// The Summary tab (owner, 2026-12-06): the first editing tab, left of Hero, the one a build opens on; it shows every tab
// in short and edits nothing (no boxes or buttons; clicking, double-clicking and right-clicking its pictures leave the
// build as it was); its pictures show their tabs' cards; a section's title opens its tab.
static void checkSummary(QWidget& w, QAction* undo, const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    auto* tabs = w.findChild<QTabWidget*>("editTabs");
    auto* page = w.findChild<SummaryPage*>("summaryPage");
    check(tabs && page && tabs->widget(0) == page && tabs->tabText(0) == "Summary" && tabs->tabText(1) == "Hero",
          "Summary is the first editing tab, left of Hero");
    if (!tabs || !page) return;
    check(tabs->currentWidget() == page, "the window opens a build on its Summary tab");
    tabs->setCurrentWidget(page);
    page->refreshNow();
    QApplication::processEvents();
    QStringList sections;
    for (QLabel* head : page->findChildren<QLabel*>("summaryJump")) sections << head->property("tab").toString();
    const auto hovers = page->findChildren<QWidget*>("summaryHover");
    const auto tiles = page->findChildren<ItemTile*>("summaryGear");
    int worn = 0;
    for (ItemTile* t : tiles) worn += t->id() > 0 ? 1 : 0;
    lines << QString("     Summary: %1; %2 pictures, %3 of 10 gear slots worn").arg(sections.join(", ")).arg(hovers.size()).arg(worn);
    QStringList sorted = sections;   // their order follows the columns the page's width takes
    sorted.sort();
    check(sorted == QStringList({"Follower", "Gear", "Hero", "Pactspirits", "Skills", "Slates", "Talents"}) && page->sectionHidden("Config") &&
              hovers.size() > 20 && tiles.size() == 10 && worn == 9,
          "the Summary shows every tab in short, Config hidden at first (Mia_Sage_2: her 9 worn items among them)");
    int editors = 0;
    const QWidget* layoutBar = page->findChild<QWidget*>("summaryBar");   // its boxes show and hide sections, not the build
    for (QWidget* c : page->findChildren<QWidget*>())
        if (!layoutBar || !layoutBar->isAncestorOf(c))
        editors += qobject_cast<QAbstractButton*>(c) || qobject_cast<QLineEdit*>(c) || qobject_cast<QTextEdit*>(c) ||
                           qobject_cast<QPlainTextEdit*>(c) || qobject_cast<QComboBox*>(c) || qobject_cast<QAbstractSpinBox*>(c)
                       ? 1 : 0;
    const bool undoBefore = undo->isEnabled();
    const QString title = w.windowTitle();
    std::vector<QWidget*> targets(hovers.begin(), hovers.end());
    targets.insert(targets.end(), tiles.begin(), tiles.end());
    for (QWidget* target : targets)
        for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonDblClick})
            for (Qt::MouseButton button : {Qt::LeftButton, Qt::RightButton}) {
                const QPointF at(target->width() / 2.0, target->height() / 2.0);
                QMouseEvent e(type, at, target->mapToGlobal(at), button, button, Qt::NoModifier);
                QApplication::sendEvent(target, &e);
            }
    QApplication::processEvents();
    for (QWidget* top : QApplication::topLevelWidgets())
        if (qobject_cast<QMenu*>(top) && top->isVisible()) top->hide();
    check(editors == 0 && tiles.size() == 10 && !tiles[0]->acceptDrops() && undo->isEnabled() == undoBefore &&
              w.windowTitle() == title && tabs->currentWidget() == page,
          "nothing on the Summary edits the build: no boxes or buttons, and clicking its pictures changes nothing");
    checkSummaryHovers(w, page, check, lines);
    checkCardsOnScreen(w, page, check, lines);
    checkSummaryLayout(w, undo, check);
    QLabel* gear = nullptr;
    for (QLabel* head : page->findChildren<QLabel*>("summaryJump"))
        if (head->property("tab") == "Gear") gear = head;
    if (gear) emit gear->linkActivated("Gear");
    check(gear && tabs->tabText(tabs->currentIndex()) == "Gear", "a Summary section's title opens its tab");
    tabs->setCurrentWidget(page);
}

void windowcheck::summary(Run& run) { checkSummary(run.w, run.undo, run.check, run.lines); }
