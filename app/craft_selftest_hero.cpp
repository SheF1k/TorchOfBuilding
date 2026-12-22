// The Crafter self-check, area "hero" (craft_selftest.h).
// The Hero tab: traits, Hero Memories and their base stats, Memory Revival, the board layouts.
#include "craft_selftest.h"

#include "Effects.h"
#include "HeroBoard.h"
#include "HeroEditor.h"
#include "SkillCard.h"

#include "tob/Build.h"
#include "tob/SkillDps.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>

#include <cmath>
#include <functional>
#include <iostream>
#include <map>
#include <set>

namespace {

// A Hero Memory's scaled values: a reduced slot's rounding, and Memory Revival's base affix boost.
void checkMemoryScaling() {
    // Reduced values round to whole numbers (owner's Memory of Progress at -60%).
    check(HeroEditor::scaledAffix("+104% Spell Critical Strike Rating", {}, 0.4) == "+42% Spell Critical Strike Rating" &&
              HeroEditor::scaledAffix("+(36–44)% Spell Critical Strike Damage", {44}, 0.4) == "+18% Spell Critical Strike Damage" &&
              HeroEditor::baseStatValue("+30% Movement Speed", 4, 50) * 0.4 == 12,
          "a reduced memory's values round to whole numbers");
    // Revival's base affix boost by rarity (owner, 2026-11-20): +60% Ultimate, +30% Epic and below.
    check(HeroEditor::revivalBoost(4) == 1.6 && HeroEditor::revivalBoost(3) == 1.3 && HeroEditor::revivalBoost(2) == 1.3 &&
              HeroEditor::revivalBoost(0) == 1.3,
          "Memory Revival: +60% Ultimate, +30% Epic and below base affix");
}

// Hero Memory base stats against the owner's in-game readings, from tli-dps-calc's table (memory_base_stats.json) and
// from the curve the Hero tab falls back on without it; then a value only the table has.
void checkBaseStats(const nlohmann::json& table) {
    struct Reading { const char* stat; int rarity; int level; double value; };
    for (const bool withTable : {true, false}) {
        HeroEditor::setBaseStatTable(withTable ? table : nlohmann::json::object());
        const std::string from = withTable ? " (table)" : " (curve)";
        for (const Reading& r : {Reading{"+90 Intelligence", 4, 50, 110}, Reading{"+90 Intelligence", 4, 21, 67},
                                 Reading{"+90 Intelligence", 4, 10, 50}, Reading{"+90 Intelligence", 4, 1, 37},
                                 Reading{"+90 Intelligence", 3, 20, 59}, Reading{"+90 Intelligence", 3, 40, 90},
                                 Reading{"+90 Intelligence", 2, 12, 41}, Reading{"+90 Intelligence", 2, 30, 70},
                                 Reading{"+90 Intelligence", 1, 1, 17}, Reading{"+90 Intelligence", 1, 20, 50},
                                 Reading{"+90 Intelligence", 0, 5, 19}, Reading{"+90 Intelligence", 0, 10, 30},
                                 Reading{"+330 Max Life", 4, 50, 403}, Reading{"+525 Max Energy Shield", 4, 50, 642},
                                 Reading{"+180 Max Mana", 4, 50, 220}, Reading{"+4320 Armor", 4, 50, 5280},
                                 Reading{"+36% Cast Speed", 4, 50, 44}, Reading{"+30% Movement Speed", 4, 50, 30},
                                 Reading{"+30% Movement Speed", 3, 40, 25}, Reading{"+90% damage", 4, 50, 132},
                                 Reading{"+90% damage", 3, 40, 108}, Reading{"+90% Minion Damage", 4, 50, 132}}) {
            const double v = HeroEditor::baseStatValue(r.stat, r.rarity, r.level);
            check(v == r.value, std::string(r.stat) + " rarity " + std::to_string(r.rarity) + " level " +
                                    std::to_string(r.level) + " = " + std::to_string(static_cast<int>(v)) + from);
        }
    }
    HeroEditor::setBaseStatTable(table);
    // The curve reads 371 here; tli-dps-calc's table has 370.
    check(HeroEditor::baseStatValue("+330 Max Life", 4, 44) == 370, "Ultimate Max Life at level 44 = 370 (table)");
}

// "[+1 Max Youga Count in the Universe]" (owner, 2026-11-10): with the three picks made, a fourth trait reachable
// from them, at level 5 (tied to no memory). `youga` has its three picks; `picked` is its node count.
void checkFourthTrait(const tob::GameData& game, const CraftData& data, const nlohmann::json& youga, std::size_t picked) {
    nlohmann::json four = youga;
    HeroEditor fourth(game.traits, data.crafting);
    fourth.setSkills(game.skills);
    fourth.setBuild(&four);
    auto levelOf = [&](const std::string& name) {
        for (const auto& n : four["traits"]["nodes"])
            if (n.value("name", "") == name) return n.value("level", 0);
        return 0;
    };
    check(!fourth.clickTrait("I Hold All in My Grasp") && levelOf("I Hold All in My Grasp") == 0,
          "no fourth trait without the revival line");
    auto* revival = fourth.findChild<QComboBox*>("revival1");
    const int at = revival ? revival->findText("[+1 Max Youga Count in the Universe]", Qt::MatchStartsWith) : -1;
    check(at > 0, "the fourth-trait revival line is listed for The Ultimate One");
    if (at > 0) revival->setCurrentIndex(at);
    check(!fourth.clickTrait("I Will Hunt You Down") && levelOf("I Will Hunt You Down") == 0,
          "a node not reachable from the picks cannot be the fourth trait");
    check(fourth.clickTrait("I Hold All in My Grasp") && levelOf("I Hold All in My Grasp") == 5 &&
              four["traits"]["nodes"].size() == picked + 1,
          "the fourth trait is added at level 5");
    if (auto* board = fourth.findChild<TraitBoard*>()) {   // with the revival's half moon by it, as in game
        bool moon = false, others = false;
        for (const BoardNode& n : board->nodes())
            if (n.kind == BoardNode::Trait) (n.name == "I Hold All in My Grasp" ? moon : others) |= n.revived;
        check(moon && !others, "the fourth trait carries the Memory Revival half moon");
    }
    check(!fourth.clickTrait("I Will Hunt You Down"), "only one fourth trait");
    fourth.clickTrait("I Need Not Lift a Finger");
    check(levelOf("I Hold All in My Grasp") == 0, "the fourth trait goes when the three picks are no longer made");
}

// The Ultimate One's tree as the game lays it out (owner's screenshot, 2026-11-10; hero_tree_layouts_owner.json): I Meet
// the Selves left of the base with its two traits above and below it on curves, I Arrive Alongside Destiny up right, I
// Hold All in My Grasp down right, and I Will Hunt You Down's two traits on the far corners.
void checkTopAndBottomLayouts(HeroEditor& page, nlohmann::json& youga);
void checkUltimateOneLayout(HeroEditor& page, nlohmann::json& youga) {
    if (auto* board = page.findChild<TraitBoard*>()) {
        std::map<QString, QPointF> at;
        for (const BoardNode& n : board->nodes()) at[n.name] = n.at;
        const QPointF base = at["I Am the Ultimate One"];
        int bent = 0;
        for (const BoardLink& l : board->links()) bent += l.bent ? 1 : 0;
        check(at["I Meet the Selves"].x() < base.x() - 150 && at["I Am the Measure of All Time"].y() < base.y() - 150 &&
                  at["I Need Not Lift a Finger"].y() > base.y() + 50 && at["I Arrive Alongside Destiny"].x() > base.x() &&
                  at["I Arrive Alongside Destiny"].y() < base.y() && at["I Hold All in My Grasp"].y() > base.y() &&
                  at["I Come to Claim My Due"].x() > base.x() + 150 && at["I See No Doomsday Today"].x() < base.x() - 150 &&
                  bent == 4,
              "The Ultimate One's tree is laid out as in game, with its four curved links");
    }
    checkTopAndBottomLayouts(page, youga);
}

// Dance of the Deep (base at the top) and Wisdom of The Gods (base at the bottom, a smaller shot) as the game lays them
// out (owner's screenshots, 2026-11-11): every trait inside the board above the memories, the base where the game has it.
void checkTopAndBottomLayouts(HeroEditor& page, nlohmann::json& youga) {
    nlohmann::json build = youga;
    struct Tree { const char* slug; const char* hero; const char* base; const char* below; bool baseOnTop; int bent; };
    for (const Tree& t : {Tree{"Dance_of_the_Deep", "Tide Whisper|Selena", "Dance of the Deep", "Lonely Ensemble", true, 0},
                          Tree{"Wisdom_of_The_Gods", "Oracle | Thea", "Wisdom of The Gods", "Prophecy of Purity", false, 7}}) {
        build["hero"] = t.hero;
        build["traits"] = {{"tree", t.slug}, {"nodes", nlohmann::json::array()}};
        page.setBuild(&build);
        auto* board = page.findChild<TraitBoard*>();
        if (!board) continue;
        std::map<QString, QPointF> at;
        bool inside = true;
        for (const BoardNode& n : board->nodes()) {
            if (n.kind != BoardNode::Trait) continue;
            at[n.name] = n.at;
            inside = inside && n.at.x() > 40 && n.at.x() < 960 && n.at.y() > 30 && n.at.y() < 450;
        }
        int bent = 0;
        for (const BoardLink& l : board->links()) bent += l.bent ? 1 : 0;
        const bool baseRight = t.baseOnTop ? at[t.base].y() < at[t.below].y() : at[t.base].y() > at[t.below].y();
        check(at.size() == 9 && inside && baseRight && bent == t.bent,
              std::string(t.slug) + ": laid out as in game, inside the board");
        if (const char* shots = env("TOB_HERO_PAGE_SHOT")) {   // as main's Hero page shots
            page.show();
            QApplication::processEvents();
            page.grab().save(QDir(shots).filePath(QString("hero_%1.png").arg(t.slug)));
        }
    }
    page.setBuild(&youga);   // back to the build the checks after this one read
}

// Youga's nodes put their skills in Active slots (tlidb hovers): Spacetime Dictator Stasis Vault in the second, Spacetime
// Conqueror Supreme Descent in the third, Spacetime Overlord Selves of All Realms in the fourth; locked while picked,
// gone when not. A slot that already held the skill keeps its supports.
void checkYougaSlotSkills(const tob::GameData& game, const nlohmann::json& youga) {
    nlohmann::json b = youga;
    const nlohmann::json selvesBefore = b["skills"]["active"][3];
    SkillsEditor::applyTraitSupports(b, game.skills, game.traits);
    const auto& active = b["skills"]["active"];
    check(active[3].value("name", "") == "Selves of All Realms" && active[3].value("trait", false) &&
              active[3]["supports"] == selvesBefore.value("supports", nlohmann::json()),
          "Spacetime Overlord: Selves of All Realms in the fourth slot, its supports kept");
    b["traits"]["nodes"].push_back({{"name", "I Hold All in My Grasp"}, {"level", 5}});
    b["traits"]["nodes"].push_back({{"name", "I Arrive Alongside Destiny"}, {"level", 5}});
    check(SkillsEditor::applyTraitSupports(b, game.skills, game.traits) && b["skills"]["active"][1].value("name", "") == "Stasis Vault" &&
              b["skills"]["active"][2].value("name", "") == "Supreme Descent" && b["skills"]["active"][1].value("trait", false),
          "Spacetime Dictator and Conqueror place Stasis Vault and Supreme Descent");
    b["traits"]["nodes"].erase(b["traits"]["nodes"].size() - 1);
    SkillsEditor::applyTraitSupports(b, game.skills, game.traits);
    check(b["skills"]["active"][2].is_null() && b["skills"]["active"][1].value("name", "") == "Stasis Vault",
          "unpicking I Arrive Alongside Destiny takes Supreme Descent out");
}

// One memory slot open at a time (owner, 2026-11-11): clicking another slot closes the open slot's inventory and its
// Enhancing window.
void checkOneMemorySlotOpen(HeroEditor& page) {
    auto* board = page.findChild<TraitBoard*>();
    std::vector<int> memorySlots;
    for (int k = 0; board && k < static_cast<int>(board->nodes().size()); ++k)
        if (board->nodes()[k].kind == BoardNode::Memory) memorySlots.push_back(k);
    bool one = false;
    if (memorySlots.size() >= 2) {
        const int first = board->nodes()[memorySlots[0]].tier, second = board->nodes()[memorySlots[1]].tier;
        emit board->clicked(memorySlots[0]);
        QDialog* enhance = page.enhancingDialog(first);
        enhance->show();
        const bool opened = page.memoryInventoryDialog(first)->isVisible();
        emit board->clicked(memorySlots[1]);
        QApplication::processEvents();
        one = opened && !page.memoryInventoryDialog(first)->isVisible() && !enhance->isVisible() &&
              page.memoryInventoryDialog(second)->isVisible();
        page.memoryInventoryDialog(second)->close();
    }
    check(one, "opening a memory slot closes the other slot's inventory and Enhancing window");
}

// Each trait tree's shorthand (hero_shorthand_owner.json, owner 2026-12-04) on the Hero page: every tree has one, the
// owner's table as given (Gemma's runs against the game's ids, Bing not tlidb's Pin, Sage SA1), and Change Hero's tiles
// and the page's tree name show it before the name.
void checkHeroShorthand(HeroEditor& page, const nlohmann::json& traits, const nlohmann::json& crafting) {
    const nlohmann::json table = crafting.value("hero_shorthand_owner", nlohmann::json::object()).value("traits", nlohmann::json::object());
    std::vector<std::string> missing;
    for (const auto& t : traits)
        if (table.value(t.value("slug", ""), "").empty()) missing.push_back(t.value("slug", ""));
    check(!traits.empty() && missing.empty(), "every hero trait tree has a shorthand" +
                                                  (missing.empty() ? std::string() : ": " + missing.front() + " has none"));
    const std::map<std::string, std::string> owner = {
        {"Anger", "R1"}, {"Unsullied_Blade", "RO2"}, {"High_Court_Chariot", "RO1"}, {"Ice-Fire_Fusion", "G1"}, {"Frostbitten_Heart", "G2"},
        {"Flame_of_Pleasure", "G3"}, {"Blast_Nova", "B1"}, {"Creative_Genius", "B2"}, {"The_Ultimate_One", "Y3"},
        {"Vigilant_Breeze", "I2"}, {"Dance_of_the_Deep", "S2"}, {"Licorice_Note", "SA1"}, {"Zealot_of_War", "C3"}};
    bool same = true;
    for (const auto& [slug, shorthand] : owner) same = same && table.value(slug, "") == shorthand;
    check(same, "hero trait shorthands match the owner's table (Y3, G1 Ice-Fire Fusion, B1, SA1)");
    const QString youga = QString("Y3 ") + QChar(0x00B7) + " The Ultimate One";
    QDialog* change = page.changeHeroDialog();
    bool tile = false;
    for (ItemTile* t : change->findChildren<ItemTile*>()) tile = tile || (t->toolTip().endsWith(": " + youga) && t->caption() == "Y3");
    QStringList gemma;
    for (ItemTile* t : change->findChildren<ItemTile*>())
        if (t->caption().startsWith('G')) gemma << t->caption();
    check(gemma == QStringList({"G1", "G2", "G3"}), "Change Hero lists Gemma's trees G1, G2, G3");
    std::set<QRgb> tints;
    for (ItemTile* t : change->findChildren<ItemTile*>()) tints.insert(t->tint().isValid() ? t->tint().rgb() : 0);
    check(!tints.contains(0) && tints.size() > 5, "Change Hero's portraits take their trees' page colours");
    if (const char* shots = env("TOB_HERO_PAGE_SHOT")) {
        change->show();
        QApplication::processEvents();
        change->grab().save(QDir(shots).filePath("hero_change_hero.png"));
        change->hide();
    }
    change->deleteLater();
    const QLabel* name = nullptr;
    for (QLabel* l : page.findChildren<QLabel*>()) name = l->text() == youga ? l : name;
    check(page.treeTitle("The_Ultimate_One") == youga && page.treeTitle("No_Such_Tree") == "No Such Tree" && tile && name,
          "the Hero page shows a tree's shorthand (alone under Change Hero's portraits, before the page's tree name)");
}

// The Ultimate One's tree on the Hero page: unpicking a trait takes off the ones that hang on it and picking them again
// gives the same build; then the revival's fourth trait, and the trees' shorthands.
void checkTraitBranches(HeroEditor& page, nlohmann::json& youga, const tob::GameData& game, const CraftData& data) {
    const nlohmann::json nodes = youga["traits"]["nodes"];
    page.clickTrait("I Meet the Selves");
    bool hanging = false;
    for (const auto& n : youga["traits"]["nodes"]) hanging = hanging || n.value("name", "") == "I Need Not Lift a Finger";
    const bool locked = page.boardTraits().contains("I Need Not Lift a Finger|locked");
    page.clickTrait("I Meet the Selves");
    page.clickTrait("I Am the Measure of All Time");
    page.clickTrait("I Need Not Lift a Finger");
    check(!hanging && locked && youga["traits"]["nodes"] == nodes, "a tree trait's branch comes off with it and goes back on");
    checkFourthTrait(game, data, youga, nodes.size());
    checkYougaSlotSkills(game, youga);
    checkOneMemorySlotOpen(page);
    checkHeroShorthand(page, game.traits, data.crafting);
}

// The text of the trait card on screen, once its DPS has been worked out (or after 10 s without it).
QStringList shownTraitCard(HeroEditor& page, const QString& name) {
    page.showTraitCardAt(name, QRect(100, 100, 40, 40));
    QStringList out;
    QElapsedTimer timer;
    timer.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        out.clear();
        for (QWidget* w : QApplication::allWidgets())
            if (w->objectName() == "heroCard" && w->isVisible())
                for (const QLabel* l : w->findChildren<QLabel*>())
                    if (!l->text().isEmpty()) out << l->text();
    } while (timer.elapsed() < 10000 && out.filter(" DPS").isEmpty());
    page.hideHoverCard();
    return out;
}

