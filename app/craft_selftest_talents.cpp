// The Crafter self-check, area "talents" (craft_selftest.h).
// Talents: the panel rules, talent cards, prisms and Inverse Images.
#include "craft_selftest.h"

#include "Effects.h"
#include "GameImages.h"
#include "HoverStyle.h"
#include "PactEditor.h"
#include "PrismDialog.h"
#include "TalentEditor.h"
#include "Theme.h"

#include "tob/Build.h"
#include "tob/SkillDps.h"
#include "tob/Upgrades.h"

#include <QComboBox>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStyle>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <thread>

namespace {

// An Inverse Image goes on any talent but the middle 3x3 (columns 3-5, rows 2-4 counted from 1), where its reflection
// would overlap it (owner's game, 2026-12-04: only the other talents are highlighted; column 5, row 3 was refused).
void checkInverseSlots(const tob::GameData& game, const CraftData& data, const nlohmann::json& ib) {
    int placed = 0, refused = 0;
    bool right = true;
    for (int c = 0; c < 7; ++c)
        for (int r = 0; r < 5; ++r) {
            nlohmann::json b = ib;
            b["talents"][1] = {{"board", "Shadowdancer"}, {"nodes", nlohmann::json::array()}};
            b["inverse_inventory"] = {{{"name", "Inverse Image"}, {"micro", 49.0}, {"medium", -100.0}, {"legendary", 50.0}}};
            TalentEditor page(game.boards, data.prisms);
            page.setBuild(&b);
            const bool middle = c >= 2 && c <= 4 && r >= 1 && r <= 3;
            const bool ok = page.installInverse(1, 0, c, r);
            if (ok) ++placed;
            else if (middle) ++refused;
            if (ok && middle) {
                std::printf("    installed in the middle: column %d, row %d\n", c + 1, r + 1);
                right = false;
            }
        }
    check(right && placed >= 20 && refused >= 5, "an Inverse Image is refused in the middle 3x3 and installs elsewhere (" +
                                                     std::to_string(placed) + " placed, " + std::to_string(refused) + " refused)");
    nlohmann::json saved = ib;
    saved["talents"][1] = {{"board", "Shadowdancer"}, {"inverse", {{"slot", {4, 2}}}}, {"nodes", nlohmann::json::array()}};
    const QStringList issues = TalentEditor::problems(saved, game.boards);
    check(std::any_of(issues.begin(), issues.end(), [](const QString& s) { return s.contains("cannot go in column 5, row 3"); }),
          "a saved Inverse Image in the middle is reported");
}

// Inverse Image links. `ib` has an Inverse Image on page 2's (5, 1), Prophet: reflected talents need no linked
// prerequisites, only their column's points. A link out of a reflected cell whose source is empty asks for nothing
// (player report, 2026-12-04: "cannot select medium talent in TOB, can in game"): on Shadowdancer with the Inverse
// Image on (5, 1), column 3, row 3 reflects the empty column 5, row 3, and the Medium talent it led to (column 4,
// row 3) takes points.
void checkInverseLinks(const tob::GameData& game, const CraftData& data, nlohmann::json ib) {
    // (1, 3) is linked from (0, 3) on the page, but reflected it needs only 3 points in column 1.
    ib["talents"][1]["nodes"].push_back({1, 3, 1});
    const QStringList imageIssues = TalentEditor::problems(ib, game.boards);
    check(std::none_of(imageIssues.begin(), imageIssues.end(), [](const QString& s) { return s.contains("row 4") && s.contains("needs"); }),
          "reflected talents need no linked prerequisites");
    ib["talents"][1] = {{"board", "Shadowdancer"}, {"inverse", {{"slot", {5, 1}}}}, {"nodes", nlohmann::json::array({nlohmann::json::array({3, 2, 1})})}};
    const QStringList issues = TalentEditor::problems(ib, game.boards);
    const bool linked = std::any_of(issues.begin(), issues.end(), [](const QString& s) { return s.contains("needs column 3, row 3"); });
    if (linked) std::printf("    %s\n", qPrintable(issues.join("\n    ")));
    check(!linked, "a link out of an empty reflected cell asks for nothing");
    TalentEditor page(game.boards, data.prisms);
    page.setBuild(&ib);
    QToolButton* medium = nullptr;
    for (QToolButton* b : page.findChildren<QToolButton*>())
        if (b->property("page").toInt() == 1 && b->property("col").toInt() == 3 && b->property("row").toInt() == 2) medium = b;
    check(medium && !medium->toolTip().contains("Needs column 3, row 3"), "and the talent it led to shows no prerequisite");
    checkInverseSlots(game, data, ib);
    // The owner's Bladerunner (2026-12-04 log): column 4, row 3 holds 3 points, linked from the reflected column 3, row 3
    // (a Micro talent, at 0): a link out of any reflected cell asks for nothing.
    ib["talents"][1] = {{"board", "Bladerunner"},
                        {"inverse", {{"slot", {5, 1}}, {"micro", 3.0}, {"medium", 71.0}, {"legendary", 50.0}}},
                        {"nodes", {{0, 0, 3}, {0, 2, 1}, {0, 4, 1}, {1, 2, 1}, {1, 3, 1}, {1, 4, 1}, {3, 2, 3}, {4, 0, 3},
                                   {4, 2, 3}, {5, 2, 1}, {5, 4, 3}, {6, 1, 1}, {6, 2, 1}, {6, 4, 1}, {0, 3, 1}}}};
    const QStringList blade = TalentEditor::problems(ib, game.boards);
    const bool needs = std::any_of(blade.begin(), blade.end(), [](const QString& s) { return s.contains("Bladerunner"); });
    if (needs) std::printf("    %s\n", qPrintable(blade.join("\n    ")));
    check(!needs, "a link out of a reflected talent with no points asks for nothing (the owner's Bladerunner)");
}

// Hovering a talent never waits for its DPS what-ifs (owner, 2026-11-11: hovering stuttered): with a slow DPS function
// the card shows at once, and its DPS lines come once worked out in the background.
void checkTalentHoverWaits(const tob::GameData& game, const CraftData& data, const nlohmann::json& talentBuild) {
    nlohmann::json b = talentBuild;
    TalentEditor page(game.boards, data.prisms);
    page.setDpsFunction([&game](const nlohmann::json& build) {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        return tob::buildDps(game, build);
    });
    page.setBuild(&b);
    page.resize(1600, 900);
    page.show();
    for (int k = 0; k < 3; ++k) QApplication::processEvents();
    const auto& first = b["talents"][0]["nodes"][0];
    QAbstractButton* node = nullptr;
    for (QAbstractButton* button : page.findChildren<QAbstractButton*>())
        if (button->property("page").isValid() && button->property("page").toInt() == 0 &&
            button->property("col").toInt() == first[0].get<int>() && button->property("row").toInt() == first[1].get<int>())
            node = button;
    QWidget* card = nullptr;
    for (QWidget* w : QApplication::topLevelWidgets())
        if (w->objectName() == "talentCard") card = w;
    auto cardText = [&card] {
        QStringList t;
        if (card)
            for (QLabel* l : card->findChildren<QLabel*>()) t << l->text();
        return t.join(" / ");
    };
    qint64 enterMs = -1, waitedMs = -1;
    QString atOnce, later;
    if (node) {
        node->setAttribute(Qt::WA_UnderMouse);   // as a real pointer over it
        QElapsedTimer clock;
        clock.start();
        QEvent enter(QEvent::Enter);
        QApplication::sendEvent(node, &enter);
        enterMs = clock.elapsed();
        if (!card)
            for (QWidget* w : QApplication::topLevelWidgets())
                if (w->objectName() == "talentCard") card = w;
        atOnce = cardText();
        while (!cardText().contains("point:") && clock.elapsed() < 30000) QApplication::processEvents(QEventLoop::AllEvents, 20);
        waitedMs = clock.elapsed();
        later = cardText();
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(node, &leave);
        node->setAttribute(Qt::WA_UnderMouse, false);
    }
    std::printf("    talent hover: card in %lld ms, DPS lines after %lld ms: %s\n", static_cast<long long>(enterMs),
                static_cast<long long>(waitedMs), qPrintable(later.right(120)));
    check(node && enterMs >= 0 && enterMs < 250 && card && !atOnce.isEmpty() && !atOnce.contains("point:") &&
              later.contains("point:"),
          "hovering a talent shows its card at once; its DPS lines come once worked out in the background");
    page.hide();
}

// A new build opens the Talents tab on "Select a Base Talent Panel" (owner, 2026-11-09); picking one shows its page.
void checkNewBuildPicker(const tob::GameData& game, const CraftData& data) {
    nlohmann::json freshBuild = nlohmann::json::object();
    TalentEditor fresh(game.boards, data.prisms);
    fresh.setBuild(&freshBuild);
    fresh.resize(1600, 900);
    fresh.show();
    for (int k = 0; k < 3; ++k) QApplication::processEvents();
    auto* might = fresh.findChild<QToolButton*>("pick_God_of_Might");
    const bool offered = might && might->isVisible();
    if (might) might->click();
    for (int k = 0; k < 3; ++k) QApplication::processEvents();
    check(offered && freshBuild["talents"][0].value("board", "") == "God_of_Might" && !might->isVisible(),
          "a new build opens on the base panel selection, and picking one shows its page");
    fresh.hide();
}

// Talent tooltips: Lich's "+10% additional damage when having both Sealed Mana and Life" (page 4, 6,3) is
// worth x1.10, so emptying it costs 1 - 1/1.1 = 9.09%; an empty +9% damage micro talent offers Fill.
void checkTalentTooltips(const Selftest& self) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const nlohmann::json myth = readJson(self.dataDir / "builds" / "youga_myth_test.json");
    nlohmann::json talentBuild = myth;
    TalentEditor talentTab(game.boards, data.prisms);
    talentTab.setDpsFunction([&game](const nlohmann::json& b) { return tob::buildDps(game, b); });
    talentTab.setBuild(&talentBuild);
    const QString sealed = talentTab.nodeDpsText(3, 6, 3), micro = talentTab.nodeDpsText(3, 0, 0),
                  full = talentTab.nodeDpsText(3, 5, 0);
    std::printf("    Lich sealed node: %s\n    Lich micro node: %s\n    Lich 3/3 node: %s\n", qPrintable(sealed),
                qPrintable(micro), qPrintable(full));
    check(sealed.startsWith("Unallocating <b>one</b> point:") && sealed.contains("-9.09%") && !sealed.contains("<b>all</b>") &&
              micro.startsWith("Allocating <b>one</b> point:") && micro.contains("<br>Allocating <b>all</b> points:") &&
              full.startsWith("Unallocating <b>one</b> point:") && full.contains("<br>Unallocating <b>all</b> points:"),
          "talent tooltips show the DPS change per point and for the whole talent");
    {   // The core picker's DPS line (owner, 2026-11-08): removing the chosen core talent, selecting another one.
        QString other;
        for (const auto& board : game.boards)
            if (board.value("slug", "") == "Goddess_of_Knowledge")
                for (const auto& c : board["core_talents"])
                    if (c.value("required_points", 0) == 12 && c.value("name", "") != "Insight" && other.isEmpty())
                        other = QString::fromStdString(c.value("name", ""));
        const QString removing = talentTab.coreDpsText(0, 0, "Insight"), selecting = talentTab.coreDpsText(0, 0, other);
        std::printf("    core picker: %s | %s: %s\n", qPrintable(removing), qPrintable(other), qPrintable(selecting));
        check(removing.startsWith("Removing this core talent: ") && removing.contains("DPS") &&
                  selecting.startsWith("Selecting this core talent: ") && selecting.contains("DPS"),
              "the core picker shows the DPS change of selecting or removing a core talent");
    }
}

