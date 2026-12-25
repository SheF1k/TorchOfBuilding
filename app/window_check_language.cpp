// The window check's language run (Lang.h), a start of its own with TOB_LANG=zh_CN or ru: Settings, the Gear tab, the New item
// window, the Crafter, the Skills and Hero tabs, the menus and their windows and the Main panel have no English left but what is known to be (kEnglish and the game lines tlidb's pages do not have, listed in the report), and the build is
// the same as in English.
#include "window_check.h"

#include "CraftBoard.h"
#include "CraftDialog.h"
#include "Editors.h"
#include "FeedbackCheck.h"
#include "GearView.h"
#include "HeroEditor.h"
#include "Lang.h"
#include "LoadoutBar.h"
#include "MainWindow.h"
#include "NewItemWizard.h"
#include "SettingsDialog.h"
#include "SkillCard.h"
#include "SkillPicker.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>
#include <map>
#include <set>

namespace {

using windowcheck::Check;

// Names that stay as they are: files, programs, what is typed in English, and units.
QString withoutKnown(QString text) {
    static const QRegularExpression known(
        "<[^>]*>|https?://\\S+|torchofbuilding://|Open in TorchOfBuilding|TorchOfBuilding|Torchlight Infinite|TLI Companion|UE_game\\.log|Saved\\\\Logs|"
        "GitHub|Windows|\\bOK\\b|\\bI{2,3}\\b|OLED|DPS|Ctrl|Shift|Delete|F5|\\b\\d+x\\b|\\b\\d+(\\.\\d+)?\\s?[KMBTs]\\b|\\b[LRMO]\\b|English|"
        "Language|draft|issue|\\bID\\b|Custom modifiers|Crafter|TOB1:|tlicompanion\\.com|API|XD Inc|Discord|json|Tab\\b|tlidb|\\b[A-Z]{2}\\d\\b|Spell Damage|Helmet|"
        "\\b[A-Z]:\\\\\\S*(?: \\S+)*");
    return text.remove(known);
}
bool english(const QString& text) {
    static const QRegularExpression word("[A-Za-z]{2,}");
    return withoutKnown(text).contains(word);
}

// What a widget and all in it show or say on hover, but for text the player typed or the build holds.
QStringList textsIn(const QWidget& page, bool shownOnly) {
    QStringList out;
    for (const QWidget* w : page.findChildren<QWidget*>()) {
        if (shownOnly && !w->isVisibleTo(&page)) continue;   // the Crafter keeps its choices in lists out of sight
        if (const auto* slot = qobject_cast<const BoardSlot*>(w)) out << slot->shownText();
        else if (const auto* row = qobject_cast<const PickRow*>(w)) out << row->shown();
        else if (const auto* tabs = qobject_cast<const QTabBar*>(w))
            for (int i = 0; i < tabs->count(); ++i) out << tabs->tabText(i);
        out << w->toolTip();
        if (const auto* label = qobject_cast<const QLabel*>(w)) out << label->text();
        else if (const auto* button = qobject_cast<const QAbstractButton*>(w)) out << button->text();
        else if (const auto* edit = qobject_cast<const QLineEdit*>(w)) out << edit->placeholderText();
        else if (const auto* box = qobject_cast<const QComboBox*>(w))
            for (int i = 0; i < box->count(); ++i) out << box->itemText(i);
        else if (const auto* list = qobject_cast<const QListWidget*>(w))
            for (int i = 0; i < list->count(); ++i) out << list->item(i)->text();
        else if (const auto* group = qobject_cast<const QGroupBox*>(w)) out << group->title();
    }
    out.removeAll(QString());
    out.removeDuplicates();
    return out;
}

void checkPage(const QWidget& page, const QString& what, const Check& check, bool shownOnly = false, int least = 5) {
    const QStringList texts = textsIn(page, shownOnly);
    QStringList left;
    for (const QString& t : texts)
        if (english(t)) left << "\"" + t + "\"";
    check(texts.size() >= least && left.isEmpty(), QString("%1: %2 texts, none in English %3").arg(what).arg(texts.size()).arg(left.join(", ")));
}

void checkLines(const Check& check) {
    QStringList numbers;
    check(lang::key("Adds 12(10-15) - (3–4) Damage", &numbers) == "Adds # - # Damage" && numbers == QStringList({"12(10-15)", "(3–4)"}),
          "a line's rolls and ranges are told from its words");
    check(lang::line("+52 Max Life") != "+52 Max Life" && lang::line("+52 Max Life").contains("+52"), "a rolled line keeps its roll: " + lang::line("+52 Max Life"));
    const QString taken = lang::line("-30% additional damage taken while Energy Shield is active");
    check(taken.contains("-30%") && !english(taken), "a line whose range is below zero is found by its roll: " + taken);
    check(lang::name("Belt") == QString::fromUtf8(lang::running() == "ru" ? "Пояс" : "腰带"), "gear types have their names");
    check(lang::line("No such line 5") == "No such line 5", "a line without a translation stays as it is");
}

nlohmann::json openedBuild() {
    QFile file(QSettings().value("recentBuilds").toStringList().value(0));
    return file.open(QIODevice::ReadOnly) ? nlohmann::json::parse(file.readAll().toStdString(), nullptr, false) : nlohmann::json();
}

bool translatedText(const nlohmann::json& json) {
    return QString::fromStdString(json.dump()).contains(QRegularExpression("[\\p{Han}\\p{Cyrillic}]"));
}

// The New item window and the Crafter on each kind of item: nothing in English, and the item as in English.
void checkCrafting(const GearEditor& gear, const nlohmann::json& build, const Check& check, const QString& shots) {
    const CraftData& data = gear.craftData();
    const auto save = [&](QWidget& window, const QString& name) {
        if (!shots.isEmpty()) window.grab().save(QDir(shots).filePath(name + ".png"));
    };
    NewItemWizard wizard(data, [&gear](const nlohmann::json& item) { return gear.cardForItem(item); });
    wizard.show();
    checkPage(wizard, "New item: the slots", check, true);
    save(wizard, "wizard_slots");
    int kinds = 0, items = 0;
    QStringList left;
    for (const QString& slot : wizard.slotNames()) {
        wizard.chooseSlot(slot);
        for (const QString& type : wizard.typeNames()) {
            wizard.chooseType(type);
            for (const char* rarity : {"Rare", "Legendary"}) {
                wizard.chooseRarity(rarity);
                ++kinds;
                items += static_cast<int>(wizard.itemNames().size());
                for (const QString& t : textsIn(wizard, true))
                    if (english(t)) left << t;
            }
        }
    }
    left.removeDuplicates();
    check(kinds > 60 && items > 900 && left.isEmpty(), QString("New item: %1 lists with %2 items, none in English %3").arg(kinds).arg(items).arg(left.join(", ")));
    wizard.chooseSlot("Helmet");
    wizard.chooseType("INT Helmet");
    wizard.chooseRarity("Legendary");
    const auto all = wizard.itemNames().size();
    wizard.searchItems("Malign");
    const auto byEnglish = wizard.itemNames();
    wizard.searchItems(lang::name("Malign Embrace"));
    check(all > 1 && byEnglish.contains("Malign Embrace") && wizard.itemNames() == QStringList{"Malign Embrace"}, "New item: the search takes both languages");
    save(wizard, "wizard_items");

    struct Case {
        const char* name;
        const char* slot;
        nlohmann::json craft;
        std::vector<int> board;   // the slots to look at
        int tabs;
    };
    const auto crafted = [](const char* type, const char* base) { return nlohmann::json{{"kind", "crafted"}, {"type", type}, {"base", base}, {"ilvl", 100}}; };
    nlohmann::json corroded = crafted("INT Helmet", "Long Night Sorcerer's Mask");
    corroded["corrosion"] = "mutation";
    const auto legendary = [](const char* name, const char* corrosion) {
        return nlohmann::json{{"kind", "legendary"}, {"legendary", {{"name", name}}}, {"corrosion", corrosion}};
    };
    for (const Case& c : std::vector<Case>{{"wand", "Main Hand", crafted("Wand", "Headless Cleric Wand"), {0, 3, 6, 8}, 3},
                                           {"belt", "Belt", crafted("Belt", "Elder Sage Girdle"), {0, 7}, 3},
                                           {"mutated_helmet", "Helmet", corroded, {0, 8}, 3},
                                           {"vorax", "Chest", {{"kind", "vorax"}, {"type", "Vorax Limb: Chest"}, {"ilvl", 100}}, {0, 3}, 4},
                                           {"legendary", "Helmet", legendary("Malign Embrace", "desecration"), {}, 0},
                                           {"legendary_random", "Belt", legendary("Pantheon's Elegy", "none"), {}, 0},
                                           {"legendary_mutation", "Chest", legendary("Royal Cycle", "mutation"), {}, 0},
                                           {"legendary_aember", "Gloves", legendary("First Aember", "aember"), {}, 0}}) {
        CraftDialog dialog(data, c.slot, {{"slot", c.slot}, {"craft", c.craft}});
        dialog.resize(1280, 860);
        dialog.show();
        QStringList texts = textsIn(dialog, true), wrong;
        for (const int slot : c.board)
            for (int tab = 0; tab < c.tabs; ++tab) {
                dialog.selectSlot(slot);
                dialog.setPickerTab(tab);
                if (c.tabs == 4 && tab == 3) dialog.chooseOrgan("Silent Avowal");
                QApplication::processEvents();
                texts << textsIn(dialog, true);
                save(dialog, QString("crafter_%1_%2_%3").arg(c.name).arg(slot).arg(tab));
                // The first line that can be picked, so the slot and its roll show one too.
                if (tab == 0 && !dialog.pickerLines().isEmpty()) {
                    for (const QString& line : dialog.pickerLines()) {
                        dialog.pickLine(line);
                        if (dialog.slotText(slot) != "Empty affix") break;
                    }
                    texts << textsIn(dialog, true);
                }
            }
        for (int i = 0; i < dialog.legendaryBoardLines().size(); ++i) {
            dialog.selectLegendaryLine(i);
            QApplication::processEvents();
            texts << textsIn(dialog, true);
        }
        save(dialog, QString("crafter_%1").arg(c.name));
        texts.removeDuplicates();
        for (const QString& t : texts)
            if (english(t)) wrong << "\"" + t + "\"";
        check(texts.size() > 10 && wrong.isEmpty(), QString("the Crafter, %1: %2 texts, none in English %3").arg(c.name).arg(texts.size()).arg(wrong.join(", ")));
        const nlohmann::json made = dialog.item();
        const std::string wanted = c.craft.contains("legendary") ? c.craft["legendary"].value("name", "") : c.craft.value("base", c.craft.value("type", ""));
        check(!translatedText(made) && !made["lines"].empty() && made.value("name", "") == wanted, QString("the Crafter, %1: the item is in English").arg(c.name));
        check(CraftDialog(data, c.slot, made).item() == made, QString("the Crafter, %1: opened again, the item is the same").arg(c.name));
    }
    // The build's items, made in English, come back from the Crafter as they are.
    int same = 0, all_ = 0;
    for (const auto& item : build.value("inventory", nlohmann::json::array())) {
        if (!item.contains("craft")) continue;
        ++all_;
        const nlohmann::json again = CraftDialog(data, QString::fromStdString(item.value("slot", "")), item).item();
        same += again["lines"] == item["lines"] && again["name"] == item["name"];
    }
    check(all_ > 0 && same == all_, QString("the Crafter gives %1 of the build's %2 items back as they were").arg(same).arg(all_));

    // Two choices of a list that read the same in the language would share one DPS figure (ModDpsDelegate goes by the text).
    std::set<QString> twice;
    const auto unlike = [&twice](const nlohmann::json& list) {
        std::map<QString, std::string> seen;
        for (const auto& t : list) {
            if (!t.is_string()) continue;
            const auto [at, fresh] = seen.emplace(lang::line(QString::fromStdString(t.get<std::string>()).replace(" | ", "\n")), t.get<std::string>());
            if (!fresh && at->second != t.get<std::string>()) twice.insert(at->first);
        }
    };
    unlike(data.crafting["blending"]);
    for (const auto& type : data.gearTypes)
        if (type.is_object()) unlike(type.value("corrosion_base", nlohmann::json::array()));
    for (const auto& l : data.legendaries)
        if (l.is_object())
            for (const auto& options : l.value("variants", nlohmann::json::object())) unlike(options);
    check(twice.empty(), "no two choices of a list read the same in the language " + QStringList(twice.begin(), twice.end()).join(", "));
}

// The menus, the tabs' names, the Main panel, the loadouts and the windows the menus open.
void checkMain(MainWindow& w, const Check& check, const QString& shots) {
    const auto save = [&](QWidget& widget, const QString& name) {
        QApplication::processEvents();
        if (!shots.isEmpty()) widget.grab().save(QDir(shots).filePath(name + ".png"));
    };
    QStringList left;
    int entries = 0;
    for (const QToolButton* button : w.findChild<QToolBar*>()->findChildren<QToolButton*>())
        if (QMenu* menu = button->menu()) {
            QStringList texts{button->text()};
            for (const QAction* a : menu->actions()) texts << a->text() << a->toolTip();
            entries += static_cast<int>(menu->actions().size());
            for (const QString& t : texts)
                if (english(t)) left << t;
            menu->adjustSize();
            save(*menu, QString("menu_%1").arg(entries));
        }
    for (const QTabWidget* tabs : w.findChildren<QTabWidget*>())
        if (tabs->objectName() == "editTabs" || tabs->objectName() == "resultTabs")
            for (int i = 0; i < tabs->count(); ++i)
                if (++entries; english(tabs->tabText(i))) left << tabs->tabText(i);
    check(entries > 30 && left.isEmpty(), QString("the menus and tabs: %1 names, none in English %2").arg(entries).arg(left.join(", ")));

    auto* results = w.findChild<QTabWidget*>("resultTabs");
    auto* bar = w.findChild<LoadoutBar*>();
    check(results && bar, "the results and the loadout bar are there");
    if (!results || !bar) return;
    results->setCurrentIndex(0);
    auto* crit = w.findChild<QPushButton*>("maxHitCrit");
    auto* picker = w.findChild<QComboBox*>("dpsSkill");
    save(w, "main");
    for (int i = 0; i < std::max(1, picker->count()); ++i) {
        picker->setCurrentIndex(i);
        crit->setChecked(i % 2 == 1);
        QApplication::processEvents();
        checkPage(*results->widget(0), QString("the Main panel, skill %1").arg(i + 1), check, true);
    }
    crit->setChecked(false);
    picker->setCurrentIndex(0);
    save(*results->widget(0), "main_panel");
    checkPage(*bar, "the loadout bar", check, false, 3);
    if (LoadoutDialog* loadouts = bar->openEditor()) {
        bar->waitForDps();
        QStringList header;
        for (int c = 0; c < loadouts->table()->columnCount(); ++c)
            if (const QString t = loadouts->table()->horizontalHeaderItem(c)->text(); english(t)) header << t;
        for (int c = 0; c < loadouts->table()->columnCount(); ++c)
            if (const auto* cell = loadouts->table()->item(0, c); cell && english(cell->text())) header << cell->text();
        check(header.isEmpty(), "the loadouts' table is translated " + header.join(", "));
        checkPage(*loadouts, "Edit Loadouts", check);
        save(*loadouts, "loadouts");
        loadouts->hide();
    }

    // The windows the menus open wait for an answer: looked at and closed from inside.
    for (const char* name : {"gameImport", "importCode", "shareLink", "reportBug"}) {
        auto* entry = w.findChild<QAction*>(name);
        if (!entry || !entry->isVisible()) continue;
        bool seen = false;
        const auto look = [&](QWidget* window) {
            seen = true;
            checkPage(*window, QString("the window of ") + name, check, true, 3);
            save(*window, QString("window_") + name);
            window->close();
        };
        QTimer::singleShot(0, &w, [&] {
            if (QWidget* window = QApplication::activeModalWidget()) look(window);
        });
        entry->trigger();
        QApplication::processEvents();
        if (auto* report = w.findChild<QDialog*>("reportDialog"); report && !seen) look(report);
        check(seen, QString("the menu entry opens its window: ") + name);
    }
}

void showTab(MainWindow& w, const QString& name) {
    for (QTabWidget* tabs : w.findChildren<QTabWidget*>())
        if (tabs->objectName() == "editTabs")
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabBar()->tabData(i).toString() == name) tabs->setCurrentIndex(i);
    QApplication::processEvents();
}