// The trait hovers as shown, on the first hover of each trait (its DPS comes after the card is up): with the build's
// Hero Memories worn and with none.
void checkTraitCards(HeroEditor& page, nlohmann::json& build, const std::function<double(const nlohmann::json&)>& dpsOf) {
    const nlohmann::json before = build;
    page.setDpsFunction(dpsOf);
    for (const bool worn : {true, false}) {
        build = before;
        if (!worn)
            for (const char* key : {"hero_memories", "memory_inventory", "memory_equipped"}) build.erase(key);
        page.setBuild(&build);
        for (const auto& n : nlohmann::json(build["traits"]["nodes"])) {
            const QString name = QString::fromStdString(n.value("name", ""));
            const QStringList card = shownTraitCard(page, name);
            check(card.contains(name) && card.filter(" DPS").size() == 1,
                  name.toStdString() + (worn ? ": its hover shows its DPS, memories worn" : ": its hover shows its DPS, no memory worn") +
                      " [" + card.join(" / ").left(90).toStdString() + "]");
        }
    }
    build = before;
    page.setBuild(&build);
}

// Reset All leaves the base trait; a click on the base trait switches it off (its lines stop counting) and back on (the
// field goes), each one change (one Undo step).
void checkResetAndBaseTrait(HeroEditor& page, nlohmann::json& youga, const std::function<double(const nlohmann::json&)>& dpsOf) {
    checkTraitCards(page, youga, dpsOf);
    {   // A pick's hover: the DPS as if the build did not have it, as unpicking it on the board (its branch goes too).
        const QString pick = QString::fromStdString(youga["traits"]["picks"][0].get<std::string>());
        const QString hover = page.traitDpsText(pick);
        const nlohmann::json before = youga;
        page.clickTrait(pick);
        const QString want = "Removing this trait: " + dpsPercent(dpsOf(youga) / dpsOf(before) - 1.0) + " DPS";
        youga = before;
        page.setBuild(&youga);
        check(hover == want, "a picked trait's hover shows the build as if it did not have it: " + hover.toStdString());
    }
    page.resetTraits();
    check(youga["traits"]["nodes"].size() == 1 && page.boardTraits().filter("|picked").size() == 1, "Reset All leaves the base trait");
    const QString baseHover = page.traitDpsText(QString::fromStdString(youga["traits"]["nodes"][0].value("name", "")));
    const double on = dpsOf(youga);
    int changes = 0;
    auto counter = QObject::connect(&page, &HeroEditor::changed, [&changes] { ++changes; });
    page.toggleBaseTrait();
    const double off = dpsOf(youga);
    check(youga["traits"].value("base_off", false) && page.baseTraitOff() && page.boardTraits().filter("|picked").isEmpty() && off < on &&
              changes == 1,
          "switching the base trait off drops its part of the DPS, in one change");
    // The base trait's hover is the same change as switching it off.
    check(baseHover == "Switching off this trait: " + dpsPercent(off / on - 1.0) + " DPS",
          "the base trait's hover shows what switching it off changes: " + baseHover.toStdString());
    check(page.traitDpsText(QString::fromStdString(youga["traits"]["nodes"][0].value("name", ""))).isEmpty(),
          "no DPS hover while the base trait is off");
    page.toggleBaseTrait();
    QObject::disconnect(counter);
    check(!youga["traits"].contains("base_off") && std::abs(dpsOf(youga) - on) <= on * 1e-9 && changes == 2,
          "switching it back on restores the DPS and drops the field");
}

