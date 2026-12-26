// The Upgrades tab's changes to Hero Memories, Pactspirits and talents (owner, 2026-12-25); gear and supports are in
// UpgradeOptions.cpp.
#include "UpgradeOptions.h"

#include "HeroEditor.h"
#include "PactEditor.h"
#include "PassThread.h"
#include "TalentEditor.h"
#include "UpgradeTalents.h"

#include "tob/GameData.h"
#include "tob/Upgrades.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <thread>

namespace {

using Kind = UpgradeChange::Kind;

QString qs(const std::string& s) { return QString::fromStdString(s); }

const nlohmann::json& arrayOf(const nlohmann::json& j, const char* key) {
    static const nlohmann::json none = nlohmann::json::array();
    if (!j.is_object()) return none;
    const auto it = j.find(key);
    return it != j.end() && it->is_array() ? *it : none;
}

QString shown(const std::vector<std::string>& lines) {
    QStringList out;
    for (const std::string& l : lines) out << qs(l);
    return out.join(", ");
}

std::vector<std::string> plain(const QStringList& lines) {
    std::vector<std::string> out;
    for (const QString& l : lines) out.push_back(l.toStdString());
    return out;
}

QString memoryName(const nlohmann::json& memory, int slot) {
    return slot == 3 ? QString("Base Trait memory") : qs(memory.value("name", ""));
}

bool isPact(const nlohmann::json& p) { return p.value("kind", "") == "pact" && !p.value("name", "").empty(); }

QString boardName(const nlohmann::json& boards, const std::string& slug) {
    for (const auto& b : boards)
        if (b.value("slug", "") == slug) return qs(b.value("name", ""));
    return qs(slug);
}

constexpr const char* kSections[] = {"base", "fixed", "random", "revival"};
int orderOf(const HeroEditor::MemoryPart& p) {
    return static_cast<int>(std::ranges::find(kSections, p.section) - std::begin(kSections)) * 10 + p.at;
}

std::vector<std::string> coreLines(const nlohmann::json& boards, const std::string& name) {
    for (const auto& b : boards)
        for (const auto& c : arrayOf(b, "core_talents"))
            if (c.value("name", "") == name) return c.value("mods", std::vector<std::string>());
    return {};
}

// "Triggers the Main Active Skill 0.5s after using an Attack Horizontal Projectile Skill" (Hunter's Hand): the calculation
// takes the skill as given, so it is only offered to a build that has one.
bool canWork(const std::vector<std::string>& lines, const nlohmann::json& build, const nlohmann::json& skills) {
    const auto needs = [](const std::string& l) { return l.find("after using an Attack Horizontal Projectile Skill") != std::string::npos; };
    if (std::ranges::none_of(lines, needs)) return true;
    return std::ranges::any_of(arrayOf(build.value("skills", nlohmann::json::object()), "active"), [&](const nlohmann::json& s) {
        const auto card = s.is_object() ? skills.find(s.value("name", "")) : skills.end();
        if (card == skills.end()) return false;
        const nlohmann::json& tags = arrayOf(*card, "tags");
        return std::ranges::all_of(std::vector<nlohmann::json>{"Attack", "Horizontal", "Projectile"},
                                   [&](const nlohmann::json& t) { return std::ranges::find(tags, t) != tags.end(); });
    });
}

}  // namespace

void UpgradeOptions::addMoreParts(const nlohmann::json& build, const std::set<std::string>& kept, Parts& out) {
    if (!kept.contains(kNoMemories)) {
        const nlohmann::json& memories = arrayOf(build, "hero_memories");
        for (int i = 0; i < static_cast<int>(memories.size()); ++i)
            if (memories[static_cast<std::size_t>(i)].contains("memory"))
                out.push_back({"memory|" + std::to_string(i), memoryName(memories[static_cast<std::size_t>(i)], i)});
    }
    if (!kept.contains(kNoPacts)) {
        const nlohmann::json& pacts = arrayOf(build, "pactspirits");
        for (std::size_t i = 0; i < pacts.size(); ++i)
            if (isPact(pacts[i])) out.push_back({"pact|" + std::to_string(i), "Pactspirit: " + qs(pacts[i].value("name", ""))});
    }
    if (!kept.contains(kNoTalents)) {
        const nlohmann::json& talents = arrayOf(build, "talents");
        for (std::size_t i = 0; i < talents.size(); ++i)
            if (!talents[i].value("board", "").empty())
                out.push_back({"talents|" + std::to_string(i), QString("Talent page %1: %2").arg(i + 1).arg(qs(talents[i].value("board", "")).replace('_', ' '))});
    }
}