// How much of skills.json's text the game's own translation covers; what it leaves in English goes in the report.
void checkSkillText(const nlohmann::json& skills, const Check& check, QStringList& lines) {
    int names = 0, named = 0, rows = 0, found = 0;
    std::set<QString> left;
    const auto name = [&](const std::string& text) {
        const QString plain = QString::fromStdString(text);
        const bool translated = !english(lang::skill(plain)) || !english(lang::text(plain));
        names += 1;
        named += translated ? 1 : 0;
        if (!translated) left.insert("name: " + plain);
    };
    const auto row = [&](const nlohmann::json& list) {
        for (const std::string& text : list.get<std::vector<std::string>>()) {
            const QString plain = QString::fromStdString(text);
            const bool translated = !english(lang::text(plain));
            rows += 1;
            found += translated ? 1 : 0;
            if (!translated) left.insert(lang::key(plain));
        }
    };
    for (const auto& [skill, card] : skills.items()) {
        name(skill);
        for (const auto& tag : card["tags"]) name(tag.get<std::string>());
        for (const auto& [stat, value] : card["stats"].items()) name(stat);
        for (const auto& block : card["description"]) row(block);
        for (const auto& level : card["levels"]) row(level["text"]);
        for (const auto& tier : card.value("tiers", nlohmann::json::array())) row(tier["lines"]);
    }
    for (const QString& l : left) lines << "     in English: " + l;
    check(names > 0 && named * 100 >= names * 99, QString("skills: %1 of %2 names, tags and stats are translated").arg(named).arg(names));
    check(rows > 0 && found * 100 >= rows * 95, QString("skills: %1 of %2 lines are translated").arg(found).arg(rows));
}