// Memory Revival (owner): one revived memory per build; a Base Trait slot line opens a 4th memory of the
// line's type and rarity limit, with base stat and random affixes reduced by its %.
void checkMemoryRevival(const Selftest& self, HeroEditor& hero, nlohmann::json& heroBuild, const nlohmann::json& nodesBefore) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const auto rare = HeroEditor::baseSlotOf("Base Traits now have Base Trait slots that can be installed with a Rare or "
                                             "lower Discipline Memory. Base Stats and the value of Random Affixes of the "
                                             "Memory installed in this slot: -32%");
    check(rare.open && rare.type == 1 && rare.maxRarity == 2 && std::abs(rare.factor - 0.68) < 1e-9,
          "Rare Discipline base slot at 68%");
    checkMemoryScaling();
    check(!HeroEditor::baseSlotOf("+(144–150) Critical Strike Rating against Frostbitten enemies").open,
          "an ordinary revival line opens no slot");
    check(HeroEditor::revivalModLines("[Telepathy Expert] When Spacetime Illusion consumes Spell Burst, it also attempts to "
                                      "consume Spell Burst for Youga | -20% additional Spell Burst Hit Damage | Hero Trait "
                                      "Exclusive: Spacetime Witness Youga | Spacetime Illusion") ==
              QStringList({"When Spacetime Illusion consumes Spell Burst, it also attempts to consume Spell Burst for Youga",
                           "-20% additional Spell Burst Hit Damage"}),
          "special revival line: name and exclusivity dropped, both halves kept");

    std::vector<QComboBox*> revivals;
    for (int i = 0; i < 3; ++i)
        if (auto* box = hero.findChild<QComboBox*>(QString("revival%1").arg(i));
            box && box->findText("Artificial Moon: Origin", Qt::MatchStartsWith) >= 0)
            revivals.push_back(box);
    check(revivals.size() == 3, "a revival choice on each of the three memories");
    if (!revivals.empty()) {
        // One entry per affix, its tiers in a second box; base slot lines read as such.
        QComboBox* box = revivals[0];
        check(box->findText("Base trait slot: Rare or lower Discipline Memory, base stat and random affixes reduced 30-35%") > 0,
              "base slot revival listed by what it opens");
        check(box->findText("+X Critical Strike Rating against Frostbitten enemies") > 0 &&
                  box->findText("+(144–150) Critical Strike Rating against Frostbitten enemies") < 0,
              "an affix's tiers share one entry");
        check(box->isEditable(), "the revival list is searchable");
        box->setCurrentIndex(box->findText("+X Critical Strike Rating against Frostbitten enemies"));
        auto* tier = hero.findChild<QComboBox*>("revivalTier0");
        check(tier && tier->count() == 3 && tier->itemText(0) == "144–150", "three tiers, best first, by value");
        check(heroBuild["hero_memories"][0]["revival"].value("text", "") ==
                  "+(144–150) Critical Strike Rating against Frostbitten enemies",
              "choosing an affix takes its best tier");
        if (tier) tier->setCurrentIndex(2);
        check(heroBuild["hero_memories"][0]["revival"].value("text", "") ==
                  "+(68–75) Critical Strike Rating against Frostbitten enemies",
              "the tier box changes the line");
        box->setCurrentIndex(0);
        check(!heroBuild["hero_memories"][0].contains("revival"), "(none) clears the revival");
        check(box->findText("[Approaching Nightfall] -X% additional Ailment Duration. Additionally settles X% of the "
                            "remaining total Damage Over Time when Reaping, then removes all Damage Over Time acting on "
                            "the target") > 0,
              "a full stop is not taken for a number");

        // A memory affix saved under the old family key (sign swallowed) still loads.
        nlohmann::json legacy = heroBuild;
        legacy["hero_memories"][1]["memory"] = {
            {"rarity", 4}, {"level", 50}, {"base", 0},
            {"fixed", {{{"family", "Immune to Ignite Damage | #% Ignite Effect received"}, {"tier", "1"}, {"values", nlohmann::json::array()}}}},
            {"random", nlohmann::json::array()}};
        HeroEditor legacyHero(game.traits, data.crafting);
        legacyHero.setBuild(&legacy);
        bool found = false;
        for (QComboBox* b : legacyHero.findChildren<QComboBox*>())
            if (b->currentData().toString() == "Immune to Ignite Damage | -#% Ignite Effect received") found = true;
        check(found, "an affix saved under the old family key still loads");
        if (const char* shot = env("TOB_HERO_SHOT")) {   // optional screenshot for a visual check
            box->setCurrentIndex(box->findText("[Approaching Nightfall]", Qt::MatchStartsWith));
            hero.resize(1300, 900);
            hero.show();
            QApplication::processEvents();
            hero.grab().save(shot);
            hero.hide();
            box->setCurrentIndex(0);
        }
    }
    bool othersHidden = true, ownShown = true;
    for (QComboBox* box : revivals) {
        if (box->findText("[Hero's Resourcefulness]", Qt::MatchStartsWith) >= 0) othersHidden = false;
        if (box->findText("[Telepathy Expert]", Qt::MatchStartsWith) >= 0) ownShown = false;   // Spacetime Illusion only
    }
    check(othersHidden && ownShown, "exclusive revival lines only for their own trait tree");
    if (revivals.size() == 3) {
        QComboBox* originRevival = revivals[0];
        originRevival->setCurrentIndex(originRevival->findText("Artificial Moon: Origin", Qt::MatchStartsWith));
        const auto& memories = heroBuild["hero_memories"];
        check(memories.size() == 4 && memories[3].value("slot", "") == "Base" &&
                  memories[3].value("name", "") == "Memory of Origin",
              "Artificial Moon: Origin opens an Origin base trait memory");
        check(memories[3]["lines"].size() >= 1 && memories[3]["lines"][0] == "+15 Strength",
              "base stat at 40%, rounded (Ultimate level 1: 37 Strength -> 14.8 -> 15)");
        check(std::find(memories[0]["lines"].begin(), memories[0]["lines"].end(),
                        "Base Traits gain additional affixes upon reaching max level") != memories[0]["lines"].end(),
              "the revival line is part of the revived memory's lines");
        // Another memory can be revived too (owner, 2026-10-31: kept in the inventory); wearing two is what is blocked.
        check(revivals[1]->isEnabled() && revivals[2]->isEnabled(), "other memories can be revived as well");
        check(heroBuild["traits"]["nodes"][0].value("level", 0) == 1, "level 1 memory: base trait level 1");

        // An Ultimate level 50 memory with +2 Hero Trait Level takes the base trait to level 5, which
        // brings its Artificial Moon affixes.
        heroBuild["hero_memories"][3]["memory"]["level"] = 50;
        heroBuild["hero_memories"][3]["lines"].push_back("+2 to Hero Trait Level");
        hero.setBuild(&heroBuild);
        check(heroBuild["traits"]["nodes"][0].value("level", 0) == 5, "base trait level 5");
        bool moon = false;
        for (const auto& l : tob::loadBuild(game, heroBuild).lines)
            if (l.line == "+20% additional Clockwork Core Damage for every +1 to Max Sentry Quantity") moon = true;
        check(moon, "Artificial Moon affixes apply at base trait level 5");
        // A random affix there shows its reduced value under the slider, as its saved line has it (Mia's 44 -> 18).
        heroBuild["hero_memories"][3]["memory"]["random"] =
            nlohmann::json::array({{{"family", "+#% Spell Critical Strike Damage"}, {"tier", "1"}, {"values", {44.0}}}});
        hero.setBuild(&heroBuild);
        // The roll box that shows the reduced line shows no unreduced one.
        bool reducedShown = false, rolledShown = false;
        for (RollEditor* roll : hero.findChildren<RollEditor*>()) {
            bool reduced = false, rolled = false;
            for (QLabel* label : roll->findChildren<QLabel*>()) {
                reduced = reduced || label->text() == "+18% Spell Critical Strike Damage";
                rolled = rolled || label->text() == "+44% Spell Critical Strike Damage";
            }
            reducedShown = reducedShown || reduced;
            rolledShown = rolledShown || (reduced && rolled);
        }
        check(reducedShown && !rolledShown,
              "a base slot memory's random affix shows its reduced value");

        originRevival->setCurrentIndex(0);
        check(heroBuild["hero_memories"].size() == 3 && heroBuild["traits"]["nodes"][0].value("level", 0) == 1 &&
                  revivals[1]->isEnabled(),
              "removing the revival closes the base slot");
        check(heroBuild["traits"]["nodes"] == nodesBefore, "trait nodes back to the original");
    }
}