// Talents show the game's hover card (owner, 2026-11-08): kind, points, lines, "Next level".
void checkTalentCards(const Selftest& self, const nlohmann::json& talentBuild, TalentEditor& talents) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const std::filesystem::path& dataDir = self.dataDir;
    talents.resize(1500, 1000);
    talents.show();
    QApplication::processEvents();
    auto card = [] {
        for (QWidget* w : QApplication::topLevelWidgets())
            if (w->objectName() == "talentCard" && w->isVisible()) return w;
        return static_cast<QWidget*>(nullptr);
    };
    auto texts = [](QWidget* w) {
        QStringList out;
        for (QLabel* l : w->findChildren<QLabel*>()) out << l->text();
        return out.join('\n');
    };
    std::map<std::string, QString> found;   // "full", "empty", "legendary": the card's text
    for (QToolButton* b : talents.findChildren<QToolButton*>()) {
        if (!b->isVisible() || !b->property("page").isValid() || b->toolTip().isEmpty()) continue;
        QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), b->mapToGlobal(QPointF(5, 5)));
        QApplication::sendEvent(b, &enter);
        QApplication::processEvents();
        QWidget* shown = card();
        if (!shown) continue;
        const QString text = texts(shown);
        const std::string kind = b->toolTip().startsWith("<b>Legendary Medium") ? "legendary"
                                 : b->toolTip().contains("Points: 0 /")       ? "empty"
                                 : text.contains("Next level")                 ? ""
                                                                               : "full";
        if (!kind.empty() && !found.contains(kind)) {
            found[kind] = text;
            if (const char* shot = env("TOB_TALENT_SHOT")) shown->grab().save(QString(shot).replace(".png", "_card_" + QString::fromStdString(kind) + ".png"));
        }
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(b, &leave);
    }
    check(found.contains("full") && found["full"].contains("Talent") && !found["full"].contains("Next level") &&
              found["full"].contains(QRegularExpression("\\b(\\d+)/\\1\\b")),
          "a full talent's hover card shows its kind, points and lines");
    check(found.contains("empty") && found["empty"].contains("Next level") && found["empty"].contains(QRegularExpression("\\b0/\\d")),
          "an empty talent's hover card shows its next level");
    check(!card(), "leaving a talent hides its card");
    talents.hide();
    // A click on the talent under the pointer shows its new points without hovering again (owner, 2026-11-08).
    nlohmann::json clickBuild = talentBuild;
    TalentEditor clicked(game.boards, data.prisms);
    clicked.setBuild(&clickBuild);
    clicked.resize(1500, 1000);
    clicked.show();
    QApplication::processEvents();
    bool refreshed = false;
    for (QToolButton* b : clicked.findChildren<QToolButton*>()) {
        if (!b->isVisible() || !b->property("page").isValid() || !b->toolTip().contains("Points: 0 /")) continue;
        const QPoint at = b->mapToGlobal(b->rect().center());
        QCursor::setPos(at);
        QEnterEvent enter(QPointF(b->rect().center()), QPointF(b->rect().center()), QPointF(at));
        QApplication::sendEvent(b, &enter);
        QApplication::processEvents();
        b->click();
        QApplication::processEvents();
        if (QWidget* shown = card(); shown && b->toolTip().contains("Points: 1 /")) {
            refreshed = texts(shown).contains(QRegularExpression("\\b1/\\d"));
            break;
        }
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(b, &leave);
    }
    check(refreshed, "a click on a talent refreshes its hover card");
    {   // A chosen core talent's card shows its picture (owner, 2026-11-08).
        bool pictured = false, anyChosen = false;
        for (QPushButton* b : clicked.findChildren<QPushButton*>()) {
            if (!b->objectName().startsWith("core") || !b->isVisible() || b->property("cardPicture").value<QPixmap>().isNull())
                continue;
            anyChosen = true;
            QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), b->mapToGlobal(QPointF(5, 5)));
            QApplication::sendEvent(b, &enter);
            QApplication::processEvents();
            if (QWidget* shown = card()) {
                for (QLabel* l : shown->findChildren<QLabel*>()) pictured |= !l->pixmap().isNull();
                if (const char* shot = env("TOB_TALENT_SHOT")) shown->grab().save(QString(shot).replace(".png", "_card_core.png"));
            }
            QEvent leave(QEvent::Leave);
            QApplication::sendEvent(b, &leave);
            break;
        }
        checkPicture(anyChosen && pictured, "a core talent's hover card shows its picture");
    }
    {   // An installed prism's hover is the Gear tab's item card (owner, 2026-11-08).
        nlohmann::json mia = readJson(dataDir / "builds" / "Mia_Sage_2.json");
        TalentEditor prismPage(game.boards, data.prisms);
        prismPage.setBuild(&mia);
        prismPage.resize(1500, 1000);
        prismPage.show();
        QApplication::processEvents();
        QString text;
        for (int page = 0; page < 4 && text.isEmpty(); ++page) {
            prismPage.showPage(page);
            QApplication::processEvents();
            for (QToolButton* b : prismPage.findChildren<QToolButton*>())
                if (b->isVisible() && b->toolTip().startsWith("<b>Ethereal Prism")) {
                    QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), b->mapToGlobal(QPointF(5, 5)));
                    QApplication::sendEvent(b, &enter);
                    // Read at once: offscreen, the small screen puts the card over the pointer and the talent
                    // is left (on Windows the mouse goes through the card).
                    if (auto* card = prismPage.findChild<QWidget*>("prismCard"); card && card->isVisible()) {
                        for (QLabel* l : card->findChildren<QLabel*>()) text += l->text() + "\n";
                        if (const char* shot = env("TOB_TALENT_SHOT")) card->grab().save(QString(shot).replace(".png", "_prism.png"));
                    }
                    break;
                }
        }
        std::printf("    prism card: %s\n", qPrintable(QString(text).replace('\n', " / ").left(300)));
        check(text.contains("Ethereal Prism") && text.contains("Effect Area: 3x4 Rectangle") && text.contains("Base Affix") &&
                  text.contains("Random Affix (3/3)"),
              "an installed prism's hover is a Gear-style card with its area and affixes");
        {   // the prism whose base amplifies its Random Affixes is Phantasmagoria (tlidb), with its picture
            const nlohmann::json old = {{"name", "Ethereal Prism"}, {"base_text", "+75% to the effects of Random Affixes on this Prism"}};
            checkPicture(prismName(old) == "Ethereal Prism: Phantasmagoria" && !prismImage(prismName(old).toStdString()).isNull(),
                         "a prism with the Random Affix amplifying base is Phantasmagoria, with its picture");
        }
        {   // every base a prism can have gives it a name with a picture, crafted now or saved before it was named
            QStringList bare;
            int hazes = 0;
            for (const auto& base : data.prisms["base"]) {
                const std::string baseText = base.value("text", "");
                const nlohmann::json made = PrismDialog(data.prisms, {{"rarity", "rare"}, {"base_text", baseText}}).prism();
                if (prismImage(prismName(made).toStdString()).isNull()) bare << prismName(made) + " (" + QString::fromStdString(baseText) + ")";
                if (base.value("kind", "") != "addition") continue;
                const nlohmann::json old = {{"name", "Ethereal Prism"}, {"base_text", baseText}};
                hazes += made.value("name", "") == "Ethereal Prism: Haze" && prismName(old) == "Ethereal Prism: Haze";
            }
            check(hazes == 10, "a prism that adds to the core talent is Haze, crafted or saved before it was named");
            checkPicture(bare.isEmpty(), std::string("every crafted prism has its picture") + (bare.isEmpty() ? "" : ": ") + bare.join("; ").toStdString());
        }
        prismPage.hide();
    }
    {   // Reselect, Reset and the warnings box (owner, 2026-11-08).
        clicked.showPage(3);
        QApplication::processEvents();
        auto nodeAt = [&] {
            for (QToolButton* b : clicked.findChildren<QToolButton*>())
                if (b->property("page").toInt() == 3 && b->isVisible()) return b->mapTo(&clicked, QPoint(0, 0));
            return QPoint(-1, -1);
        };
        const QPoint before = nodeAt();
        if (auto* level = clicked.findChild<QSpinBox*>()) level->setValue(60);   // too low for the points: a warning
        for (int k = 0; k < 3; ++k) QApplication::processEvents();
        QWidget* box = clicked.findChild<QWidget*>("talentMessages");
        check(box && box->isVisible() && nodeAt() == before, "warnings show in a box over the page without moving the board");
        if (const char* shot = env("TOB_TALENT_SHOT")) clicked.grab().save(QString(shot).replace(".png", "_warning.png"));
        if (QWidget* sparks = clicked.findChild<QWidget*>("talentSparks")) {   // Settings > Talent page effects
            auto frames = [] {
                QElapsedTimer t;
                t.start();
                while (t.elapsed() < 400) QApplication::processEvents(QEventLoop::AllEvents, 20);
            };
            const bool was = effects::state().talent;
            effects::state().talent = true;   // not saved: the owner's settings stay as they are
            frames();
            sparks->repaint();
            const int on = sparks->property("sparks").toInt();
            if (const char* shot = env("TOB_TALENT_SHOT")) {
                for (int k = 0; k < 6; ++k) frames();   // let them fill in and fade up
                clicked.grab().save(QString(shot).replace(".png", "_sparks.png"));
            }
            effects::state().talent = false;
            frames();
            const int off = sparks->property("sparks").toInt();
            effects::state().talent = was;
            check(on > 0 && off == 0, "the Talents tab's sparks drift while Talent page effects is on, and stop when it is off");
        }
        if (auto* level = clicked.findChild<QSpinBox*>()) level->setValue(100);
        QApplication::processEvents();
        auto* reselect = clicked.findChild<QPushButton*>("reselect3");
        if (reselect) reselect->click();
        for (int k = 0; k < 3; ++k) QApplication::processEvents();
        int offered = 0;
        for (QToolButton* b : clicked.findChildren<QToolButton*>())
            if (b->objectName().startsWith("pick_") && b->isVisible() && b->isEnabled()) ++offered;
        auto* lich = clicked.findChild<QToolButton*>("pick_Lich");
        check(reselect && offered > 4 && lich && lich->isVisible(), "Reselect opens the panel selection page with the page's own panel");
        if (const char* shot = env("TOB_TALENT_SHOT")) clicked.grab().save(QString(shot).replace(".png", "_picker.png"));
        if (lich) {   // the base panel's banners (one emblem each) are as long as the others
            const int longer = lich->parentWidget()->height();
            if (auto* cancel = clicked.findChild<QPushButton*>("pickCancel")) cancel->click();
            if (auto* first = clicked.findChild<QPushButton*>("reselect0")) first->click();
            for (int k = 0; k < 3; ++k) QApplication::processEvents();
            auto* might = clicked.findChild<QToolButton*>("pick_God_of_Might");
            check(might && might->isVisible() && might->parentWidget()->height() == longer,
                  "the base panel selection's banners are as long as the others");
            if (const char* shot = env("TOB_TALENT_SHOT")) clicked.grab().save(QString(shot).replace(".png", "_picker_base.png"));
            if (auto* cancel = clicked.findChild<QPushButton*>("pickCancel")) cancel->click();
            if (reselect) reselect->click();
            for (int k = 0; k < 3; ++k) QApplication::processEvents();
            lich = clicked.findChild<QToolButton*>("pick_Lich");
        }
        if (lich) {   // an emblem's hover: the panel's name, its emblem and its core talents
            QEvent enter(QEvent::Enter);
            QApplication::sendEvent(lich, &enter);
            QWidget* card = nullptr;
            for (QWidget* w : QApplication::topLevelWidgets())
                if (w->objectName() == "talentCard" && w->isVisible()) card = w;
            QString text;
            if (card)
                for (QLabel* l : card->findChildren<QLabel*>()) text += l->text() + "\n";
            check(card && text.contains("Lich") && text.contains("Core Talents"), "a panel's emblem has a hover with its name and core talents");
            if (const char* shot = env("TOB_TALENT_SHOT"); shot && card) card->grab().save(QString(shot).replace(".png", "_picker_card.png"));
            QEvent leave(QEvent::Leave);
            QApplication::sendEvent(lich, &leave);
        }
        if (auto* cancel = clicked.findChild<QPushButton*>("pickCancel")) cancel->click();
        QApplication::processEvents();
        check(clickBuild["talents"][3].value("board", "") == "Lich" && nodeAt() != QPoint(-1, -1), "Cancel goes back to the page as it was");
        if (auto* reset = clicked.findChild<QPushButton*>("reset3")) reset->click();
        check(clickBuild["talents"][3]["nodes"].empty() && clickBuild["talents"][3]["core"].empty(),
              "Reset takes every point and core talent off the page");
    }
    QEvent leaveAll(QEvent::Leave);
    for (QToolButton* b : clicked.findChildren<QToolButton*>()) QApplication::sendEvent(b, &leaveAll);
    clicked.hide();
}