// The Skills tab on every skill and support of the build, its pickers and its hover card: nothing in English, and the
// build as it was.
void checkSkills(MainWindow& w, const Check& check, QStringList& lines, const QString& shots) {
    showTab(w, "skills");
    auto* skills = w.findChild<SkillsEditor*>();
    check(skills != nullptr, "the Skills tab is there");
    if (!skills) return;
    const auto save = [&](QWidget& widget, const QString& name) {
        QApplication::processEvents();
        if (!shots.isEmpty()) widget.grab().save(QDir(shots).filePath(name + ".png"));
    };
    std::set<QString> left;
    int pages = 0, texts = 0;
    for (const QString kind : {"active", "passive"})
        for (int i = 0; i < (kind == "active" ? 5 : 4); ++i) {
            skills->selectSkillForTest(kind.toStdString(), i);
            for (int support = 0; support < 5; ++support) {
                skills->selectSupportForTest(support);
                const QStringList shown = textsIn(*skills, true);
                ++pages;
                texts += static_cast<int>(shown.size());
                for (const QString& t : shown)
                    if (english(t)) left.insert(kind + ": " + t);
                if (support == 0 || support == 2) save(w, QString("skills_%1%2_%3").arg(kind).arg(i + 1).arg(support + 1));
            }
        }
    check(texts > pages && left.empty(), QString("the Skills tab: %1 texts on %2 slots, none in English %3").arg(texts).arg(pages)
                                             .arg(QStringList(left.begin(), left.end()).join(", ")));

    const nlohmann::json& cards = skills->skillData();
    checkSkillText(cards, check, lines);

    skills->selectSkillForTest("active", 0);
    if (const auto picker = skills->skillPicker("active", 0)) {
        picker->show();
        checkPage(*picker, "the skill picker", check, true);
        save(*picker, "picker_skill");
        const QStringList all = picker->shownForTest();
        check(!all.isEmpty() && !all.join(' ').contains(QRegularExpression("[\\p{Han}\\p{Cyrillic}]")), "the skill picker's skills keep their English names");
        const QString one = all.value(0);
        for (const QString& text : {one, lang::skill(one)}) {
            picker->searchForTest(text);
            check(picker->shownForTest().contains(one), "the skill picker finds " + one + " by " + text);
        }
        picker->hide();
    } else check(false, "slot 1 has a skill picker");
    for (int slot : {0, 1, 2})   // the Medium's, the canvas supports' and a plain one
        if (const auto picker = skills->supportPicker(slot)) {
            picker->show();
            checkPage(*picker, QString("the support picker of slot %1").arg(slot + 1), check, true);
            save(*picker, QString("picker_support%1").arg(slot + 1));
            picker->hide();
        }

    const auto [name, level] = skills->cardForTest("active:1");
    if (const auto card = cards.find(name.toStdString()); card != cards.end()) {
        SkillCard::showFor(&*card, name, level, {}, QRect(10, 10, 20, 20), nullptr, nullptr, true);
        checkPage(*SkillCard::instance(), "the hover card of " + name, check);
        save(*SkillCard::instance(), "skill_card");
        SkillCard::showFor(&*card, name, level, {}, QRect(10, 10, 20, 20));
        const QStringList plain = textsIn(*SkillCard::instance(), false);
        check(!plain.join(' ').contains(QRegularExpression("[\\p{Han}\\p{Cyrillic}]")), "the card stays in English on tabs that are");
        SkillCard::hideNow();
    } else check(false, "slot 2's skill has a card");

    const auto* undo = w.findChild<QAction*>("undo");
    check(undo && !undo->isEnabled() && !w.windowTitle().contains('*'), "looking through the skills changes nothing in the build");
}