void UpgradeOptions::addMemories(int slot) {
    parts_[slot] = HeroEditor::memoryParts(data_.crafting, build_, slot);
    const nlohmann::json& memory = build_["hero_memories"][static_cast<std::size_t>(slot)];
    const QString name = memoryName(memory, slot);
    if (parts_[slot].empty()) {
        custom_ << name;
        return;
    }
    for (HeroEditor::MemoryOption& o : HeroEditor::memoryOptions(data_.crafting, build_, slot)) {
        UpgradeChange c;
        c.kind = Kind::Memory;
        c.skill = slot;
        c.side = o.part.section;
        c.at = o.part.at;
        c.lines = std::move(o.part.lines);
        c.entry = std::move(o.entry);
        for (const auto& p : parts_[slot])
            if (p.section == c.side && p.at == c.at) c.from = shown(p.lines);
        const QString row = c.side == "base" ? QString("base stat") : QString("%1 affix").arg(qs(c.side));
        c.where = c.side == "base" ? name + ", " + row : QString("%1, %2 %3").arg(name, row).arg(c.at + 1);
        c.place = name + " " + row + (o.tier.isEmpty() ? QString() : ", " + o.tier);
        c.title = shown(c.lines);
        c.to = c.title + (o.tier.isEmpty() ? QString() : " (" + o.tier + ")");
        changes_.push_back(std::move(c));
    }
}

void UpgradeOptions::addPacts(const std::set<std::string>& kept) {
    const nlohmann::json& pacts = arrayOf(build_, "pactspirits");
    std::set<std::string> have;
    for (const auto& p : pacts) have.insert(p.value("name", ""));
    // As the Pactspirit page writes them; a page whose lines are not that is left alone (made elsewhere).
    nlohmann::json again = {{"pactspirits", pacts}};
    PactEditor::writeLines(again, data_.pactspirits, data_.fates);
    pactProblems_ = PactEditor::problems(again, data_.fates);
    for (int i = 0; i < static_cast<int>(std::min<std::size_t>(pacts.size(), 3)); ++i) {
        const nlohmann::json& p = pacts[static_cast<std::size_t>(i)];
        if (!isPact(p) || kept.contains("pact|" + std::to_string(i))) continue;
        const QString name = qs(p.value("name", ""));
        if (again["pactspirits"][static_cast<std::size_t>(i)]["lines"] != p.value("lines", nlohmann::json::array())) {
            custom_ << name;
            continue;
        }
        const std::string level = std::to_string(std::clamp(p.value("level", 6), 1, 6));
        for (const auto& [other, card] : data_.pactspirits.items()) {
            if (have.contains(other)) continue;
            UpgradeChange c;
            c.kind = Kind::Pact;
            c.at = i;
            c.entry = other;
            c.from = name;
            c.to = c.title = qs(other);
            c.where = QString("Pactspirit %1").arg(i + 1);
            c.place = "Pactspirit, level " + qs(level);
            for (const auto& l : card["levels"].value(level, nlohmann::json::array())) c.lines.push_back(l.get<std::string>());
            for (const auto& n : arrayOf(card, "nodes"))
                if (const std::string ring = n.value("ring", ""); ring == "Inner ring" || ring == "Mid ring")
                    for (const auto& l : arrayOf(n, "lines")) c.lines.push_back(l.get<std::string>());
            changes_.push_back(std::move(c));
        }
        int micro = 0, medium = 0;
        for (const PactEditor::FateSpot& s : PactEditor::fateSpots(p, data_.pactspirits)) {
            spots_.push_back({i, s, name + (s.part == PactEditor::Part::Extra ? QString(" extra %1 slot").arg(s.medium ? "medium" : "micro")
                                                                               : QString(" %1 node %2").arg(s.medium ? "medium" : "micro").arg(s.medium ? ++medium : ++micro))});
            for (const auto& f : data_.fates)
                if ((f.value("slot", "") == "medium") == s.medium && f.value("kind", "") != "Dual Kismet" && f.value("kind", "") != "Undetermined Fate" &&
                    qs(f.value("name", "")) != s.fate)
                    addFate(f, {static_cast<int>(spots_.size()) - 1});
        }
    }
}