// A crafted prism on the Lich page: slot 3 lets Micro talents in its area take 2 more points.
void checkPrismPoints(const Selftest& self, const nlohmann::json& talentBuild) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    nlohmann::json prismBuild = talentBuild;
    nlohmann::json& lich = prismBuild["talents"][3];
    lich["prism"] = {{"name", "Ethereal Prism"}, {"slot", {5, 2}}, {"rarity", "legendary"}, {"area", "3x3"},
                     {"slot2", "All Micro Talent within the area also gain: +6% damage"},
                     {"slot3", "Points can be allocated to all Micro Talent within the area 2 additional time(s)"}};
    lich["inverse"] = {{"slot", {0, 2}}, {"micro", 100.0}};
    lich["nodes"].erase(std::remove_if(lich["nodes"].begin(), lich["nodes"].end(),
                                       [](const nlohmann::json& n) { return n[0] == 5 && n[1] == 2; }),
                        lich["nodes"].end());
    // Find a Micro talent in the area and give it 5 points.
    int microCol = -1, microRow = -1;
    for (const auto& node : (*std::find_if(game.boards.begin(), game.boards.end(),
                                           [](const nlohmann::json& b) { return b["slug"] == "Lich"; }))["nodes"])
        if (node.value("type", 1) == 1 && std::abs(node["col"].get<int>() - 5) <= 1 &&
            std::abs(node["row"].get<int>() - 2) <= 1 && !(node["col"] == 5 && node["row"] == 2)) {
            microCol = node["col"];
            microRow = node["row"];
        }
    check(microCol >= 0, "Lich has a Micro talent next to (6, 3)");
    auto& nodes = lich["nodes"];
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
                               [&](const nlohmann::json& n) { return n[0] == microCol && n[1] == microRow; }),
                nodes.end());
    nodes.push_back({microCol, microRow, 5});
    const QStringList prismIssues = TalentEditor::problems(prismBuild, game.boards);
    check(std::none_of(prismIssues.begin(), prismIssues.end(), [](const QString& s) { return s.contains("too many points"); }),
          "slot 3 extra allocation allows 5 points");
    prismBuild["talents"][1]["prism"] = {{"name", "Second"}, {"slot", {0, 2}}};
    const QStringList two = TalentEditor::problems(prismBuild, game.boards);
    // Warlock already holds the Haze prism, so this build now has three.
    check(std::any_of(two.begin(), two.end(), [](const QString& s) { return s.contains("3 Ethereal Prisms installed"); }),
          "more than one prism is reported");
    prismBuild["talents"][1].erase("prism");
    if (const char* shot = env("TOB_PRISM_SHOT")) {
        TalentEditor view(game.boards, data.prisms);
        view.setBuild(&prismBuild);
        view.resize(1000, 2400);
        view.show();
        QApplication::processEvents();
        view.grab().save(shot);
    }
}