// The Hero tab: the build's own page, then on a copy every trait tree with each trait's card, the memories' windows and
// the Scent Bottles. Nothing in English, and both builds stay in it.
void checkHero(MainWindow& w, const nlohmann::json& build, const Check& check, QStringList& lines, const QString& shots) {
    showTab(w, "hero");
    auto* hero = w.findChild<HeroEditor*>();
    check(hero != nullptr, "the Hero tab is there");
    if (!hero) return;
    const auto save = [&](QWidget& widget, const QString& name) {
        QApplication::processEvents();
        if (!shots.isEmpty()) widget.grab().save(QDir(shots).filePath(name + ".png"));
    };
    checkPage(*hero, "the Hero tab", check, true);
    save(w, "hero");
    const auto* undo = w.findChild<QAction*>("undo");
    check(undo && !undo->isEnabled() && !w.windowTitle().contains('*'), "showing the Hero tab changes nothing in the build");

    // Every line and name of the traits and memories, whatever level or tier it is shown at.
    std::set<QString> left;
    int texts = 0, found = 0;
    const auto text = [&](const nlohmann::json& english_) {
        if (!english_.is_string()) return;
        const QString plain = QString::fromStdString(english_.get<std::string>());
        ++texts;
        if (english(lang::text(plain))) left.insert(plain);
        else ++found;
    };
    const nlohmann::json none = nlohmann::json::array();
    for (const auto& tree : hero->traitData())
        for (const auto& node : tree["nodes"]) {
            text(node["name"]);
            for (const auto& level : node["levels"]) {
                for (const char* part : {"affix", "server_affix"})
                    for (const auto& l : level.value(part, none)) text(l);
                for (const auto& herb : level.value("ingredients", none))
                    for (const char* part : {"kind", "name", "text"}) text(herb[part]);
            }
        }
    for (const auto& a : hero->craftingData().value("memory_revival", none)) text(a["text"]);
    for (const QString& l : left) lines << "     in English: " + l;
    check(texts > 1500 && found * 100 >= texts * 99, QString("traits and revivals: %1 of %2 texts are translated").arg(found).arg(texts));

    nlohmann::json copy = build;
    copy["memory_inventory"] = none;
    HeroEditor page(hero->traitData(), hero->craftingData());
    nlohmann::json skills;
    if (const auto* tab = w.findChild<SkillsEditor*>()) skills = tab->skillData();
    page.setSkills(skills);
    page.setBuild(&copy);
    page.resize(1300, 800);
    QElapsedTimer time;
    time.start();
    std::set<QString> wrong;
    int cards = 0;
    const auto look = [&](const QWidget& widget, const QString& what) {
        for (const QString& t : textsIn(widget, true))
            if (english(t)) wrong.insert(what + ": " + t);
    };
    for (const auto& tree : page.traitData()) {
        const QString slug = QString::fromStdString(tree["slug"].get<std::string>());
        page.chooseTree(slug);
        page.resetTraits();
        for (int pass = 0; pass < 4; ++pass)   // a linked tree's outer traits open pick by pick
            for (const auto& node : tree["nodes"]) {
                const QString name = QString::fromStdString(node["name"].get<std::string>());
                if (node.value("required_level", 0) > 1 && pass < 3 && !page.boardTraits().filter(name + "|picked").size()) page.clickTrait(name);
                if (pass % 3) continue;
                page.showTraitCard(name);
                look(*page.hoverCard(), slug);
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // the cards before it, else each look takes longer
                ++cards;
            }
        look(page, slug);
        if (slug == "Spacetime_Illusion" || slug == "The_Ultimate_One" || slug == "Creative_Genius") save(page, "hero_" + slug);
    }
    page.chooseTree("The_Ultimate_One");
    page.showTraitCard("I Arrive Alongside Destiny");
    save(*page.hoverCard(), "hero_card_trait");
    lines << QString("     the trait trees took %1 ms").arg(time.restart());
    check(cards > 300 && wrong.empty(), QString("the Hero tab: %1 trait cards on every tree, none in English %2").arg(cards).arg(QStringList(wrong.begin(), wrong.end()).join(", ")));
    wrong.clear();

    // A new memory in each slot, crafted, revived and enhanced; the pickers find an affix by either language.
    for (int slot = 0; slot < 3; ++slot) {
        page.newMemory(slot);
        QDialog* window = page.enhancingDialog(slot);
        window->show();
        for (int row = 0; row < 4; ++row) {
            page.selectAffix(slot, row);
            auto* list = window->findChild<QListWidget*>();
            const QString family = list->item(std::min(row + 1, list->count() - 1))->data(Qt::UserRole).toString();
            page.reconstruct(slot, family);
            QApplication::processEvents();
            look(*window, "enhancing");
        }
        if (slot == 0) {
            save(*window, "memory_reconstruct");
            QLineEdit* search = nullptr;
            for (QLineEdit* e : window->findChildren<QLineEdit*>())
                if (e->isVisibleTo(window) && e->isClearButtonEnabled()) search = e;
            const auto shown = [&](const QString& word) {
                search->setText(word);
                return page.possibleAffixes(slot).size();
            };
            check(search && shown("Critical") > 0 && shown(QString::fromUtf8(lang::running() == "ru" ? "крит" : "暴击")) > 0,
                  "the possible affixes are found by either language's words");
            if (search) search->clear();
        }
        if (slot == 1) page.pickRevival(slot, page.revivalKeys(slot).value(0));
        for (QPushButton* b : window->findChildren<QPushButton*>())
            if (b->isCheckable()) b->setChecked(true);
        for (QTabBar* tabs : window->findChildren<QTabBar*>()) tabs->setCurrentIndex(0);
        QApplication::processEvents();
        look(*window, "enhancing");
        if (slot == 1) save(*window, "memory_upgrade");
        window->hide();
        QDialog* inventory = page.memoryInventoryDialog(slot);
        inventory->show();
        look(*inventory, "inventory");
        if (slot == 1) save(*inventory, "memory_inventory");
        inventory->hide();
        page.showMemoryCard(slot);
        look(*page.hoverCard(), "memory card");
        if (slot == 1) save(*page.hoverCard(), "hero_card_memory");
        page.wearMemory(slot, 0);
        page.showMemoryCard(slot);
        look(*page.hoverCard(), "empty slot");
    }
    QDialog* change = page.changeHeroDialog();
    change->show();
    look(*change, "Change Hero");
    save(*change, "hero_change");
    delete change;
    lines << QString("     the memories' windows took %1 ms").arg(time.restart());
    check(wrong.empty(), "the memories' windows and Change Hero have nothing in English " + QStringList(wrong.begin(), wrong.end()).join(", "));
    wrong.clear();

    // Sage's Scent Bottles, with an Elixir in the slot and an Ingredient picked.
    copy["skills"]["active"] = nlohmann::json::array({nullptr, {{"name", "Life Tonic"}, {"level", 20}}, {{"name", "Mana Tonic"}, {"level", 20}}, nullptr, nullptr});
    page.chooseTree("Licorice_Note");
    for (const char* name : {"Pungent Stimulant Salt", "Elixir of Immortality", "Licorice Tincture Blend"}) page.clickTrait(name);
    const auto bottles = page.ingredientSlots("basic");
    check(!bottles.empty() && !bottles[0].empty(), "Sage's bottle takes Ingredients");
    if (!bottles.empty()) page.pickIngredient("basic", 0, bottles[0].value(0));
    page.showScentPage(true);
    look(page, "Scent Bottle");
    save(page, "hero_scent");
    check(wrong.empty(), "the Scent Bottles have nothing in English " + QStringList(wrong.begin(), wrong.end()).join(", "));
    page.waitForDps();
    check(!translatedText(copy), "the build the Hero tab edited is in English");
}

} // namespace