void UpgradeOptions::addFate(const nlohmann::json& fate, const std::vector<int>& spots) {
    UpgradeChange c;
    c.kind = Kind::Fate;
    c.entry = PactEditor::newFate(fate);
    c.spots = spots;
    c.lines = plain(PactEditor::linesOfFate(data_.fates, c.entry));
    if (!canWork(c.lines, build_, skills_)) return;
    c.title = qs(fate.value("name", "")) + (spots.size() > 1 ? " ×2" : "");
    c.detail = shown(c.lines);
    c.to = c.title;
    QStringList where, from;
    for (int s : spots) {
        const Spot& spot = spots_[static_cast<std::size_t>(s)];
        where << spot.name;
        from << (!spot.spot.fate.isEmpty() ? spot.spot.fate : spot.spot.own.join(", "));
    }
    from.removeAll(QString());
    c.where = c.place = where.join(" and ");
    c.from = from.join(" and ");
    changes_.push_back(std::move(c));
}

void UpgradeOptions::addCores(int page) {
    const nlohmann::json& panel = arrayOf(build_, "talents")[static_cast<std::size_t>(page)];
    if (panel.contains("prism") && panel["prism"].contains("core_replace")) return;
    int points = 0;
    for (const auto& n : arrayOf(panel, "nodes")) points += n[2].get<int>();
    for (const auto& board : game_.boards) {
        if (board.value("slug", "") != panel.value("board", "")) continue;
        const auto pickers = TalentEditor::cores(board, page);
        for (int k = 0; k < static_cast<int>(pickers.size()); ++k) {
            const auto& options = pickers[static_cast<std::size_t>(k)];
            std::string now;
            for (const auto& core : arrayOf(panel, "core"))
                if (std::ranges::find(options, core.get<std::string>()) != options.end()) now = core.get<std::string>();
            for (const std::string& name : options) {
                if (name == now || TalentEditor::coreNeeds(board, name) > points) continue;
                UpgradeChange c;
                c.kind = Kind::Core;
                c.at = page;
                c.skill = k;
                c.side = now;
                c.entry = name;
                c.lines = coreLines(game_.boards, name);
                c.from = qs(now);
                c.to = c.title = qs(name);
                c.detail = shown(c.lines);
                c.where = QString("Talent page %1, core talent").arg(page + 1);
                c.place = "Core talent of " + qs(board.value("name", ""));
                changes_.push_back(std::move(c));
            }
        }
    }
}

void UpgradeOptions::addMore(const std::set<std::string>& kept) {
    if (!kept.contains(kNoMemories))
        for (int i = 0; i < static_cast<int>(std::min<std::size_t>(arrayOf(build_, "hero_memories").size(), 4)); ++i)
            if (const nlohmann::json& m = build_["hero_memories"][static_cast<std::size_t>(i)];
                !kept.contains("memory|" + std::to_string(i)) && !m.value("name", "").empty() && (m.contains("memory") || !arrayOf(m, "lines").empty()))
                addMemories(i);
    if (!kept.contains(kNoPacts)) addPacts(kept);
    if (kept.contains(kNoTalents)) return;
    for (int page = 0; page < static_cast<int>(std::min<std::size_t>(arrayOf(build_, "talents").size(), 4)); ++page) {
        if (kept.contains("talents|" + std::to_string(page))) keptPages_.insert(page);
        else addCores(page);
    }
    pages_ = !arrayOf(build_, "talents").empty();
}