// Prisms as in game (owner): crafted prisms wait in the inventory; one is installed by clicking a talent and
// stays there; taking it off is refused while a talent it unlocked would lose its prerequisite.
void checkTalentPrisms(const Selftest& self) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const std::filesystem::path& dataDir = self.dataDir;
    nlohmann::json pb = readJson(dataDir / "builds" / "youga_ultimate_one.json");
    const nlohmann::json haze = pb["talents"][2]["prism"];
    pb["prism_inventory"] = {{{"name", "Ethereal Prism"}, {"rarity", "legendary"}, {"area", "2x4"},
                              {"slot2", "All Medium Talent within the area also gain: +2% Sealed Mana Compensation"}}};
    TalentEditor prismEditor(game.boards, data.prisms);
    prismEditor.setBuild(&pb);
    check(!prismEditor.installPrism(3, 0, 6, 1), "a second prism is refused while Warlock holds Haze");
    // Haze sits on Warlock (5, 3), which leads to (6, 3) with 1 point: it cannot come off yet.
    check(!prismEditor.removePrism(2) && pb["talents"][2].contains("prism"), "Haze is refused while (6, 3) needs its slot");
    pb["talents"][2].erase("prism");   // as if (6, 3) had been emptied and Haze taken off
    pb["prism_inventory"].push_back(haze);
    prismEditor.setBuild(&pb);
    // Lich (5, 1) has 3 points and leads to (6, 1), which has 1.
    check(prismEditor.installPrism(3, 0, 5, 1) && pb["talents"][3]["prism"]["slot"] == nlohmann::json({5, 1}) &&
              pb["prism_inventory"].size() == 1,
          "a prism installs on the clicked talent");
    check(std::none_of(pb["talents"][3]["nodes"].begin(), pb["talents"][3]["nodes"].end(),
                       [](const nlohmann::json& n) { return n[0] == 5 && n[1] == 1; }),
          "the replaced talent's points come back");
    // Its "All Medium Talent within the area also gain" line shows on the Medium talents in its area.
    bool shown = false;
    for (QToolButton* b : prismEditor.findChildren<QToolButton*>())
        shown |= b->property("page").toInt() == 3 && b->toolTip().contains("also gains:<br>+2% Sealed Mana Compensation") &&
                 b->text().contains("◆ +2% Sealed Mana Compensation");
    check(shown, "a prism's area gain shows on the talents it reaches");
    check(!prismEditor.removePrism(3) && pb["talents"][3].contains("prism"),
          "taking it off is refused while (6, 1) would lose its prerequisite");
    if (const char* shot = env("TOB_PRISM_SHOT")) {
        prismEditor.resize(1500, 1000);
        prismEditor.showPage(3);
        prismEditor.show();
        QApplication::processEvents();
        prismEditor.grab().save(QString(shot).replace(".png", "_installed.png"));
        // The inventory, and a placement preview while hovering a talent.
        QTimer::singleShot(300, [&] {
            if (QWidget* d = QApplication::activeModalWidget()) {
                d->grab().save(QString(shot).replace(".png", "_inventory.png"));
                d->close();
            }
        });
        for (QPushButton* b : prismEditor.findChildren<QPushButton*>())
            if (b->isVisible() && b->text() == "Install Prism") {
                b->click();
                break;
            }
    }
}

