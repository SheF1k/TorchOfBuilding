// The Upgrades tab's memories, Pactspirits and talents (owner, 2026-12-25): what it tries is what their own tabs write, and a set found
// gives the DPS it says. Dev: TOB_UPGRADES_MORE=<file> looks for another build's sets, with every kind of change or those
// in TOB_UPGRADES_KINDS (m memories, p Pactspirits, t talents, g gear and supports).
#include "craft_selftest.h"

#include "TalentEditor.h"
#include "UpgradeMoreCards.h"
#include "UpgradeOptions.h"
#include "UpgradeTalents.h"
#include "UpgradesPage.h"

#include "tob/Build.h"
#include "tob/Defence.h"
#include "tob/Upgrades.h"

#include <QElapsedTimer>
#include <QSpinBox>
#include <QRegularExpression>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <random>
#include <set>

namespace {

// A build as the Hero, Pactspirit and Talent tabs tidy and write it. One set of tabs for many builds, as in the app.
class MoreTabs {
public:
    explicit MoreTabs(const Selftest& self)
        : hero_(self.game.traits, self.data.crafting), pacts_(self.data.pactspirits, self.data.fates), talents_(self.game.boards, self.data.prisms) {}
    nlohmann::json write(nlohmann::json build) {
        build_ = std::move(build);
        hero_.setBuild(&build_);
        hero_.refreshMemoryLines();
        pacts_.setBuild(&build_);
        talents_.setBuild(&build_);
        return build_;
    }

private:
    nlohmann::json build_;   // the tabs point to it
    HeroEditor hero_;
    PactEditor pacts_;
    TalentEditor talents_;
};

// The best tree for any worths is one the game allows, spends every point, and is the best of all there are (checked by
// swapping: no legal move of one talent's points gives more).
void checkTrees(const Selftest& self) {
    std::mt19937 random(7);
    std::uniform_real_distribution<double> worth(-0.2, 1.0);
    bool legal = true, full = true, best = true;
    QElapsedTimer clock;
    clock.start();
    int trees = 0;
    for (const auto& board : self.game.boards) {
        const int page = board["core_talents"].size() > 4 ? 0 : 2;
        const nlohmann::json empty = {{"board", board["slug"]}, {"nodes", nlohmann::json::array()}, {"core", nlohmann::json::array()}};
        const auto cells = TalentEditor::cells(board, empty);
        for (int total : {24, 31}) {
            std::vector<TalentWorth> worths;
            for (const auto& c : cells) worths.push_back({c.col, c.max, c.need, c.after, worth(random)});
            const std::vector<int> points = bestTalents(worths, total);
            ++trees;
            const auto valueOf = [&](const std::vector<int>& of) {
                double v = 0.0;
                for (std::size_t i = 0; i < of.size(); ++i) v += of[i] * worths[i].each;
                return v;
            };
            const auto allowed = [&](const std::vector<int>& of) {
                nlohmann::json panel = empty;
                for (std::size_t i = 0; i < of.size(); ++i)
                    if (of[i] > 0) panel["nodes"].push_back({cells[i].col, cells[i].row, of[i]});
                nlohmann::json talents = nlohmann::json::array({nlohmann::json::object(), nlohmann::json::object(), nlohmann::json::object()});
                talents[static_cast<std::size_t>(page)] = panel;
                return TalentEditor::problems({{"talents", talents}}, self.game.boards).isEmpty();
            };
            int spent = 0;
            for (int p : points) spent += p;
            legal = legal && allowed(points);
            full = full && spent == total;
            for (std::size_t a = 0; a < points.size(); ++a)
                for (std::size_t b = 0; b < points.size(); ++b) {
                    std::vector<int> other = points;
                    const int move = std::min(points[a], cells[b].max - points[b]);
                    if (a == b || move <= 0 || worths[b].each <= worths[a].each + 1e-9) continue;
                    other[a] -= move;
                    other[b] += move;
                    best = best && (valueOf(other) <= valueOf(points) + 1e-9 || !allowed(other));
                }
        }
    }
    std::printf("    %d trees in %lld ms\n", trees, static_cast<long long>(clock.elapsed()));
    check(legal && full, "the best tree of a panel is one the game allows, with every point spent");
    check(best, "and no point has a better place");
}

// Memories, Pactspirits and talents (owner, 2026-12-25): off unless ticked; each change is what its tab writes.
void checkMoreOptions(const Selftest& self, const char* file, bool hasMemories) {
    MoreTabs tabs(self);
    const nlohmann::json build = tabs.write(readJson(self.dataDir / "builds" / file));
    const std::set<std::string> only = {UpgradeOptions::kNoAffixes, UpgradeOptions::kNoLegendaries, UpgradeOptions::kNoSupports};
    UpgradeOptions options(self.data, self.game, build, {}, only);
    options.searchOptions();
    std::map<UpgradeChange::Kind, int> count;
    int wrong = 0, tried = 0;
    for (std::size_t i = 0; i < options.changes().size(); ++i) {
        const UpgradeChange& c = options.changes()[i];
        if (count[c.kind]++ % 37 != 0) continue;   // the tabs take ~0.1 s to make
        const nlohmann::json made = options.applied(build, {static_cast<int>(i)});
        if (made.is_null()) continue;
        ++tried;
        nlohmann::json again = tabs.write(made);
        for (const char* part : {"hero_memories", "traits", "pactspirits", "talents", "memory_equipped", "memory_inventory"})
            if (again[part] != made.value(part, nlohmann::json())) {
                if (++wrong <= 4)
                    std::cout << "    " << c.where.toStdString() << ": " << c.to.toStdString() << "\n      "
                              << nlohmann::json::diff(made.value(part, nlohmann::json()), again[part]).dump().substr(0, 400) << "\n";
            }
    }
    using Kind = UpgradeChange::Kind;
    std::printf("    %s: %d memory changes, %d Pactspirits, %d Fates, %d core talents; %d made again, %d differ; left alone: %s\n", file, count[Kind::Memory],
                count[Kind::Pact], count[Kind::Fate], count[Kind::Core], tried, wrong, qPrintable(options.custom().join(", ")));
    check(wrong == 0 && tried > 20, std::string("the new memories, Fates and core talents are what their tabs write (") + file + ")");
    // A Pactspirit's hover has one total for each mod (owner, 2026-12-25).
    bool once = true;
    for (std::size_t i = 0; i < options.changes().size(); ++i) {
        if (options.changes()[i].kind != Kind::Pact) continue;
        std::set<QString> mods;
        for (const auto& row : upgradeCard(options, {static_cast<int>(i)}, 0, self.game.boards).rows)
            if (!row.text.contains("additional")) once = mods.insert(QString(row.text).remove(QRegularExpression("[\\d.]+"))).second && once;
    }
    check(once, std::string("a Pactspirit's hover adds up its mods (") + file + ")");
    // It needs an Attack Horizontal Projectile Skill, which neither build has.
    options.prepare({[](const nlohmann::json&) { return 1.0; }, 4, nullptr});
    int pairs = 0, hunter = 0;
    for (const UpgradeChange& c : options.changes())
        if (c.spots.size() == 2) ++pairs, hunter += c.title.contains("Hunter's Hand");
    std::printf("      %d pairs of Dual Kismets\n", pairs);
    check(pairs > 10 && hunter == 0, std::string("Dual Kismets come in pairs, and only those that can work (") + file + ")");
    check((count[Kind::Memory] > 50) == hasMemories && count[Kind::Pact] > 100 && count[Kind::Fate] > 100 && count[Kind::Core] > 5,
          std::string("each kind is tried (") + file + ")");
}

// All of them in one search: every set is legal, says its DPS as the tabs read it again, and beats gear alone or equals it.
void checkFindMore(const Selftest& self, const char* file, const UpgradeRules& rules, const char* name, int most = 0) {
    MoreTabs tabs(self);
    nlohmann::json build = tabs.write(readJson(self.dataDir / "builds" / file));
    SkillsEditor skills(self.game.skills, self.game.traits);
    GearEditor gear(self.data);
    skills.setBuild(&build);
    gear.setBuild(&build);
    UpgradesPage page(self.game, self.data, [&](const std::string& kind, int index, int slot) { return skills.supportOptions(kind, index, slot); });
    page.setRules(rules);
    page.setBuild(&build);
    if (most > 0) page.findChild<QSpinBox*>("upgradeMost")->setValue(most);
    QElapsedTimer clock;
    clock.start();
    page.findUpgrades();
    page.waitForTest();
    std::printf("    %s, %s: %zu sets in %.1f s\n    %s\n", file, name, page.sets().size(), static_cast<double>(clock.elapsed()) / 1000.0, qPrintable(page.status()));
    const QStringList before = TalentEditor::problems(build, self.game.boards) + PactEditor::problems(build, self.data.fates);
    bool same = !page.sets().empty(), legal = true, lives = true;
    const auto lifeOf = [&](const nlohmann::json& b) { return tob::calculateDefences(tob::loadBuild(self.game, b)).maxLife; };
    const double life = lifeOf(build);
    for (std::size_t i = 0; i < page.sets().size(); ++i) {
        const auto& s = page.sets()[i];
        if (i < 3) {
            std::printf("      %+.1f%% %s\n", (s.set.dps / page.base() - 1.0) * 100.0, qPrintable(s.losses));
            for (std::size_t k = 0; k < s.set.options.size(); ++k)
                std::printf("        %s  [alone %+.1f%%]\n", qPrintable(s.lines[static_cast<qsizetype>(k)]), (s.set.alone[k] / page.base() - 1.0) * 100.0);
        }
        const nlohmann::json made = tabs.write(page.withSet(i));
        same = same && std::abs(tob::buildDps(self.game, made) / s.set.dps - 1.0) < 1e-9;
        if (rules.life == 0) lives = lives && lifeOf(made) > life * 0.999;
        for (const QString& p : TalentEditor::problems(made, self.game.boards) + PactEditor::problems(made, self.data.fates))
            if (!before.contains(p)) legal = false, std::printf("      %s\n", qPrintable(p));
    }
    int pages = 0;
    for (const UpgradeChange& c : page.optionsForTest()->changes()) {
        if (c.kind != UpgradeChange::Kind::Talents) continue;
        ++pages;
        if (env("TOB_UPGRADES_BUILD")) std::printf("      page %d: %s\n", c.at + 1, qPrintable(c.to));
    }
    check(same, std::string("each set gives the DPS it says once its tabs read it (") + file + ", " + name + ")");
    if (rules.life == 0) check(lives, std::string("and keeps the Life asked for (") + file + ", " + name + ")");
    check(legal && (pages > 0) == rules.talents, std::string("and breaks no talent or Pactspirit rule (") + file + ", " + name + ")");
}

UpgradeRules everything() {
    UpgradeRules all;
    all.memories = all.pacts = all.talents = true;
    return all;
}

}  // namespace

