// The window check's keywords area: a hover card held with Ctrl on the Gear and Talents tabs, and its keywords' cards
// (Keywords.h). Dev: TOB_KEYWORD_SHOT=<folder> saves the window with the cards as they lie on it.
#include "window_check.h"

#include "Editors.h"
#include "GearView.h"
#include "Keywords.h"
#include "MainWindow.h"
#include "Preferences.h"
#include "TalentEditor.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTabWidget>

#include <algorithm>

namespace windowcheck {

namespace {

void ctrl(QWidget& w, bool down) {
    QKeyEvent e(down ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_Control, down ? Qt::ControlModifier : Qt::NoModifier);
    QApplication::sendEvent(&w, &e);
}

void enter(QWidget* w) {
    const QPoint at = w->rect().center();
    QCursor::setPos(w->mapToGlobal(at));
    wait(20);   // its own mouse move comes now, not under the held card
    QEnterEvent e(at, w->mapTo(w->window(), at), w->mapToGlobal(at));
    QApplication::sendEvent(w, &e);
}

void leave(QWidget* w) {
    QEvent e(QEvent::Leave);
    QApplication::sendEvent(w, &e);
}

// Points at the card's first keyword of this title (any when empty); its title, or empty when there is none.
QString pointAt(const QWidget* card, const QString& title = {}) {
    for (QLabel* l : card->findChildren<QLabel*>()) {
        auto* k = dynamic_cast<keywords::Label*>(l);
        if (!k) continue;
        for (const keywords::Hit& h : keywords::find(k->text())) {
            if ((!title.isEmpty() && h.word->title != title) || k->keywordRect(h.word->title).isNull()) continue;
            const QPoint at = k->keywordRect(h.word->title).center();
            QMouseEvent e(QEvent::MouseMove, at, k->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::ControlModifier);
            QApplication::sendEvent(k, &e);
            return h.word->title;
        }
    }
    return {};
}

QWidget* shownCard(const QString& name) {
    for (QWidget* w : QApplication::topLevelWidgets())
        if (w->isVisible() && w->objectName() == name) return w;
    return nullptr;
}

void shoot(const QWidget& w, const QString& name) {
    const QString dir = qEnvironmentVariable("TOB_KEYWORD_SHOT");
    if (dir.isEmpty()) return;
    QPixmap page = const_cast<QWidget&>(w).grab();
    QPainter p(&page);
    for (QWidget* top : QApplication::topLevelWidgets())
        if (top != &w && top->isVisible()) p.drawPixmap(top->pos() - w.pos(), top->grab());
    p.end();
    page.save(QDir(dir).filePath(name + ".png"));
}

void openTab(QWidget* page) {
    for (QWidget* w = page; w; w = w->parentWidget())
        if (auto* tabs = qobject_cast<QTabWidget*>(w->parentWidget() ? w->parentWidget()->parentWidget() : nullptr); tabs && tabs->indexOf(w) >= 0)
            tabs->setCurrentWidget(w);
    wait(150);
}

// A core talent's card on its page: held, its keywords open, its DPS lines may come, and all of it goes with Ctrl.
void checkCoreTalent(Run& run) {
    auto* talents = run.w.findChild<TalentEditor*>();
    if (!talents) return run.check(false, "the Talents tab exists");
    openTab(talents);
    int cores = 0, linked = 0;
    for (int i = 0; i < 8; ++i) {   // two on each of the four pages
        talents->showPage(i / 2);
        auto* b = talents->findChild<QAbstractButton*>(QString("core%1_%2").arg(i / 2).arg(i % 2));
        if (!b || !b->isVisible() || b->toolTip().startsWith("<b>Core talent</b>")) continue;
        ++cores;
        enter(b);
        QWidget* card = shownCard("talentCard");
        if (!card) continue;
        const QPoint at = card->pos();
        ctrl(run.w, true);
        leave(b);
        const QString word = pointAt(card);
        if (word.isEmpty()) {   // a core talent without a keyword: the card goes as ever
            ctrl(run.w, false);
            leave(b);
            continue;
        }
        talents->waitForDps();
        wait(30);
        const bool stays = card->isVisible() && card->pos() == at && keywords::openCards().size() == 1;
        ++linked;
        shoot(run.w, "talent_core_" + word);
        ctrl(run.w, false);
        if (!stays || card->isVisible() || !keywords::openCards().empty()) return run.check(false, "a held core talent card stays, then goes: " + b->toolTip());
    }
    talents->showPage(0);
    run.check(cores > 0 && linked > 0, QString("Ctrl holds a core talent's card and its keywords open theirs (%1 of %2 name one)").arg(linked).arg(cores));
}

// The note that says how to reach a card's keywords: once the pointer rests, until it was done.
void checkHint(Run& run) {
    auto* talents = run.w.findChild<TalentEditor*>();
    auto* bunch = talents ? talents->findChild<QAbstractButton*>("core1_0") : nullptr;
    if (!bunch) return run.check(false, "Mia's second page has its core talent");
    openTab(talents);
    talents->showPage(1);
    prefs::setKeywordHint(true);
    enter(bunch);
    const bool early = shownCard("keywordHint");
    wait(800);
    const bool shown = shownCard("keywordHint");
    shoot(run.w, "hint");
    ctrl(run.w, true);
    const bool goes = !shownCard("keywordHint");
    leave(bunch);
    pointAt(shownCard("talentCard"));
    ctrl(run.w, false);
    enter(bunch);
    wait(800);
    run.check(!early && shown && goes && !shownCard("keywordHint") && !prefs::keywordHint(),
              "a resting pointer brings the note about Ctrl, until a keyword was opened with it");
    leave(bunch);
    talents->showPage(0);
}

void checkGear(Run& run) {
    auto* gear = run.w.findChild<GearEditor*>();
    if (!gear) return run.check(false, "the Gear tab exists");
    openTab(gear);
    struct Want {
        const char* rarity;
        const char* word;
        const char* nested;
        const char* shot;
    };
    // Mia's belt with the core talent Bunch and her Vorax chest.
    for (const Want& want : {Want{"", "Bunch", "Focus Blessing", "belt"}, Want{"vorax", "", "", "vorax"}}) {
        bool found = false;
        for (ItemTile* tile : gear->findChildren<ItemTile*>()) {
            if (found || !tile->isVisible() || tile->id() <= 0) continue;
            const ItemCard item = gear->cardFor(tile->id());
            const bool wanted = *want.rarity ? item.rarity == want.rarity && item.name.contains("Chest")
                                             : std::any_of(item.rows.begin(), item.rows.end(), [&](const auto& r) { return r.ritual && r.text == want.word; });
            if (!wanted) continue;
            found = true;
            emit tile->hovered();
            QWidget* card = nullptr;
            for (QWidget* w : QApplication::topLevelWidgets())
                if (auto* popup = dynamic_cast<ItemCardPopup*>(w); popup && popup->isVisible()) card = popup;
            ctrl(run.w, true);
            QString word;
            if (card && *want.word) {   // the ritual's name is one keyword, not found in its text
                for (QLabel* l : card->findChildren<QLabel*>())
                    if (auto* k = dynamic_cast<keywords::Label*>(l); k && k->text() == want.word) {
                        const QPoint at = k->keywordRect(want.word).center();
                        QMouseEvent e(QEvent::MouseMove, at, k->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::ControlModifier);
                        QApplication::sendEvent(k, &e);
                        word = want.word;
                    }
            } else if (card) word = pointAt(card);
            const auto open = keywords::openCards();
            const QString nested = open.empty() ? QString() : pointAt(open.front(), want.nested);
            run.check(card && !word.isEmpty() && !open.empty() && (!*want.nested || (nested == want.nested && keywords::openCards().size() == 2)),
                      QString("the %1's card opens \"%2\" and, in it, \"%3\"").arg(want.shot, word, nested));
            shoot(run.w, want.shot);
            ctrl(run.w, false);
            emit tile->left();
        }
        run.check(found, QString("Mia's %1 is on the Gear tab").arg(want.shot));
    }
}

}  // namespace

void keywordCards(Run& run) {
    checkHint(run);
    checkCoreTalent(run);
    checkGear(run);
    run.check(!shownCard("talentCard") && keywords::openCards().empty(), "no hover card is left open");
}

}  // namespace windowcheck