// Inverse Image (owner): on Prophet's +8% Frostbite Effect (5, 1) it reflects the 3x3 round it half a turn
// about the centre onto columns 1-3, rows 3-5, replacing what the page has there; an empty source leaves the
// cell empty. Reflected talents need no linked prerequisites, only their column's points.
void checkInverseImage(const Selftest& self) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const std::filesystem::path& dataDir = self.dataDir;
    nlohmann::json ib = readJson(dataDir / "builds" / "youga_ultimate_one.json");
    ib["inverse_inventory"] = {{{"name", "Inverse Image"}, {"micro", 49.0}, {"medium", -100.0}, {"legendary", 50.0}}};
    TalentEditor inverseEditor(game.boards, data.prisms);
    inverseEditor.setBuild(&ib);
    check(!inverseEditor.installInverse(2, 0, 5, 3), "an Inverse Image is refused on the prism's slot");
    // Installing resets the page, as in game (owner): Youga's Prophet loses all its points and its core talent.
    check(inverseEditor.installInverse(1, 0, 5, 1) && ib["talents"][1]["inverse"]["slot"] == nlohmann::json({5, 1}) &&
              ib["inverse_inventory"].empty(),
          "an Inverse Image installs on the clicked talent");
    check(ib["talents"][1]["nodes"].empty() && ib["talents"][1].value("core", nlohmann::json::array()).empty(),
          "installing an Inverse Image resets its page");
    auto cell = [&](int c, int r) -> QToolButton* {
        for (QToolButton* b : inverseEditor.findChildren<QToolButton*>())
            if (b->property("page").toInt() == 1 && b->property("col").toInt() == c && b->property("row").toInt() == r) return b;
        return nullptr;
    };
    // Shown at the Inverse Image's effect (owner): Legendary +50% (10% -> 15%), Micro +49% (+2 -> +3, 4% -> 6%,
    // +8 -> +12), untempered Medium -100% (0).
    const std::vector<std::tuple<int, int, QString>> reflected = {
        {0, 4, "+15% additional damage against Frozen enemies"}, {1, 4, "+0 to Max Frostbite Rating"},
        {2, 4, "+3 to Max Frostbite Rating"}, {0, 3, "+30% Frostbite Effect"}, {1, 3, "+0% Frostbite Effect"},
        {2, 3, "+6% Frostbite Effect"}, {1, 2, "+0% Intelligence"}, {2, 2, "+12 Intelligence"}};
    bool all = true;
    for (const auto& [c, r, text] : reflected) {
        QToolButton* b = cell(c, r);
        if (!b || b->isHidden() || !b->toolTip().contains(text)) {
            all = false;
            std::printf("    (%d, %d): %s\n", c, r, b ? qPrintable(b->toolTip()) : "no button");
        }
    }
    check(all, "the Prophet reflection lands in game order");
    check(cell(0, 2) && cell(0, 2)->isHidden(), "an empty source leaves its reflected cell empty");
    checkInverseLinks(game, data, ib);
    check(inverseEditor.removeInverse(1) && !ib["talents"][1].contains("inverse") && ib["inverse_inventory"].size() == 1,
          "the Inverse Image goes back to its inventory");
    check(inverseEditor.installInverse(1, 0, 5, 1), "and installs again");
    // Install Prism with no prism installed opens the inventory (it once aborted naming the installed one).
    ib["talents"][2].erase("prism");
    inverseEditor.setBuild(&ib);
    bool opened = false;
    QTimer::singleShot(200, [&] {
        if (QWidget* d = QApplication::activeModalWidget()) {
            opened = true;
            d->close();
        }
    });
    for (QPushButton* b : inverseEditor.findChildren<QPushButton*>())
        if (b->text() == "Install Prism" && b->property("page").isNull()) {
            b->click();
            break;
        }
    check(opened, "Install Prism opens with no prism installed");

    // A replacement core talent without a mutation (owner): it becomes the page's only core option and
    // takes the chosen core talent's place; with a mutation the page keeps its options, each gaining the line.
    nlohmann::json rb = readJson(dataDir / "builds" / "youga_ultimate_one.json");
    rb["talents"][2].erase("prism");
    rb["prism_inventory"] = {{{"name", "Ethereal Prism: Spell Ripple"}, {"rarity", "legendary"}, {"core", "Spell Ripple"},
                              {"core_replace", data.prisms["replacements"].value("Spell Ripple", nlohmann::json::array())}}};
    TalentEditor rippleEditor(game.boards, data.prisms);
    rippleEditor.setBuild(&rb);
    check(rippleEditor.installPrism(3, 0, 5, 1) && rb["talents"][3]["core"] == nlohmann::json{"Spell Ripple"},
          "Spell Ripple takes the place of Lich's core talent");
    auto cardsShown = [&] {   // the cards Lich's core picker shows
        int cards = -1;
        QTimer::singleShot(200, [&] {
            if (QWidget* d = QApplication::activeModalWidget()) {
                cards = 0;
                for (QFrame* f : d->findChildren<QFrame*>()) cards += f->objectName() == "card";
                d->close();
            }
        });
        if (auto* b = rippleEditor.findChild<QPushButton*>("core3_0")) b->click();
        return cards;
    };
    check(cardsShown() == 1, "the core picker offers only Spell Ripple");
    nlohmann::json& lichPrism = rb["talents"][3]["prism"];
    lichPrism.erase("core_replace");
    lichPrism.erase("core");
    lichPrism["core_add"] = {"+10% Spell Damage"};
    rb["talents"][3]["core"] = {"Off The Beaten Track"};
    rippleEditor.setBuild(&rb);
    check(cardsShown() > 1, "with a mutation the page keeps its core options");

    // Crafting (owner): a legendary prism never rolls a Haze-type base (one that adds to the core talent),
    // a rare one may; slot 3 offers only the mutation of the base's core talent.
    {
        PrismDialog craft(data.prisms, {{"rarity", "legendary"}, {"base_text", "Replaces the Core Talent on the God of Might/Goddess of Hunting/Goddess of Knowledge/God of War/Goddess of Deception/God of Machines Advanced Talent Panel with Spell Ripple"}});
        const auto boxes = craft.findChildren<QComboBox*>();
        auto items = [](QComboBox* box) {
            QStringList out;
            for (int i = 0; i < box->count(); ++i) out << box->itemData(i).toString() + " " + box->itemText(i);
            return out;
        };
        QComboBox *rarity = nullptr, *base = nullptr, *slot3 = nullptr;
        for (QComboBox* box : boxes) {
            const QString shown = items(box).join("\n");
            if (shown.contains("Rare (purple)")) rarity = box;
            else if (shown.contains("Replace core talent with")) base = box;
            else if (shown.contains("Mutated Core Talents")) slot3 = box;
        }
        check(rarity && base && slot3 && base->currentText().contains("Spell Ripple"), "the crafter restores a Spell Ripple base");
        if (const char* shot = env("TOB_PRISM_SHOT")) {   // tall, as when maximised: no gaps between rows
            if (slot3) slot3->setCurrentIndex(slot3->count() - 1);
            craft.resize(1000, 1400);
            craft.show();
            QApplication::processEvents();
            craft.grab().save(QString(shot).replace(".png", "_craft.png"));
        }
        if (rarity && base && slot3) {
            check(!items(base).join("\n").contains("Add to core talent"), "a legendary prism offers no Haze-type base");
            const QStringList mutations = items(slot3).filter("Mutated Core Talents");
            check(!mutations.isEmpty() && mutations.filter("[Spell Ripple]").size() == mutations.size(),
                  "slot 3 offers only Spell Ripple's mutations");
            rarity->setCurrentIndex(rarity->findData("rare"));
            check(items(base).join("\n").contains("Add to core talent") && base->currentText().contains("Spell Ripple"),
                  "a rare prism offers Haze-type bases and keeps Spell Ripple");
        }
    }
    if (const char* shot = env("TOB_PRISM_SHOT")) {
        inverseEditor.resize(1500, 1000);
        inverseEditor.showPage(1);
        inverseEditor.show();
        QApplication::processEvents();
        inverseEditor.grab().save(QString(shot).replace(".png", "_inverse.png"));
    }
}