std::size_t UpgradeOptions::prepare(const Prepare& with) {
    std::size_t runs = 0;
    const BuildScores scores = [&](std::size_t count, const std::function<nlohmann::json(std::size_t)>& make) {
        std::vector<double> out(count, std::numeric_limits<double>::quiet_NaN());
        std::atomic<std::size_t> next{0};
        std::vector<std::thread> threads;
        for (int t = 0; t < std::max(1, with.threads); ++t)
            threads.emplace_back([&] {
                beginPassThread();
                tob::useOneThread();
                for (std::size_t i; !(with.cancel && *with.cancel) && (i = next++) < count;) {
                    try {
                        out[i] = with.score(make(i));
                    } catch (const std::exception&) {   // a build that cannot be worked out has no score
                    }
                }
            });
        for (std::thread& t : threads) t.join();
        runs += count;
        return out;
    };
    addDualKismets(scores);
    if (!pages_) return runs;
    for (TalentPage& p : findTalentPages(game_.boards, build_, keptPages_, scores)) {
        const nlohmann::json& now = build_["talents"][static_cast<std::size_t>(p.page)];
        UpgradeChange c;
        c.kind = Kind::Talents;
        c.at = p.page;
        c.from = boardName(game_.boards, now.value("board", ""));
        const QString to = boardName(game_.boards, p.panel.value("board", ""));
        QStringList cores;
        for (const auto& core : p.panel["core"]) cores << qs(core.get<std::string>());
        if (p.same) {
            int moved = 0;   // points that go somewhere else
            std::map<std::pair<int, int>, int> had;
            for (const auto& n : now["nodes"]) had[{n[0].get<int>(), n[1].get<int>()}] = n[2].get<int>();
            for (const auto& n : p.panel["nodes"]) moved += std::max(0, n[2].get<int>() - had[{n[0].get<int>(), n[1].get<int>()}]);
            c.title = "Rearranged " + to;
            c.detail = moved == 0 ? QString() : QString("%1 point%2 moved").arg(moved).arg(moved == 1 ? "" : "s");
            if (now.value("core", nlohmann::json::array()) != p.panel["core"] && !cores.isEmpty())
                c.detail += (c.detail.isEmpty() ? "" : " · ") + QString(cores.size() == 1 ? "Core talent: " : "Core talents: ") + cores.join(", ");
            c.from = "the current tree";
        } else {
            c.title = to;
            c.detail = cores.isEmpty() ? QString() : "Core talent: " + cores.join(", ");
        }
        c.to = c.title + (c.detail.isEmpty() ? QString() : " (" + c.detail + ")");
        c.where = c.place = QString("Talent page %1").arg(p.page + 1);
        c.entry = std::move(p.panel);
        changes_.push_back(std::move(c));
    }
    return runs;
}

// A Dual Kismet works from two copies: both at once, in the two pairs of medium places that lose the least. Where one is on
// the page already, a second beside it.
void UpgradeOptions::addDualKismets(const BuildScores& scores) {
    const auto without = [&](const std::vector<int>& spots, const nlohmann::json& fate) {
        nlohmann::json b = build_;
        for (int s : spots) PactEditor::put(b["pactspirits"][static_cast<std::size_t>(spots_[static_cast<std::size_t>(s)].pact)], spots_[static_cast<std::size_t>(s)].spot, fate);
        PactEditor::writeLines(b, data_.pactspirits, data_.fates);
        return b;
    };
    const auto fits = [&](const nlohmann::json& b) {
        return std::ranges::all_of(PactEditor::problems(b, data_.fates), [&](const QString& s) { return pactProblems_.contains(s); });
    };
    std::vector<int> medium;
    for (int s = 0; s < static_cast<int>(spots_.size()); ++s)
        if (spots_[static_cast<std::size_t>(s)].spot.medium) medium.push_back(s);
    const auto dual = std::ranges::find_if(data_.fates, [](const auto& f) { return f.value("kind", "") == "Dual Kismet"; });
    if (dual == data_.fates.end() || medium.empty()) return;
    // A pair with nothing in it does nothing: what is lost is what both places give now.
    struct Pair {
        std::vector<int> spots;
        double score;
    };
    std::vector<Pair> pairs;
    for (std::size_t a = 0; a < medium.size(); ++a)
        for (std::size_t b = a + 1; b < medium.size(); ++b)
            if (fits(without({medium[a], medium[b]}, PactEditor::newFate(*dual)))) pairs.push_back({{medium[a], medium[b]}, 0.0});
    nlohmann::json nothing = PactEditor::newFate(*dual);
    const std::vector<double> got = scores(pairs.size(), [&](std::size_t k) {
        nlohmann::json b = without(pairs[k].spots, nothing);
        const std::vector<std::string> gives = plain(PactEditor::linesOfFate(data_.fates, nothing));
        for (auto& p : b["pactspirits"])   // the pair's own effect out again
            for (const std::string& l : gives)
                if (auto it = std::ranges::find(p["lines"], nlohmann::json(l)); it != p["lines"].end()) p["lines"].erase(it);
        return b;
    });
    for (std::size_t k = 0; k < pairs.size(); ++k) pairs[k].score = got[k];
    std::erase_if(pairs, [](const Pair& p) { return std::isnan(p.score); });
    std::ranges::stable_sort(pairs, std::ranges::greater{}, &Pair::score);
    if (pairs.size() > 2) pairs.resize(2);
    std::map<QString, int> have;
    for (const Spot& s : spots_) ++have[s.spot.fate];
    const std::size_t first = changes_.size();
    for (const auto& f : data_.fates) {
        if (f.value("kind", "") != "Dual Kismet") continue;
        const QString name = qs(f.value("name", ""));
        if (have[name] % 2 == 1) {
            for (int s : medium)
                if (spots_[static_cast<std::size_t>(s)].spot.fate != name) addFate(f, {s});
        } else if (have[name] == 0) {
            for (const Pair& p : pairs) addFate(f, p.spots);
        }
    }
    dropUnread(first);
}