// The Hero tab on an older build; Memory Revival, and an Ultimate memory's affix tiers, on the same build.
void checkHeroTab(const Selftest& self) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const std::filesystem::path& dataDir = self.dataDir;
    const double before = self.yougaDps;
    checkBaseStats(data.crafting["memory_base_stats"]);

    // The Hero tab keeps an older build's traits and memories (custom lines, trait level 3).
    nlohmann::json heroBuild = readJson(dataDir / "builds" / "youga_ultimate_one.json");
    const nlohmann::json nodesBefore = heroBuild["traits"]["nodes"];
    HeroEditor hero(game.traits, data.crafting);
    hero.setBuild(&heroBuild);
    check(heroBuild["traits"]["nodes"] == nodesBefore, "trait nodes and levels unchanged");
    // Base stats are listed by name only; their value comes from rarity and level.
    QStringList baseNames;
    for (QComboBox* box : hero.findChildren<QComboBox*>())
        for (int i = 0; i < box->count(); ++i)
            if (box->itemData(i).toString() == "+330 Max Life") baseNames << box->itemText(i);
    check(!baseNames.isEmpty() && baseNames.front() == "Max Life", "base stat listed as \"Max Life\"");
    check(std::abs(tob::calculateMainSkillDps(tob::loadBuild(game, heroBuild)).dps - before) <= before * 1e-9,
          "same DPS after the Hero tab loads the build");
    checkMemoryRevival(self, hero, heroBuild, nodesBefore);

    // An Ultimate memory offers every tier down to T0 for its random affixes.
    heroBuild["hero_memories"][0]["memory"] = {{"rarity", 4}, {"level", 50}, {"base", 2},
                                               {"fixed", nlohmann::json::array()},
                                               {"random", {{{"family", "+#% Skill Area"}, {"tier", "0"}, {"values", {45}}}}}};
    hero.setBuild(&heroBuild);
    QStringList tierLists;
    for (QComboBox* box : hero.findChildren<QComboBox*>()) {
        QStringList items;
        for (int i = 0; i < box->count(); ++i) items << box->itemText(i);
        if (items.contains("T1") || items.contains("T0")) tierLists << items.join(",");
    }
    std::cout << "tier lists: " << tierLists.join(" | ").toStdString() << "\n";
    check(std::any_of(tierLists.begin(), tierLists.end(), [](const QString& s) { return s.startsWith("T0"); }),
          "Ultimate random affix offers T0");
}

