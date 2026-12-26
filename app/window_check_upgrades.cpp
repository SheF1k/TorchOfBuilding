// The window check's upgrades area: the Upgrades tab finds sets, applies one as one Undo step, and marks what is out of date.
// Dev: TOB_UPGRADES_SHOT=<png> saves the tab with its sets.
#include "window_check.h"

#include "BuildLinks.h"
#include "MainWindow.h"
#include "SkillCard.h"
#include "UpgradeCard.h"
#include "UpgradesPage.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QToolButton>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace {

// A stand-in for TLI Companion's price list; nothing reaches tlicompanion.com.
class PriceServer : public QTcpServer {
public:
    int asked = 0;
    PriceServer() {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = nextPendingConnection())
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    if (!socket->readAll().startsWith("GET /api/public/v1/prices ")) return socket->abort();
                    ++asked;
                    const QByteArray out = R"({"currency":"FE","items":[{"id":100200,"price":0.0004},{"id":200028,"price":0.05},)"
                                           R"({"id":200029,"price":0.23},{"id":200030,"price":11.4},{"id":1,"price":null}]})";
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                                  QByteArray::number(out.size()) + "\r\n\r\n" + out);
                    socket->disconnectFromHost();
                });
        });
    }
};

void clickOn(QWidget* w) {
    const QPointF at(w->width() / 2.0, 4.0);
    QMouseEvent press(QEvent::MouseButtonPress, at, w->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
}

// Hovering a change shows the game-style card of its item or support, in place of a plain tooltip.
void checkCards(UpgradesPage& page, const windowcheck::Check& check, const QString& name = "card_") {
    int items = 0, skills = 0, asked = 0, plain = 0;
    const QString dir = qEnvironmentVariable("TOB_UPGRADES_CARDS");   // dev: saves them there
    for (UpgradeCard* c : page.findChildren<UpgradeCard*>()) {
        if (!c->isVisible()) continue;
        for (QWidget* w : c->findChildren<QWidget*>()) {
            if (!w->property("upgradeChangeIndex").isValid() || !w->isVisible()) continue;
            ++asked;
            plain += !w->toolTip().isEmpty();
            const QPointF at(2, 2);
            QEnterEvent enter(at, at, w->mapToGlobal(at));
            QApplication::sendEvent(w, &enter);
            QWidget* shown = nullptr;
            for (QWidget* top : QApplication::topLevelWidgets())
                if (top->isVisible() && (top->inherits("ItemCardPopup") || top == SkillCard::instance())) shown = top;
            if (shown) ++(shown->inherits("ItemCardPopup") ? items : skills);
            if (shown && !dir.isEmpty()) shown->grab().save(QString("%1/%2%3.png").arg(dir, name).arg(asked));
            QEvent leave(QEvent::Leave);
            QApplication::sendEvent(w, &leave);
            SkillCard::hideNow();
        }
    }
    bool left = false;
    for (QWidget* top : QApplication::topLevelWidgets()) left = left || (top->isVisible() && top->inherits("ItemCardPopup"));
    check(asked > 0 && items + skills == asked && items > 0 && plain == 0 && !left, "hovering a change shows its item's or support's card, as the game's");
}

// The build's DPS as a new search reads it, the first thing it works out: the rest of the search is stopped.
double baseNow(UpgradesPage& page, QPushButton& find) {
    find.click();
    if (page.running()) find.click();
    page.waitForTest();
    return page.base();
}

// The Rules panel: opened by its button, its rules counted there and named while it is closed, and a search follows them.
void checkRules(UpgradesPage& page, QPushButton& find, const windowcheck::Check& check) {
    auto* button = page.findChild<QToolButton*>("upgradeRulesButton");
    auto* panel = page.findChild<UpgradeRulesPanel*>();
    auto* note = page.findChild<QLabel*>("upgradeRulesNote");
    auto* elemental = page.findChild<QComboBox*>("ruleElemental");
    auto* clear = page.findChild<QPushButton*>("clearUpgradeRules");
    check(button && panel && note && elemental && clear && !panel->isVisible() && !note->isVisible() && button->text() == "Rules",
          "there are no rules at first, and their panel is closed");
    if (!button || !panel || !note || !elemental || !clear) return;
    button->click();
    elemental->setCurrentIndex(elemental->findData(UpgradeRules::Capped));
    check(panel->isVisible() && button->text() == "Rules (1)" && page.status().contains("rules changed"), "a rule set is counted, and the shown sets are said to be of older ones");
    auto* maxHit = page.findChild<QSpinBox*>("ruleMaxHit");
    auto* now = page.findChild<QLabel*>("ruleMaxHitNow");
    check(maxHit && now && maxHit->text() == "Any" && now->text().startsWith("Now "), "the smallest Max hit now is named beside its rule");
    if (!maxHit || !now) return;
    maxHit->setValue(1000);
    check(button->text() == "Rules (2)", "a minimum max hit is counted");
    if (const QString shot = qEnvironmentVariable("TOB_UPGRADES_RULES_SHOT"); !shot.isEmpty()) page.grab().save(shot);
    find.click();
    page.waitForTest();
    windowcheck::wait(100);
    check(!page.sets().empty() && !panel->isVisible() && note->isVisible() && note->text().contains("Elemental Resistance at the cap") &&
              note->text().contains("Max hit at least 1"),
          "Find upgrades closes the panel, and the rule is named");
    if (const QString shot = qEnvironmentVariable("TOB_UPGRADES_RULES_SHOT"); !shot.isEmpty()) windowcheck::wait(50), page.grab().save(shot + ".closed.png");
    clear->click();
    check(!note->isVisible() && button->text() == "Rules" && maxHit->value() == 0, "Clear takes them away");
}

// Memories, Pactspirits and talents (owner, 2026-12-25): unticked at first; ticked, their changes have cards and Apply makes them.
void checkMore(windowcheck::Run& run, UpgradesPage& page, QPushButton& find) {
    const auto& check = run.check;
    std::vector<QCheckBox*> boxes;
    for (const char* name : {"ruleMemories", "rulePacts", "ruleTalents"})
        if (auto* box = page.findChild<QCheckBox*>(name)) boxes.push_back(box);
    check(boxes.size() == 3 && std::ranges::none_of(boxes, &QCheckBox::isChecked), "memories, Pactspirits and talents are not changed unless ticked");
    if (boxes.size() != 3) return;
    const auto isMore = [&](int i) {
        const auto kind = page.optionsForTest()->changes()[static_cast<std::size_t>(i)].kind;
        return kind != UpgradeChange::Kind::Affix && kind != UpgradeChange::Kind::Legendary && kind != UpgradeChange::Kind::Support;
    };
    bool none = true;
    for (int i = 0; i < static_cast<int>(page.optionsForTest()->changes().size()); ++i) none = none && !isMore(i);
    check(none, "and none of them was tried");
    for (const char* name : {"ruleAffixes", "ruleLegendaries", "ruleSupports"}) page.findChild<QCheckBox*>(name)->click();
    using Kind = UpgradeChange::Kind;
    const std::vector<std::set<Kind>> kinds = {{Kind::Memory}, {Kind::Pact, Kind::Fate}, {Kind::Talents, Kind::Core}};
    for (std::size_t b = 0; b < boxes.size(); ++b) {   // each by itself
        boxes[b]->click();
        find.click();
        page.waitForTest();
        windowcheck::wait(50);
        bool only = !page.sets().empty();
        for (const auto& s : page.sets())
            for (int i : s.set.options) only = only && kinds[b].contains(page.optionsForTest()->changes()[static_cast<std::size_t>(i)].kind);
        check(only, qPrintable("ticked alone, only " + boxes[b]->text() + " are changed"));
        checkCards(page, check, QString("more%1_").arg(b));
        if (const QString shot = qEnvironmentVariable("TOB_UPGRADES_MORE_SHOT"); !shot.isEmpty()) page.grab().save(shot + QString(".%1.png").arg(b));
        if (page.sets().empty()) return;
        const double promised = page.sets()[0].set.dps, before = page.base();
        check(page.applySet(0), "and a set of them can be applied");
        windowcheck::wait(50);
        check(std::abs(baseNow(page, find) / promised - 1.0) < 1e-9, qPrintable(boxes[b]->text() + ": the build has the DPS the set said"));
        run.undo->trigger();
        windowcheck::wait(50);
        find.click();
        page.waitForTest();
        check(std::abs(page.base() / before - 1.0) < 1e-9, "and one Undo takes it back");
        boxes[b]->click();
        if (qEnvironmentVariableIsSet("TOB_UPGRADES_PART")) break;   // tools\window_check.ps1 with no names: one kind does
    }
    page.findChild<QPushButton*>("clearUpgradeRules")->click();
    check(std::ranges::none_of(boxes, &QCheckBox::isChecked), "Clear unticks them");
}

// Crafting cost: asked for only once ticked, shown on the sets, and a budget holds.
void checkCost(UpgradesPage& page, QPushButton& find, const windowcheck::Check& check, QStringList& lines) {
    const QUrl url(buildlinks::base());
    if (url.host() != "127.0.0.1") {
        lines << "     crafting cost: checked only against a stand-in (tools\\window_check.ps1)";
        return;
    }
    PriceServer server;
    check(server.listen(QHostAddress::LocalHost, static_cast<quint16>(url.port())), "the price stand-in listens");
    auto* cost = page.findChild<QCheckBox*>("upgradeCost");
    auto* budget = page.findChild<QSpinBox*>("upgradeBudget");
    auto* note = page.findChild<QLabel*>("upgradePriceNote");
    check(cost && budget && note && cost->isVisible() && !cost->isChecked() && !budget->isEnabled() && server.asked == 0,
          "Crafting cost is off at first, and no price was asked for");
    if (!cost || !budget || !note) return;
    const auto costsShown = [&] {
        int n = 0;
        for (QLabel* l : page.findChildren<QLabel*>("upgradeSetCost")) n += l->isVisible();
        return n;
    };
    check(costsShown() == 0, "the sets show no cost then");
    cost->click();
    QElapsedTimer asking;
    asking.start();
    while (asking.elapsed() < 15000 && !budget->isEnabled()) windowcheck::wait(20);   // the first request loads the network parts
    lines << QString("     prices came after %1 ms").arg(asking.elapsed());
    check(server.asked == 1 && budget->isEnabled() && note->text().contains("tlicompanion.com") && costsShown() == static_cast<int>(page.sets().size()),
          "ticking it gets the prices once, credits them and puts a cost on every set");
    // Only crafting: this build's best sets are legendaries, which have no price.
    const auto noLegendaries = [&] { page.findChild<QCheckBox*>("ruleLegendaries")->click(); };
    noLegendaries();
    find.click();
    page.waitForTest();
    windowcheck::wait(200);
    bool crafted = false, legendary = false;   // its Vorax ring has no price either
    for (const auto& s : page.sets()) {
        crafted = crafted || page.costOf(*page.optionsForTest(), s.set.options).fe > 300.0;
        for (int i : s.set.options) legendary = legendary || page.optionsForTest()->changes()[static_cast<std::size_t>(i)].kind == UpgradeChange::Kind::Legendary;
    }
    check(crafted && !legendary, "No new legendaries leaves sets to craft, with their cost");
    checkCards(page, check, "crafted_");
    bool broken = false;   // a change says what its tries take
    for (QLabel* l : page.findChildren<QLabel*>("upgradeTries")) broken = broken || l->text().contains("× ~");
    bool adds = true;      // and the materials add up to the set's cost
    for (const auto& s : page.sets()) {
        const auto c = page.costOf(*page.optionsForTest(), s.set.options);
        double fe = 0.0;
        for (const CraftUse& use : c.uses) fe += use.fe;
        adds = adds && std::abs(fe - c.fe) <= 1e-6 * c.fe && c.each.size() == s.set.options.size();
    }
    check(broken && adds, "each affix shows what its tries take, and the materials add up to the set's cost");
    if (const QString shot = qEnvironmentVariable("TOB_UPGRADES_COST_SHOT"); !shot.isEmpty()) {
        page.grab().save(shot);
        page.window()->grab().save(shot + ".window.png");
        const QSize was = page.size();
        page.resize(1000, 700);
        page.grab().save(shot + ".wide.png");
        page.resize(was);
        page.calculate();
        page.waitForTest();
        auto* inner = page.findChild<QTabWidget*>("upgradeTabs");
        for (int i : {1, 2, 0}) {
            inner->setCurrentIndex(i);
            windowcheck::wait(30);
            if (i > 0) page.grab().save(shot + QString(".tab%1.png").arg(i));
        }
    }
    bool dear = false;   // a set the budget is to leave out
    for (const auto& s : page.sets()) dear = dear || page.costOf(*page.optionsForTest(), s.set.options).fe > 300.0;
    budget->setValue(300);
    find.click();
    page.waitForTest();
    bool within = !page.sets().empty();
    for (const auto& s : page.sets()) within = within && page.costOf(*page.optionsForTest(), s.set.options).fe <= 300.0;
    check(dear && within, "with a budget, no set costs more to craft");
    budget->setValue(0);
    noLegendaries();
    find.click();
    page.waitForTest();
    cost->click();
    windowcheck::wait(50);   // the cards are drawn again
    check(costsShown() == 0 && !budget->isEnabled() && server.asked == 1, "unticking it takes the costs away");
}

}  // namespace