// The changes to memories, Pactspirits and talents of `which`; false when they cannot go together.
bool UpgradeOptions::makeMore(const std::vector<int>& which, nlohmann::json& out) const {
    std::map<int, std::vector<const UpgradeChange*>> memories;
    std::vector<const UpgradeChange*> pacts, fates, cores;
    std::set<int> pages;
    for (int i : which) {
        const UpgradeChange& c = changes_[static_cast<std::size_t>(i)];
        if (c.kind == Kind::Memory) memories[c.skill].push_back(&c);
        if (c.kind == Kind::Pact) pacts.push_back(&c);
        if (c.kind == Kind::Fate) fates.push_back(&c);
        if (c.kind == Kind::Core) cores.push_back(&c);
        if (c.kind == Kind::Talents) {
            if (!out.contains("talents")) out["talents"] = build_["talents"];
            out["talents"][static_cast<std::size_t>(c.at)] = c.entry;
            pages.insert(c.at);
        }
    }
    for (const UpgradeChange* c : cores) {
        if (pages.contains(c->at)) return false;   // the page's own core talents come with it
        if (!out.contains("talents")) out["talents"] = build_["talents"];
        nlohmann::json& list = out["talents"][static_cast<std::size_t>(c->at)]["core"];
        if (!list.is_array()) list = nlohmann::json::array();
        if (const auto it = std::ranges::find(list, nlohmann::json(c->side)); it != list.end()) *it = c->entry;
        else list.push_back(c->entry);
    }
    if (pages.size() > 1) {
        std::set<std::string> boards;
        for (const auto& p : out["talents"])
            if (const std::string slug = p.value("board", ""); !slug.empty() && !boards.insert(slug).second) return false;
    }
    if (!pacts.empty() || !fates.empty()) {
        nlohmann::json page = {{"pactspirits", build_["pactspirits"]}};
        nlohmann::json& list = page["pactspirits"];
        for (const UpgradeChange* c : pacts) list[static_cast<std::size_t>(c->at)]["name"] = c->entry;
        std::set<int> used;
        for (const UpgradeChange* c : fates)
            for (int s : c->spots) {
                if (!used.insert(s).second) return false;
                const Spot& spot = spots_[static_cast<std::size_t>(s)];
                PactEditor::put(list[static_cast<std::size_t>(spot.pact)], spot.spot, c->entry);
            }
        for (const QString& s : PactEditor::problems(page, data_.fates))
            if (!pactProblems_.contains(s)) return false;
        PactEditor::writeLines(page, data_.pactspirits, data_.fates);
        out["pactspirits"] = std::move(list);
    }
    for (const auto& [slot, list] : memories) {
        if (!out.contains("hero_memories")) {
            out["hero_memories"] = build_["hero_memories"];
            if (build_.contains("traits")) out["traits"] = build_["traits"];
        }
        nlohmann::json& entry = out["hero_memories"][static_cast<std::size_t>(slot)];
        std::vector<HeroEditor::MemoryPart> parts = parts_.at(slot);
        for (const UpgradeChange* c : list) {
            if (c->side == "base") {
                entry["memory"]["base"] = c->entry;
            } else {
                nlohmann::json& rows = entry["memory"][c->side];
                if (c->at < static_cast<int>(rows.size())) rows[static_cast<std::size_t>(c->at)] = c->entry;
                else rows.push_back(c->entry);
            }
            std::erase_if(parts, [&](const auto& p) { return p.section == c->side && p.at == c->at; });
            parts.push_back({c->side, c->at, c->lines});
        }
        for (const char* section : {"fixed", "random"}) {   // one affix of a kind among each
            std::set<std::string> families;
            for (const auto& row : arrayOf(entry["memory"], section))
                if (!families.insert(row.value("family", "")).second) return false;
        }
        std::ranges::stable_sort(parts, {}, orderOf);
        writeMemory(out, slot, parts);
    }
    return true;
}