// Talent panels: the Youga talents follow every rule and keep their DPS in the Talents tab.
void checkTalentPages(const Selftest& self) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const std::filesystem::path& dataDir = self.dataDir;
    const double before = self.yougaDps;
    nlohmann::json talentBuild = readJson(dataDir / "builds" / "youga_ultimate_one.json");
    const QStringList issues = TalentEditor::problems(talentBuild, game.boards);
    for (const QString& p : issues) std::cout << "    talent problem: " << p.toStdString() << "\n";
    check(issues.isEmpty(), "Youga talents follow the panel rules");
    checkNewBuildPicker(game, data);
    checkTalentHoverWaits(game, data, talentBuild);
    TalentEditor talents(game.boards, data.prisms);
    talents.setBuild(&talentBuild);
    {
        // The board scales with the window (owner): small windows keep 40 px talents (the game's proportions, owner
        // 2026-11-08), a 4K window fills up.
        TalentEditor sized(game.boards, data.prisms);
        sized.setBuild(&talentBuild);
        auto nodeAt = [&](int w, int h) {
            sized.resize(w, h);
            sized.show();
            for (int k = 0; k < 3; ++k) QApplication::processEvents();
            for (QToolButton* b : sized.findChildren<QToolButton*>())
                if (b->property("page").toInt() == 0) return b->width();
            return 0;
        };
        const int small = nodeAt(900, 600), large = nodeAt(3600, 2000);
        std::printf("    talent size: %d px at 900x600, %d px at 3600x2000\n", small, large);
        check(small >= 40 && small < 70 && large > 130, "the talent board scales with the window");
        // On a 1080p screen the page fits without scroll bars, whatever page is shown.
        bool scrolls = false;
        for (const QSize size : {QSize(1700, 900), QSize(1900, 980), QSize(1400, 800), QSize(1280, 700)}) {
            for (int page = 0; page < 4; ++page) {
                sized.showPage(page);
                const int n = nodeAt(size.width(), size.height());
                for (QScrollArea* area : sized.findChildren<QScrollArea*>())
                    if (area->verticalScrollBar()->isVisible() || area->horizontalScrollBar()->isVisible()) {
                        scrolls = true;
                        std::printf("    scroll bar at %dx%d on page %d (talents %d px, viewport %dx%d, page %dx%d)\n",
                                    size.width(), size.height(), page + 1, n, area->viewport()->width(),
                                    area->viewport()->height(), area->widget()->minimumSizeHint().width(),
                                    area->widget()->minimumSizeHint().height());
                    }
            }
        }
        sized.showPage(0);
        check(!scrolls, "no scroll bars on 1080p-sized windows");
        if (const char* shot = env("TOB_TALENT_SHOT")) {
            sized.grab().save(QString(shot).replace(".png", "_4k.png"));
            nodeAt(1500, 1000);
            sized.grab().save(QString(shot).replace(".png", "_mid.png"));
        }
        sized.hide();
    }
    checkTalentCards(self, talentBuild, talents);
    if (const char* shot = env("TOB_TALENT_SHOT")) {   // optional screenshots for a visual check
        talents.resize(1500, 1000);
        talents.show();
        QApplication::processEvents();
        talents.grab().save(shot);
        talents.showPage(3);
        QApplication::processEvents();
        talents.grab().save(QString(shot).replace(".png", "_lich.png"));
        talents.showPage(0);
        // The core talent cards: grab the dialog once it is up, then close it.
        QTimer::singleShot(300, [&] {
            if (QWidget* d = QApplication::activeModalWidget()) {
                d->grab().save(QString(shot).replace(".png", "_core.png"));
                d->close();
            }
        });
        for (QPushButton* b : talents.findChildren<QPushButton*>())
            if (b->isVisible() && b->text().endsWith("\n24")) {
                b->click();
                break;
            }
    }
    {   // A core talent needs its points on the page: refused on an empty page.
        nlohmann::json empty = {{"talents", {{{"board", "Goddess_of_Knowledge"}, {"slot", "main"}, {"core", nlohmann::json::array()},
                                              {"nodes", nlohmann::json::array()}}}}};
        TalentEditor picker(game.boards, data.prisms);
        picker.setBuild(&empty);
        std::string core;
        for (const auto& b : game.boards)
            if (b["slug"] == "Goddess_of_Knowledge")
                for (const auto& c : b["core_talents"])
                    if (core.empty() && c.value("required_points", 24) < 24) core = c.value("name", "");
        check(!core.empty() && !picker.setCore(0, 0, core) && empty["talents"][0]["core"].empty(),
              "a core talent is refused before the page has its points");
    }
    if (const char* dir = env("TOB_DARK_TALENT_SHOTS")) {
        // Optional dark-mode screenshots of every talent page, for showing the look: Myth's pages (her Haze
        // prism) with an Inverse Image added to the first profession page without a prism.
        QApplication::setStyle("Fusion");
        QPalette p;
        const QColor window(37, 37, 38), base(30, 30, 30), alternate(45, 45, 48), text(220, 220, 220);
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, alternate);
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, alternate);
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::Highlight, QColor(42, 130, 218));
        QApplication::setPalette(p);
        const QFont oldFont = QApplication::font();
        QApplication::setFont(QFont("Segoe UI", 9));
        nlohmann::json shown = readJson(dataDir / "builds" / "youga_myth_test.json");
        for (std::size_t i = 1; i < shown["talents"].size(); ++i)   // page 1 is the god page; the rest are professions
            if (auto& page = shown["talents"][i]; !page.contains("prism")) {
                page["inverse"] = {{"slot", {5, 2}}, {"micro", 50.0}, {"medium", 50.0}, {"legendary", 50.0}};
                break;
            }
        TalentEditor dark(game.boards, data.prisms);
        dark.setBuild(&shown);
        dark.resize(1600, 900);
        dark.show();
        for (int page = 0; page < static_cast<int>(shown["talents"].size()); ++page) {
            dark.showPage(page);
            QApplication::processEvents();
            dark.grab().save(QString("%1/talents_page%2.png").arg(dir).arg(page + 1));
        }
        dark.hide();
        PactEditor pact(data.pactspirits, data.fates);   // her three Pactspirits, Fates and plain nodes
        pact.setBuild(&shown);
        pact.resize(1600, 900);
        pact.show();
        QApplication::processEvents();
        pact.grab().save(QString("%1/pactspirits.png").arg(dir));
        pact.hide();
        {   // The app's hover feedback: a button, a dropdown and a tab drawn plain, hovered and pressed.
            HoverStyle hover;
            QPushButton button("Select");
            QComboBox combo;
            combo.addItem("Youga (Myth)");
            QTabBar tabs;
            tabs.addTab("Talents");
            tabs.addTab("Pactspirits");
            for (QWidget* w : std::initializer_list<QWidget*>{&button, &combo, &tabs}) {
                w->setStyle(&hover);
                w->resize(150, 30);
            }
            QImage sheet(3 * 170 + 10, 3 * 44 + 10, QImage::Format_ARGB32);
            sheet.fill(QColor(37, 37, 38));
            QPainter painter(&sheet);
            const QStyle::State plain = QStyle::State_Enabled, hovered = plain | QStyle::State_MouseOver,
                                pressed = hovered | QStyle::State_Sunken;
            const QStyle::State states[] = {plain, hovered, pressed};
            for (int c = 0; c < 3; ++c) {
                painter.save();
                painter.translate(10 + c * 170, 10);
                QStyleOptionButton b;
                b.initFrom(&button);
                b.rect = QRect(0, 0, 150, 30);
                b.text = button.text();
                b.state = states[c] | (c == 2 ? QStyle::State_Sunken : QStyle::State_Raised);
                hover.drawControl(QStyle::CE_PushButton, &b, &painter, &button);
                painter.translate(0, 44);
                QStyleOptionComboBox cb;
                cb.initFrom(&combo);
                cb.rect = QRect(0, 0, 150, 30);
                cb.currentText = combo.currentText();
                cb.state = states[c];
                hover.drawComplexControl(QStyle::CC_ComboBox, &cb, &painter, &combo);
                hover.drawControl(QStyle::CE_ComboBoxLabel, &cb, &painter, &combo);
                painter.translate(0, 44);
                QStyleOptionTab t;
                t.initFrom(&tabs);
                t.rect = QRect(0, 0, 110, 30);
                t.text = "Pactspirits";
                t.shape = QTabBar::RoundedNorth;
                t.state = states[c] & ~QStyle::State_Sunken;
                hover.drawControl(QStyle::CE_TabBarTab, &t, &painter, &tabs);
                painter.restore();
            }
            painter.end();
            sheet.save(QString("%1/hover.png").arg(dir));
        }
        QApplication::setPalette(QApplication::style()->standardPalette());
        QApplication::setFont(oldFont);
    }
    {   // As in game, taking a page below a core talent's points removes that core talent (owner): the Youga
        // god page has 24 points; taking back its last-column point drops the 24-point core, keeps the 12.
        nlohmann::json specced = readJson(dataDir / "builds" / "youga_ultimate_one.json");
        TalentEditor editor(game.boards, data.prisms);
        editor.setBuild(&specced);
        const auto coresBefore = specced["talents"][0]["core"];
        for (QToolButton* b : editor.findChildren<QToolButton*>())
            if (b->isVisibleTo(&editor) && b->text() == "+1 Spell Skill Level") {
                emit b->customContextMenuRequested(QPoint());
                break;
            }
        const auto coresAfter = specced["talents"][0]["core"];
        check(coresBefore.size() == 2 && coresAfter.size() == 1 && coresAfter[0] == coresBefore[0],
              "dropping below 24 points removes the 24-point core talent");
        // Pages open by character level, not by the page before (owner): nothing is broken.
        const QStringList left = TalentEditor::problems(specced, game.boards);
        for (const QString& p : left) std::cout << "    after dropping the core: " << p.toStdString() << "\n";
        check(left.isEmpty(), "and leaves no rule broken, the later pages included");
    }
    {   // Talent Pages open at character level 1, 26, 50 and 70 (owner); a build without a level is level 100.
        nlohmann::json leveled = readJson(dataDir / "builds" / "youga_ultimate_one.json");
        check(leveled.value("character_level", 0) == 97 && TalentEditor::problems(leveled, game.boards).isEmpty(),
              "the level 97 Youga build has all four pages");
        leveled["character_level"] = 40;
        const QStringList closed = TalentEditor::problems(leveled, game.boards).filter("opens at character level");
        check(closed == QStringList({"Talent Page 3 opens at character level 50 (level 40)",
                                     "Talent Page 4 opens at character level 70 (level 40)"}),
              "at level 40 pages 3 and 4 are closed");
        nlohmann::json low = {{"character_level", 40},
                              {"talents", {{{"board", "Goddess_of_Knowledge"}, {"slot", "main"}, {"core", nlohmann::json::array()},
                                            {"nodes", nlohmann::json::array()}}}}};
        TalentEditor gated(game.boards, data.prisms);
        gated.setBuild(&low);
        gated.showPage(2);
        auto* panelBox = gated.findChild<QComboBox*>("panel2");   // the page's panel list (picked from the selection page)
        if (panelBox && panelBox->findData("Warlock") < 0) panelBox = nullptr;
        if (panelBox) panelBox->setCurrentIndex(panelBox->findData("Warlock"));
        check(panelBox && low["talents"][2].value("board", "").empty(), "a panel on a closed page is refused");
        low.erase("character_level");
        check(TalentEditor::problems(low, game.boards).isEmpty(), "no level means level 100");
    }
    {   // Talent points: one per level from level 2 plus 16 (owner). The level 97 Youga build has 96 + 16 = 112 and
        // spends 112; at level 50 the same talents need level 97, a reminder that does not block editing.
        nlohmann::json pts = readJson(dataDir / "builds" / "youga_ultimate_one.json");
        pts["character_level"] = 75;
        check(TalentEditor::problems(pts, game.boards) ==
                  QStringList{"Level required: 112 talent points need character level 97 (level 75 gives 90)"},
              "spending past the level's points asks for a higher level");
        nlohmann::json first = {{"character_level", 1},
                                {"talents", {{{"board", "Goddess_of_Knowledge"}, {"slot", "main"}, {"core", nlohmann::json::array()},
                                              {"nodes", nlohmann::json::array()}}}}};
        TalentEditor levelOne(game.boards, data.prisms);
        levelOne.setBuild(&first);
        levelOne.show();
        QApplication::processEvents();
        for (int pass = 0; pass < 15; ++pass)   // click everything until later columns open too
            for (QToolButton* b : levelOne.findChildren<QToolButton*>())
                if (b->isVisible() && !b->text().isEmpty()) b->click();
        int spentAtOne = 0;
        for (const auto& n : first["talents"][0]["nodes"]) spentAtOne += n[2].get<int>();
        check(spentAtOne > 16, "a level 1 character can still spend past its 16 points");
        nlohmann::json over = pts;
        over["character_level"] = 100;
        over["talents"][3]["nodes"].push_back({6, 4, 1});   // pretend 4 more points elsewhere: 116 in all
        over["talents"][3]["nodes"].push_back({6, 4, 3});
        const QStringList capped = TalentEditor::problems(over, game.boards);
        check(std::any_of(capped.begin(), capped.end(), [](const QString& s) { return s.startsWith("Too many points: 116"); }),
              "more than 115 points is a rule break");
    }
    check(std::abs(tob::calculateMainSkillDps(tob::loadBuild(game, talentBuild)).dps - before) <= before * 1e-9,
          "same DPS after the Talents tab loads the build");
    {
        // Rules are enforced: clicking every talent of a fresh god page once leaves no rule broken, and the
        // talents whose column or prerequisite is not met stay empty.
        nlohmann::json fresh = {{"talents", {{{"board", "Goddess_of_Knowledge"}, {"slot", "god"}, {"core", nlohmann::json::array()},
                                              {"nodes", nlohmann::json::array()}}}}};
        TalentEditor clicker(game.boards, data.prisms);
        clicker.setBuild(&fresh);
        clicker.show();
        QApplication::processEvents();
        int clicked = 0;
        for (QToolButton* b : clicker.findChildren<QToolButton*>())
            if (b->isVisible() && !b->text().isEmpty()) {
                b->click();
                ++clicked;
            }
        const auto nodes = fresh["talents"][0]["nodes"];
        check(TalentEditor::problems(fresh, game.boards).isEmpty() && !nodes.empty() && static_cast<int>(nodes.size()) < clicked,
              "talent points that break a rule are refused");
    }
    checkPrismPoints(self, talentBuild);
    checkTalentPrisms(self);
    checkInverseImage(self);

    // Emptying the first column of the main god breaks the columns that depend on it.
    nlohmann::json broken = talentBuild;
    auto& nodes = broken["talents"][0]["nodes"];
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [](const nlohmann::json& n) { return n[0] == 0; }), nodes.end());
    check(!TalentEditor::problems(broken, game.boards).isEmpty(), "column requirement is enforced");
}

} // namespace