namespace windowcheck {

void upgrades(Run& run) {
    auto* page = run.w.findChild<UpgradesPage*>();
    QTabWidget* tabs = nullptr;
    for (QTabWidget* t : run.w.findChildren<QTabWidget*>())
        if (page && t->indexOf(page) >= 0) tabs = t;
    auto* find = page ? page->findChild<QPushButton*>("findUpgrades") : nullptr;
    auto* most = page ? page->findChild<QSpinBox*>("upgradeMost") : nullptr;
    run.check(page && tabs && find && most, "the Upgrades tab and its Find upgrades button exist");
    if (!page || !tabs || !find || !most) return;
    QWidget* was = tabs->currentWidget();
    tabs->setCurrentWidget(page);
    most->setValue(2);
    find->click();
    run.check(page->running() && find->text() == "Stop", "Find upgrades runs in the background and can be stopped");
    page->waitForTest();
    run.check(!page->sets().empty() && page->base() > 0.0 && find->text() == "Find upgrades", "the Upgrades tab finds sets of changes");
    wait(50);
    if (const QString shot = qEnvironmentVariable("TOB_UPGRADES_SHOT"); !shot.isEmpty()) page->grab().save(shot);
    checkCost(*page, *find, run.check, run.lines);
    auto applyButtons = [&] {
        QList<QPushButton*> out;
        for (QPushButton* b : page->findChildren<QPushButton*>("applyUpgrade"))
            if (b->isVisible()) out << b;
        return out;
    };
    const auto cards = applyButtons();
    run.check(cards.size() == static_cast<qsizetype>(page->sets().size()) && !cards.isEmpty() && cards[0]->isEnabled(), "each set has its Apply button");
    const auto setCards = page->findChildren<UpgradeCard*>();
    const auto open = [&] { return std::ranges::count_if(setCards, [](const UpgradeCard* c) { return c->isVisible() && c->isOpen(); }); };
    run.check(!setCards.isEmpty() && open() == 1, "one set is open, the others are two lines each");
    for (UpgradeCard* c : setCards)
        if (c->isVisible() && !c->isOpen()) {
            clickOn(c);
            run.check(c->isOpen() && open() == 1, "a click on another opens it and closes the first");
            clickOn(c);
            run.check(open() == 0, "and a second click closes it");
            break;
        }
    checkCards(*page, run.check);
    if (!cards.isEmpty()) {
        const double promised = page->sets()[0].set.dps, before = page->base();
        cards[0]->click();
        wait(50);
        const auto after = applyButtons();
        run.check(!after.isEmpty() && !after[0]->isEnabled(), "after Apply the other sets are out of date");
        run.check(std::abs(baseNow(*page, *find) / promised - 1.0) < 1e-9, "Apply makes the set: the build has the DPS it said");
        run.undo->trigger();
        wait(50);
        find->click();
        page->waitForTest();
        run.check(std::abs(page->base() / before - 1.0) < 1e-9, "one Undo takes the whole set back");
    }
    checkRules(*page, *find, run.check);
    checkMore(run, *page, *find);
    find->click();
    wait(100);
    if (page->running()) find->click();
    page->waitForTest();
    run.check(find->text() == "Find upgrades" && find->isEnabled(), "a stopped search leaves the tab ready");
    tabs->setCurrentWidget(was);
}

}  // namespace windowcheck