void UpgradeOptions::writeMemory(nlohmann::json& build, int slot, const std::vector<HeroEditor::MemoryPart>& parts) const {
    nlohmann::json lines = nlohmann::json::array();
    for (const auto& p : parts)
        for (const std::string& l : p.lines) lines.push_back(l);
    build["hero_memories"][static_cast<std::size_t>(slot)]["lines"] = std::move(lines);
    HeroEditor::levelTraits(build, game_.traits, slot);
}

// The build with the place of a change emptied: a node that loses its Fate gives its own effect again.
nlohmann::json UpgradeOptions::withoutMore(const UpgradeChange& c) const {
    nlohmann::json out = build_;
    if (c.kind == Kind::Memory) {
        std::vector<HeroEditor::MemoryPart> parts = parts_.at(c.skill);
        std::erase_if(parts, [&](const auto& p) { return p.section == c.side && p.at == c.at; });
        writeMemory(out, c.skill, parts);
    } else if (c.kind == Kind::Pact || c.kind == Kind::Fate) {
        if (c.kind == Kind::Pact) out["pactspirits"][static_cast<std::size_t>(c.at)] = {{"name", ""}, {"kind", "custom"}, {"lines", nlohmann::json::array()}};
        for (int s : c.spots) PactEditor::put(out["pactspirits"][static_cast<std::size_t>(spots_[static_cast<std::size_t>(s)].pact)], spots_[static_cast<std::size_t>(s)].spot, nullptr);
        PactEditor::writeLines(out, data_.pactspirits, data_.fates);
    } else {
        nlohmann::json& page = out["talents"][static_cast<std::size_t>(c.at)];
        if (c.kind == Kind::Talents) page["nodes"] = page["core"] = nlohmann::json::array();
        else if (auto it = std::ranges::find(page["core"], nlohmann::json(c.side)); it != page["core"].end()) page["core"].erase(it);
    }
    return out;
}

// A changed memory is a new one in the inventory, worn; the old one stays there.
void UpgradeOptions::keepOldMemories(nlohmann::json& build, const std::vector<int>& which) const {
    std::set<int> changed;
    for (int i : which)
        if (const UpgradeChange& c = changes_[static_cast<std::size_t>(i)]; c.kind == Kind::Memory) changed.insert(c.skill);
    if (changed.empty() || !build.contains("memory_equipped") || !build["memory_equipped"].is_object()) return;
    long long id = 0;
    for (const auto& m : arrayOf(build, "memory_inventory")) id = std::max(id, m.value("id", 0LL));
    static constexpr const char* kSlots[] = {"Origin", "Discipline", "Progress", "Base"};
    for (int slot : changed) {
        nlohmann::json entry = build["hero_memories"][static_cast<std::size_t>(slot)];
        entry.erase("slot");
        entry["id"] = ++id;
        build["memory_inventory"].push_back(std::move(entry));
        build["memory_equipped"][kSlots[slot]] = id;
    }
}