void windowcheck::language(MainWindow& w, const Check& check, QStringList& lines) {
    const auto& offered = lang::all();
    const int now = static_cast<int>(std::find_if(offered.begin(), offered.end(), [](const lang::Language& l) { return l.code == lang::running(); }) - offered.begin());
    check(lang::running() == qEnvironmentVariable("TOB_LANG") && !lang::english(), "the app runs in the language asked for: " + lang::running());
    checkLines(check);

    // The Settings window.
    setting(w, "settingLanguageRestart");
    auto* dialog = w.findChild<SettingsDialog*>();
    auto* language = dialog ? dialog->findChild<QComboBox*>("settingLanguage") : nullptr;
    auto* restart = dialog ? dialog->findChild<QWidget*>("settingLanguageRestart") : nullptr;
    auto* gear = w.findChild<GearEditor*>();
    check(language && restart && gear, "the language setting and the Gear tab are there");
    if (!language || !restart || !gear) return;
    checkPage(*dialog, "Settings", check);
    check(language->itemText(now).contains("draft") && !language->itemText(0).contains("draft"), "the language is marked as a draft: " + language->itemText(now));
    if (auto* suggest = setting(w, "settingSuggestWording")) {
        suggest->click();
        auto* report = dialog->findChild<QDialog*>("translationDialog");
        check(report && report->isVisible(), "Suggest a better translation opens its window");
        if (report) {
            checkPage(*report, "the suggestion window", check);
            checkTranslationReport(*report, check);
            if (const QString shots = qEnvironmentVariable("TOB_LANGUAGE_SHOT"); !shots.isEmpty()) report->setObjectName("translationShot");
            else report->close();
        }
    } else check(false, "Settings has Suggest a better translation");
    language->setCurrentIndex(now);
    check(lang::saved() == lang::running() && restart->parentWidget()->isHidden(), "picking the running language asks for no restart");
    language->setCurrentIndex(0);
    check(lang::saved() == "en" && !restart->parentWidget()->isHidden(), "another one is kept and offers a restart");

    // The Gear tab: its own words, then every item's name and card.
    showTab(w, "gear");
    std::set<QString> missing;
    int rows = 0, found = 0, items = 0;
    for (ItemTile* tile : gear->findChildren<ItemTile*>()) {
        if (tile->id() <= 0) continue;
        ++items;
        const ItemCard before = gear->cardFor(tile->id()), after = inLanguage(before);
        for (const QString& t : {after.name, after.typeLine})
            if (english(t)) missing.insert("name: " + t);
        for (const auto& [section, heading] : after.headings)
            if (english(heading)) missing.insert("heading: " + heading);
        for (std::size_t i = 0; i < after.rows.size(); ++i)
            for (const QString& t : {after.rows[i].text, after.rows[i].detailText}) {
                if (t.isEmpty()) continue;
                ++rows;
                if (english(t)) missing.insert(t);
                else ++found;
            }
    }
    checkPage(*gear, "the Gear tab", check);
    for (const QString& m : missing) lines << "     in English: " + m;
    check(items > 0 && found * 100 >= rows * 95, QString("item cards: %1 of %2 rows of %3 items are translated").arg(found).arg(rows).arg(items));

    // Shown in the language, kept in English.
    const auto* undo = w.findChild<QAction*>("undo");
    check(undo && !undo->isEnabled() && !w.windowTitle().contains('*'), "showing it changes nothing in the build");
    QStringList labels = gear->inventoryLabels();
    check(!labels.isEmpty() && !labels.join(' ').contains(QRegularExpression("[\\p{Han}\\p{Cyrillic}]")), "the build's items keep their English names");
    // The search box finds an item by either language's words.
    if (const auto tiles = gear->findChildren<ItemTile*>(); !tiles.isEmpty()) {
        const int all = gear->inventoryShown();
        gear->searchInventory("+");
        const int both = gear->inventoryShown();
        gear->searchInventory(QString::fromUtf8(lang::running() == "ru" ? "урон" : "伤害"));
        const int other = gear->inventoryShown();
        gear->searchInventory("Damage");
        const int en = gear->inventoryShown();
        gear->searchInventory({});
        lines << QString("     inventory: %1 items, %2 with a +, %3 by the translated word, %4 by the English one").arg(all).arg(both).arg(other).arg(en);
        check(all == 0 || (other > 0 && en > 0), "the inventory search takes both languages");
    }

    // Dev: TOB_LANGUAGE_SHOT=<folder> saves the Settings panes, the Gear tab and its cards.
    const QString dir = qEnvironmentVariable("TOB_LANGUAGE_SHOT");
    const nlohmann::json build = openedBuild();
    if (dir.isEmpty()) {
        checkCrafting(*gear, build, check, {});
        checkSkills(w, check, lines, {});
        checkHero(w, build, check, lines, {});
        checkMain(w, check, {});
        return;
    }
    // The offscreen platform knows no fonts: the ones the real window has (lang::start).
    const QDir fonts(qEnvironmentVariable("WINDIR") + "/Fonts");
    for (const char* file : {"segoeui.ttf", "msyh.ttc", "msyhbd.ttc"}) QFontDatabase::addApplicationFont(fonts.filePath(file));
    QFont font("Segoe UI", 9);
    font.setFamilies({"Segoe UI", "Microsoft YaHei"});
    QApplication::setFont(font);
    for (QWidget* widget : w.findChildren<QWidget*>()) {   // those that took a font of their own before
        QFont own = widget->font();
        own.setFamilies(font.families());
        widget->setFont(own);
    }
    QApplication::processEvents();
    w.grab().save(QDir(dir).filePath("gear.png"));
    if (auto* popup = gear->findChild<ItemCardPopup*>()) {
        int shot = 0;
        for (ItemTile* tile : gear->findChildren<ItemTile*>()) {
            if (tile->id() <= 0) continue;
            popup->setDetails(++shot % 2 == 0);
            emit tile->hovered();
            QApplication::processEvents();
            popup->grab().save(QDir(dir).filePath(QString("card_%1.png").arg(shot)));
        }
        popup->hide();
    }
    auto* panes = dialog->findChild<QListWidget*>("settingsPanes");
    dialog->show();
    for (int i = 0; i < panes->count(); ++i) {
        panes->setCurrentRow(i);
        QApplication::processEvents();
        dialog->grab().save(QDir(dir).filePath(QString("settings_%1.png").arg(i + 1)));
    }
    if (auto* report = dialog->findChild<QDialog*>("translationShot")) {
        report->grab().save(QDir(dir).filePath("suggest.png"));
        report->close();
    }
    dialog->close();
    checkCrafting(*gear, build, check, dir);
    checkSkills(w, check, lines, dir);
    checkHero(w, build, check, lines, dir);
    checkMain(w, check, dir);
}