void selftestMoreUpgrades(const Selftest& self) {
    std::cout << "moreupgrades\n";
    if (const char* file = env("TOB_UPGRADES_MORE")) {
        UpgradeRules rules = everything();
        const QString kinds = env("TOB_UPGRADES_KINDS") ? env("TOB_UPGRADES_KINDS") : "mptg";
        rules.memories = kinds.contains('m');
        rules.pacts = kinds.contains('p');
        rules.talents = kinds.contains('t');
        rules.affixes = rules.legendaries = rules.supports = kinds.contains('g');
        return checkFindMore(self, file, rules, qPrintable(kinds));
    }
    checkTrees(self);
    if (env("TOB_UPGRADES_PART"))   // as in craft_selftest_upgrades.cpp: every kind once, two changes at most
        return checkFindMore(self, "Mia_Sage_2.json", everything(), "every kind, two at most", 2);
    checkFindMore(self, "Mia_Sage_2.json", everything(), "every kind");
    UpgradeRules rules = everything();
    rules.affixes = rules.legendaries = rules.supports = false;
    rules.life = 0;
    checkFindMore(self, "youga_myth_test.json", rules, "no gear, Life no lower");
}

// What each change writes, on one core: an area of its own, beside the searches in tools\check.ps1 -Full.
void selftestMoreItems(const Selftest& self) {
    std::cout << "moreitems\n";
    checkMoreOptions(self, "Mia_Sage_2.json", true);
    checkMoreOptions(self, "youga_myth_test.json", false);   // its memories are custom lines
}