// A tree picked for an empty page lies where it stays: the page was measured without its hidden talents, so the tree came up
// too low (or too large, on a build with no tree yet) until the window was resized (owner, 2026-12-26).
void checkFirstPick(const Selftest& self) {
    nlohmann::json build = {{"character_level", 100}, {"talents", nlohmann::json::array()}};
    TalentEditor editor(self.game.boards, self.data.prisms);
    editor.setBuild(&build);
    editor.resize(1500, 1000);
    editor.show();
    QApplication::processEvents();
    auto places = [&](int page) {   // where the page's talents are, on the tab
        std::vector<QRect> out;
        for (QAbstractButton* b : editor.findChildren<QAbstractButton*>())
            if (b->property("page").isValid() && b->property("page").toInt() == page && b->property("col").isValid() && b->isVisible())
                out.push_back({b->mapTo(&editor, QPoint()), b->size()});
        return out;
    };
    const char* trees[] = {"Goddess_of_Hunting", "Druid", "Ranger", "Warrior"};
    bool still = true;
    for (int page = 0; page < 4; ++page) {
        if (page)   // an empty page's entry opens the panel selection
            for (QPushButton* tab : editor.findChildren<QPushButton*>())
                if (tab->isCheckable() && tab->text().contains(QString("Talent Page %1").arg(page + 1))) tab->click();
        QApplication::processEvents();
        auto* pick = editor.findChild<QToolButton*>(QString("pick_") + trees[page]);
        if (pick) pick->click();
        QApplication::processEvents();
        const std::vector<QRect> first = places(page);
        if (const char* shot = env("TOB_TALENT_SHOT")) editor.grab().save(QString(shot).replace(".png", QString("_first_pick%1.png").arg(page + 1)));
        editor.resize(1400, 900);
        QApplication::processEvents();
        editor.resize(1500, 1000);
        QApplication::processEvents();
        if (first.empty() || first != places(page)) {
            still = false;
            std::cout << "    page " << page + 1 << ": " << first.size() << " talents, the first at y " << (first.empty() ? -1 : first[0].y())
                      << ", " << (places(page).empty() ? -1 : places(page)[0].y()) << " once resized\n";
        }
    }
    check(still, "a tree picked for an empty talent page lies where it stays");
}

void selftestTalents(const Selftest& self) {
    checkPicture(!boardImage("God_of_Might").isNull() && !coreTalentImage("God_of_Might", "Elimination").isNull() &&
                     !talentImage("God_of_Might", 2, 0).isNull(),
                 "talent pages, core talents and talents have their pictures");
    checkTalentTooltips(self);
    checkTalentPages(self);
    checkFirstPick(self);
}