// Creative Genius: one node from each of the two groups at 45, 60 and 75, all six kept.
void checkCreativeGenius(const Selftest& self) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    nlohmann::json genius = {{"traits", {{"tree", "Creative_Genius"},
                                         {"picks", {"Inspiration Overflow", "Mind Domain", "Brainstorm"}},
                                         {"picks_b", {"Super Sonic Protocol", "Law of Ingenuity", "Hyper-Resonance Hypothesis"}}}}};
    HeroEditor geniusHero(game.traits, data.crafting);
    geniusHero.setBuild(&genius);
    std::cout << "Creative Genius nodes: " << genius["traits"]["nodes"].dump() << "\n";
    check(genius["traits"]["nodes"].size() == 7, "Creative Genius keeps base + 3 group A + 3 group B picks");
}

// The Hero page as the game's Hero Trait screen (owner, 2026-10-31): the board in both layouts, picking, the hover
// cards, the memory inventory and the Memory Enhancing window. Screenshots: TOB_HERO_PAGE_SHOT=<folder>.
void checkHeroPage(const Selftest& self) {
    const CraftData& data = self.data;
    const tob::GameData& game = self.game;
    const std::filesystem::path& dataDir = self.dataDir;
    const char* shots = env("TOB_HERO_PAGE_SHOT");
    auto shot = [&](QWidget* w, const char* name) {
        if (!shots) return;
        w->show();
        QApplication::processEvents();
        w->grab().save(QDir(shots).filePath(name));
    };
    nlohmann::json youga = readJson(dataDir / "builds" / "youga_ultimate_one.json");
    const double yougaDps = tob::calculateMainSkillDps(tob::loadBuild(game, youga)).dps;
    HeroEditor page(game.traits, data.crafting);
    page.setSkills(game.skills);
    page.resize(1500, 860);
    page.setBuild(&youga);
    auto dpsOf = [&](const nlohmann::json& b) { return tob::calculateMainSkillDps(tob::loadBuild(game, b)).dps; };
    check(std::abs(dpsOf(youga) - yougaDps) <= yougaDps * 1e-9, "same DPS after the Hero page loads Youga");
    const QStringList traits = page.boardTraits();
    check(traits.contains("I Meet the Selves|picked|3") && traits.contains("I Need Not Lift a Finger|picked|3") &&
              traits.contains("I Hold All in My Grasp|open") && traits.contains("I Will Hunt You Down|locked"),
          "The Ultimate One's tree: picks lit at level 3, the base's other branches open, deeper ones locked");
    checkUltimateOneLayout(page, youga);
    const QStringList inventory = page.memoryInventoryLabels();
    check(inventory.size() == 3 && inventory[0].endsWith("(worn: Origin)") && inventory[2].endsWith("(worn: Progress)"),
          "an older build's worn memories go into the memory inventory");
    shot(&page, "hero_youga.png");
    {   // A small window: the portrait shrinks and the board keeps its room (owner, 2026-11-01).
        QWidget holder;
        holder.resize(620, 760);
        HeroEditor small(game.traits, data.crafting, &holder);
        small.setSkills(game.skills);
        small.setBuild(&youga);
        small.resize(620, 760);
        holder.show();
        QApplication::processEvents();
        const auto* portrait = small.findChild<QLabel*>("heroPortrait");
        check(portrait && portrait->width() >= 150 && portrait->width() <= 200, "in a small window the hero portrait shrinks");
        if (shots) holder.grab().save(QDir(shots).filePath("hero_youga_small.png"));
        holder.hide();
    }
    page.showTraitCard("I Need Not Lift a Finger");
    bool matched = false;
    for (QLabel* l : page.hoverCard()->findChildren<QLabel*>()) matched = matched || l->text() == "Memory of Progress Level50";
    check(page.hoverCard()->isVisible() && matched, "a trait's card names the memory that levels it");
    shot(page.hoverCard(), "hero_trait_card.png");
    page.showMemoryCard(0);
    bool slotLine = false;
    for (QLabel* l : page.hoverCard()->findChildren<QLabel*>()) slotLine = slotLine || l->text() == "Installable Slot No. 1";
    check(slotLine, "a memory's card shows its slot");
    shot(page.hoverCard(), "hero_memory_card.png");
    page.hoverCard()->hide();
    checkTraitBranches(page, youga, game, data);
    // A new memory is an Ultimate one at level 50, worn at once; the old one goes back on.
    const long long old = youga["memory_equipped"].value("Origin", 0LL);
    const long long made = page.newMemory(0);
    check(made && youga["memory_equipped"].value("Origin", 0LL) == made && youga["hero_memories"][0]["memory"].value("rarity", 0) == 4 &&
              youga["hero_memories"][0]["memory"].value("level", 0) == 50 && page.memoryInventoryLabels().size() == 4,
          "New memory makes an Ultimate level 50 memory and wears it");
    page.selectAffix(0, 2);
    const QStringList possible = page.possibleAffixes(0);
    check(possible.size() > 3 && possible[0] == "(empty: no affix)", "Memory Reconstruction lists the affixes a random affix can be");
    if (possible.size() > 1) page.reconstruct(0, QString(possible[1]).replace("X", "#"));
    const auto& random = youga["hero_memories"][0]["memory"]["random"];
    check(random.size() == 1 && random[0].value("tier", "") == "0" &&
              QString::fromStdString(random[0].value("family", "")) == QString(possible.value(1)).replace("X", "#"),
          "Reconstruct puts the affix on at its best tier (T0 on an Ultimate memory)");
    QDialog* inventoryWindow = page.memoryInventoryDialog(0);
    shot(inventoryWindow, "hero_inventory.png");
    inventoryWindow->hide();
    QDialog* enhance = page.enhancingDialog(0);
    shot(enhance, "hero_enhancing.png");
    enhance->hide();
    check(page.wearMemory(0, old) && youga["memory_equipped"].value("Origin", 0LL) == old &&
              std::abs(dpsOf(youga) - yougaDps) <= yougaDps * 1e-9,
          "wearing the old memory again gives the same DPS");
    page.deleteMemory(made);
    check(page.memoryInventoryLabels().size() == 3, "Delete removes a memory from the inventory");
    checkResetAndBaseTrait(page, youga, dpsOf);

    // Columns: Mia's Sage, with her Special slot and her Scent Bottle; her DPS stays pinned.
    nlohmann::json mia2 = readJson(dataDir / "builds" / "Mia_Sage_2.json");
    const double miaDps = dpsOf(mia2);
    page.setBuild(&mia2);
    check(std::abs(dpsOf(mia2) - miaDps) <= miaDps * 1e-9 && page.memoryInventoryLabels().size() == 4 &&
              page.memoryInventoryLabels()[3].endsWith("(worn: Special)"),
          "Mia's Sage keeps her DPS on the Hero page, her Special slot memory in the inventory");
    check(page.boardTraits().contains("Scent of Ambition|picked|3") && page.boardTraits().contains("Elixir of Immortality|open"),
          "Sage's columns: the picked trait lit, the other in its column open");
    // A memory slot's card never sits under the pointer, the Progress slot by the right edge too (owner, 2026-10-31:
    // the card covered it and flickered).
    if (auto* board = page.findChild<TraitBoard*>()) {
        page.show();
        QApplication::processEvents();
        bool clear = true;
        int cards = 0;
        for (int k = 0; k < static_cast<int>(board->nodes().size()); ++k) {
            if (board->nodes()[k].kind != BoardNode::Memory) continue;
            const QPoint at = board->nodeRect(k).center();
            QMouseEvent move(QEvent::MouseMove, QPointF(at), QPointF(board->mapToGlobal(at)), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(board, &move);
            if (page.hoverCard()->isVisible()) {
                ++cards;
                clear = clear && !page.hoverCard()->frameGeometry().contains(board->mapToGlobal(at));
            }
            QMouseEvent away(QEvent::MouseMove, QPointF(0, 0), QPointF(board->mapToGlobal(QPoint(0, 0))), Qt::NoButton, Qt::NoButton,
                             Qt::NoModifier);
            QApplication::sendEvent(board, &away);
        }
        check(cards == 4 && clear && page.hoverCard()->windowFlags().testFlag(Qt::WindowTransparentForInput),
              "a memory slot's card opens beside the slot, never under the pointer");
        // The slots take their memory's rarity colour (Mia's three are Ultimate: red; her Special one is Epic: yellow);
        // her revived Origin has the half moon.
        bool red = true, moon = false, otherMoon = false;
        for (const BoardNode& n : board->nodes()) {
            if (n.kind != BoardNode::Memory) continue;
            red = red && n.fill.isValid() &&
                  (n.tier < 3 ? n.fill.red() > n.fill.green() * 2 : n.fill.green() > n.fill.blue() * 2);
            (n.tier == 0 ? moon : otherMoon) |= n.revived;
        }
        check(red && moon && !otherMoon, "memory slots in their rarity's colour, the revived one with its half moon");
        page.hide();
    }
    // A second revived memory can be kept, but not worn while her revived Origin is (owner, 2026-10-31).
    {
        nlohmann::json spare = mia2["hero_memories"][1];
        spare.erase("slot");
        spare["id"] = 900;
        spare["revival"] = mia2["hero_memories"][0]["revival"];
        mia2["memory_inventory"].push_back(spare);
        const nlohmann::json worn = mia2["hero_memories"][1];
        check(!page.wearMemory(1, 900) && mia2["hero_memories"][1] == worn, "a revived memory cannot be worn beside another revived one");
        page.deleteMemory(900);
    }
    page.clickTrait("Elixir of Immortality");
    check(mia2["traits"]["picks"][1] == "Elixir of Immortality", "picking a column's other trait swaps it");
    page.clickTrait("Scent of Ambition");
    check(std::abs(dpsOf(mia2) - miaDps) <= miaDps * 1e-9, "and swapping back gives the same DPS");
    shot(&page, "hero_sage.png");
    page.showScentPage(true);
    check(page.ingredientSlots("basic").size() == 3, "Mia's Basic Scent Bottle has three Ingredient slots");
    shot(&page, "hero_scent.png");
    // Picking an Ingredient from a slot's menu, as a click does (owner, 2026-10-31: the app crashed, the page was
    // rebuilt while the menu was still open).
    if (auto* first = page.scentPage()->findChild<QPushButton*>("ingredient_basic_0")) {
        QTimer::singleShot(200, [] {
            if (QWidget* popup = QApplication::activePopupWidget())
                for (int key : {Qt::Key_Down, Qt::Key_Down, Qt::Key_Return}) {   // past "(none)" to the first Ingredient
                    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
                    QApplication::sendEvent(popup, &press);
                }
        });
        QTimer::singleShot(3000, [] {
            if (QWidget* popup = QApplication::activePopupWidget()) popup->close();
        });
        first->click();
        for (int k = 0; k < 5; ++k) QApplication::processEvents();
    }
    const QString firstOption = page.ingredientSlots("basic")[0].value(0);
    check(QString::fromStdString(mia2["skills"]["active"][1]["ingredients"][0].get<std::string>()) == firstOption &&
              page.scentPage()->findChild<QPushButton*>("ingredient_basic_0") != nullptr,
          "an Ingredient picked from a slot's menu is saved and the page rebuilt");
    page.showScentPage(false);

    // Change Hero: every trait tree; Bing's Creative Genius has two trait groups per column.
    QDialog* change = page.changeHeroDialog();
    check(static_cast<int>(change->findChildren<ItemTile*>().size()) == static_cast<int>(game.traits.size()),
          "Change Hero offers every trait tree");
    change->show();
    QApplication::processEvents();
    const QScrollArea* heroScroll = change->findChild<QScrollArea*>();
    check(heroScroll && !heroScroll->verticalScrollBar()->isVisible(), "Change Hero shows every hero without a scrollbar");
    shot(change, "hero_change.png");
    delete change;
    nlohmann::json bing = mia2;
    page.setBuild(&bing);
    page.chooseTree("Creative_Genius");
    check(bing["traits"]["tree"] == "Creative_Genius" && page.boardTraits().filter("|group").size() >= 4,
          "Change Hero to Creative Genius: groups to choose from");
    check(page.clickTrait("Super Sonic Protocol") && bing["traits"]["picks_b"][0] == "Super Sonic Protocol" &&
              page.clickTrait("Inspiration Overflow") && bing["traits"]["picks"][0] == "Inspiration Overflow",
          "a Creative Genius column takes one trait from each group");
    // On the board: the 60 column's lower hex opens its three orbs; the one clicked shows on the hex (owner,
    // 2026-10-31: picking an orb left the hex as it was).
    if (auto* board = page.findChild<TraitBoard*>()) {
        auto clickNode = [&](auto match) {
            for (int k = 0; k < static_cast<int>(board->nodes().size()); ++k)
                if (match(board->nodes()[k])) {
                    const QPointF at = board->nodeRect(k).center();
                    QMouseEvent press(QEvent::MouseButtonPress, at, board->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                    QApplication::sendEvent(board, &press);
                    return true;
                }
            return false;
        };
        const bool opened = clickNode([](const BoardNode& n) { return n.kind == BoardNode::Group && n.tier == 1 && n.group == 1; });
        int orbs = 0;
        for (const BoardNode& n : board->nodes()) orbs += n.kind == BoardNode::Option ? 1 : 0;
        const bool picked = clickNode([](const BoardNode& n) { return n.kind == BoardNode::Option && n.name == "Ingenious Chaos Principle"; });
        bool shown = false;
        for (const BoardNode& n : board->nodes())
            shown = shown || (n.kind == BoardNode::Group && n.tier == 1 && n.group == 1 && n.picked && n.name == "Ingenious Chaos Principle");
        const bool closed = std::none_of(board->nodes().begin(), board->nodes().end(),
                                         [](const BoardNode& n) { return n.kind == BoardNode::Option; });
        check(opened && orbs == 3 && picked && shown && closed && bing["traits"]["picks_b"][1] == "Ingenious Chaos Principle",
              "an orb picked on the board shows on its hex, and the orbs close");
    }
    shot(&page, "hero_bing.png");
    // Ranger of Glory's Special Ammo (owner, 2026-11-08): Ammo Expert opens slots 1-2 and Well Prepared slot 3, shown
    // as hexes round the base trait; only slot 3 takes Projectile skills' Magnificent and Noble supports.
    {
        nlohmann::json carino = mia2;
        page.setBuild(&carino);
        page.chooseTree("Ranger_of_Glory");
        const bool none = page.ammoSlots().empty();
        page.clickTrait("Ammo Expert");
        const bool two = page.ammoSlots() == std::vector<int>{0, 1};
        page.clickTrait("Well Prepared");
        const bool three = page.ammoSlots() == std::vector<int>{0, 1, 2};
        auto canvasIn = [](const QStringList& list) {
            return std::any_of(list.begin(), list.end(), [](const QString& n) { return n.endsWith("(Magnificent)") || n.endsWith("(Noble)"); });
        };
        const QStringList first = page.ammoOptions(0), third = page.ammoOptions(2);
        const bool canvas = !canvasIn(first) && canvasIn(third) && third.contains("Focused Shot: Aspire (Magnificent)") &&
                            std::none_of(first.begin(), first.end(), [](const QString& n) { return n.startsWith("Activation Medium"); });
        const QString pick = first.isEmpty() ? QString() : first.front();
        const bool put = !pick.isEmpty() && page.setSpecialAmmo(0, pick) && carino["traits"]["special_ammo"][0].value("name", "") == pick.toStdString() &&
                         !page.ammoOptions(1).contains(pick) && page.setSpecialAmmo(2, "Focused Shot: Aspire (Magnificent)") &&
                         carino["traits"]["special_ammo"][2].value("stars", 0) == 5 && !carino["traits"]["special_ammo"][2]["lines"].empty();
        int hexes = 0;
        if (auto* board = page.findChild<TraitBoard*>())
            for (const BoardNode& n : board->nodes()) {
                hexes += n.kind == BoardNode::Ammo ? 1 : 0;
            }
        // Hovering the filled slot 3 shows the support's own card (owner, 2026-11-08).
        bool hoverCard = false;
        if (auto* board = page.findChild<TraitBoard*>()) {
            page.show();
            QApplication::processEvents();
            for (int k = 0; k < static_cast<int>(board->nodes().size()); ++k)
                if (board->nodes()[k].kind == BoardNode::Ammo && board->nodes()[k].tier == 2) {
                    const QPointF at = board->nodeRect(k).center();
                    QMouseEvent move(QEvent::MouseMove, at, board->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                    QApplication::sendEvent(board, &move);
                    QApplication::processEvents();
                    hoverCard = SkillCard::instance()->isVisible();
                    SkillCard::hideNow();
                }
        }
        check(hoverCard, "a filled Special Ammo slot shows its support's hover card");
        check(none && two && three && canvas && put && hexes == 3 && page.setSpecialAmmo(0, QString()) &&
                  carino["traits"]["special_ammo"][0].is_null(),
              "Ranger of Glory: Special Ammo slots round the base trait, slot 3 with Magnificent/Noble supports");
        shot(&page, "hero_carino.png");
        // The Skills tab's Special Ammo section mirrors the slots (owner, 2026-11-08): a support picked there shows on
        // the Hero tab, its gem level is set there, and the level with modifiers comes from the engine.
        {
            SkillsEditor skillsTab(game.skills, game.traits);
            skillsTab.setBuild(&carino);
            const QStringList rows = skillsTab.ammoRowsForTest();
            const QStringList options = HeroEditor::ammoOptionsOf(carino, game.skills, 1);
            const QString second = options.isEmpty() ? QString() : options.front();
            const bool picked = !second.isEmpty() && skillsTab.setSpecialAmmo(1, second) && page.ammoOptions(0).indexOf(second) < 0 &&
                                HeroEditor::specialAmmoEntry(carino, 1).value("name", "") == second.toStdString();
            carino["traits"]["special_ammo"][1]["level"] = 15;
            const tob::BuildState state = tob::loadBuild(game, carino);
            skillsTab.setSkillLevels(state.skillLevels);
            const QStringList after = skillsTab.ammoRowsForTest();
            const auto level = state.skillLevels.find("Special Ammo|" + second.toStdString());
            check(rows.size() == 3 && picked && after.size() == 3 && after[1].contains(second) && after[1].contains("Lv 15") &&
                      level != state.skillLevels.end() && (level->second == 15 || after[1].contains(QString("(%1)").arg(level->second))),
                  "Skills tab: the Special Ammo section shows the slots, takes a support and shows its levels");
            // Slot 3's Magnificent support: a single click opens its stars and roll pane, which edits the slot's entry.
            const bool magnificent = skillsTab.setSpecialAmmo(2, "Focused Shot: Aspire (Magnificent)");
            skillsTab.clickAmmoForTest(0);
            const bool plainHidden = skillsTab.canvasPaneForTest().isEmpty();
            skillsTab.clickAmmoForTest(2);
            const QString pane = skillsTab.canvasPaneForTest();
            skillsTab.setCanvasStarsForTest(3);
            check(magnificent && plainHidden && pane == "Focused Shot: Aspire (Magnificent)" &&
                      HeroEditor::specialAmmoEntry(carino, 2).value("stars", 0) == 3,
                  "Skills tab: a click on Special Ammo slot 3 opens its Magnificent support's stars and roll");
            skillsTab.selectSkillForTest("active", 0);
            check(skillsTab.canvasPaneForTest().isEmpty() || skillsTab.canvasPaneForTest() != pane,
                  "Skills tab: selecting a skill leaves the Special Ammo slot");
            carino["traits"]["nodes"] = nlohmann::json::array();
            skillsTab.setSkillLevels(state.skillLevels);
            check(skillsTab.ammoRowsForTest().isEmpty(), "Skills tab: the Special Ammo section hides without its traits");
        }
        page.setBuild(&bing);   // carino goes out of scope
    }
    page.chooseTree("Dance_of_the_Deep");
    shot(&page, "hero_selena.png");
    page.hide();
}

} // namespace

void selftestHero(const Selftest& self) {
    checkHeroTab(self);
    checkCreativeGenius(self);
    checkHeroPage(self);
}
