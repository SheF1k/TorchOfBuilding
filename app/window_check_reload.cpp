// The window check's reload area: an Undo or Redo step reloads only the tabs that show a part of the build it changed
// (MainWindow::applyBuild), and leaves every tab as reloading all of them would.
#include "window_check.h"

#include "Editors.h"
#include "Effects.h"
#include "FollowerEditor.h"
#include "HeroEditor.h"
#include "MainWindow.h"
#include "PactEditor.h"
#include "SlateEditor.h"
#include "SummaryPage.h"
#include "TalentEditor.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QTabWidget>

#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace {

// What a tab shows: every box's and label's text and state, and its picture (the boards are drawn).
struct Shown {
    QStringList text;
    QImage picture;
};

Shown shownBy(QTabWidget* tabs, QWidget* tab) {
    for (int i = 0; i < tabs->count(); ++i)   // opened, so it is laid out at its real size
        if (tabs->widget(i) == tab || tabs->widget(i)->isAncestorOf(tab)) tabs->setCurrentIndex(i);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // rows a reload replaced
    QApplication::processEvents();
    Shown out;
    for (QWidget* w : tab->findChildren<QWidget*>()) {
        if (w->objectName().startsWith("ScrollLeft") || w->objectName().startsWith("ScrollRight")) continue;   // a tab bar's own
        QString text;
        if (auto* label = qobject_cast<QLabel*>(w)) text = label->text();
        else if (auto* combo = qobject_cast<QComboBox*>(w)) text = QString("%1 of %2").arg(combo->currentText()).arg(combo->count());
        else if (auto* button = qobject_cast<QAbstractButton*>(w)) text = button->text() + (button->isChecked() ? " (on)" : "");
        else if (auto* line = qobject_cast<QLineEdit*>(w)) text = line->text();
        else if (auto* plain = qobject_cast<QPlainTextEdit*>(w)) text = plain->toPlainText();
        else continue;
        out.text << QString("%1 %2%3%4: %5").arg(w->metaObject()->className(), w->objectName(), w->isEnabledTo(tab) ? "" : " off",
                                                 w->isVisibleTo(tab) ? "" : " hidden", text);
    }
    auto* page = tab->findChild<QScrollArea*>("summaryScroll");   // the Summary: all of it, not just what fits the window
    out.picture = (page && page->widget() ? page->widget() : tab)->grab().toImage();
    return out;
}

nlohmann::json readBuild(const QString& path) {
    std::ifstream in(std::filesystem::path(path.toStdWString()));
    return nlohmann::json::parse(in, nullptr, false);
}

} // namespace

// Each part of the build is swapped for another build's (one Undo step), then undone and redone; after each step every tab
// must show what it shows once all of them are reloaded. A part a tab shows but MainWindow.cpp lists as ignored by it
// (kHeroIgnores, ...), or SummaryPage::partsShown leaves out, fails here. `half` (0, 1): every other part, so the two halves
// run side by side.
void checkStepReloads(MainWindow& w, int half, const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    // Sparks and drifting nebulae would make two pictures of the same tab differ.
    const bool talentEffects = effects::talentPage(), slateAnimations = effects::slateAnimations();
    effects::setTalentPage(false);
    effects::setSlateAnimations(false);
    const std::vector<std::pair<const char*, QWidget*>> tabs = {
        {"Hero", w.heroEditor_},         {"Talents", w.talentEditor_}, {"Slates", w.slateEditor_}, {"Pactspirits", w.pactEditor_},
        {"Follower", w.followerEditor_}, {"Skills", w.skillsEditor_},  {"Gear", w.gearEditor_},   {"Summary", w.summary_}};
    // The Summary draws itself again when a part it shows changed; its Config section starts hidden.
    const bool configHidden = w.summary_->sectionHidden("Config");
    w.summary_->setSectionHidden("Config", false);
    auto* editTabs = w.findChild<QTabWidget*>("editTabs");
    QWidget* const openTab = editTabs->currentWidget();
    auto shown = [&] {
        std::vector<Shown> out;
        for (const auto& [name, tab] : tabs) out.push_back(shownBy(editTabs, tab));
        return out;
    };
    auto reloadAll = [&w] {
        const bool was = std::exchange(w.updating_, true);
        w.heroEditor_->setBuild(&w.build_);
        w.talentEditor_->setBuild(&w.build_);
        w.slateEditor_->setBuild(&w.build_, true);
        w.pactEditor_->setBuild(&w.build_);
        w.followerEditor_->setBuild(&w.build_, true);
        w.skillsEditor_->setBuild(&w.build_, true);
        w.gearEditor_->setBuild(&w.build_, true);
        w.updating_ = was;
        w.recalculate();
        w.summary_->refreshNow();
    };
    // Another hero with memories, prisms and different gear; the parts that belong together change together.
    const nlohmann::json other = readBuild(QDir(w.dataDir_).filePath("builds/youga_ultimate_one.json"));
    check(other.is_object(), "Undo's reload check has a second build (youga_ultimate_one.json)");
    if (!other.is_object()) return;
    const std::vector<std::vector<const char*>> parts = {{"hero", "traits"},
                                                         {"hero_memories", "memory_equipped", "memory_inventory"},
                                                         {"items", "equipped", "inventory"},
                                                         {"talents", "prism_inventory", "inverse_inventory"},
                                                         {"character_level"},
                                                         {"slates"},
                                                         {"pactspirits"},
                                                         {"follower"},
                                                         {"skills"},
                                                         {"config"},
                                                         {"extra_lines"}};
    const nlohmann::json before = w.build_;
    std::vector<std::pair<QString, nlohmann::json>> steps;   // what changes, and the build then
    for (const auto& group : parts) {
        nlohmann::json changed = w.build_;
        QStringList names;
        for (const char* part : group) {
            names << part;
            if (other.contains(part)) changed[part] = other[part];
            else changed.erase(part);
        }
        if (group.front() == std::string("character_level")) changed["character_level"] = 34;   // closes Talent Pages
        if (group.front() == std::string("extra_lines")) changed["extra_lines"] = {"+1% Spell Damage"};
        steps.emplace_back(names.join(", "), std::move(changed));
    }
    // A memory's base stat alone, which leaves the traits' levels as they are (the memories above change them too).
    steps.emplace_back("one memory's base stat", w.build_);
    for (const char* list : {"hero_memories", "memory_inventory"})
        if (auto& memories = steps.back().second[list]; memories.is_array() && !memories.empty() && memories[0].contains("memory"))
            memories[0]["memory"]["base"] = memories[0]["memory"].value("base", 0) == 0 ? 1 : 0;
    // A trait another tab shows something of: Ranger of Glory's Special Ammo slots are on the Skills tab.
    steps.emplace_back("the traits (Special Ammo)", w.build_);
    steps.back().second["hero"] = "Divineshot|Carino";
    steps.back().second["traits"] = {{"tree", "Ranger_of_Glory"}, {"picks", {"Ammo Expert", "", "Well Prepared"}}, {"picks_b", {"", "", ""}}};
    for (std::size_t s = half; s < steps.size(); s += 2) {
        auto& [what, changed] = steps[s];
        w.setBuild(std::move(changed), true);
        shown();   // each tab laid out with the other build's part once: a wider list resizes the panels, for all of them
        QStringList wrong;
        for (const bool redo : {false, true}) {
            w.undoRedo(redo);
            const std::vector<Shown> step = shown();
            const nlohmann::json buildAfterStep = w.build_;
            reloadAll();
            const std::vector<Shown> full = shown();
            for (std::size_t t = 0; t < tabs.size(); ++t) {
                const QString name = QString("%1 after %2").arg(tabs[t].first, redo ? "Redo" : "Undo");
                if (step[t].text != full[t].text) {
                    wrong << name;
                    for (int i = 0; i < std::min(step[t].text.size(), full[t].text.size()); ++i)
                        if (step[t].text[i] != full[t].text[i]) {
                            lines << "     " + name + ": \"" + step[t].text[i].left(120) + "\" instead of \"" + full[t].text[i].left(120) + "\"";
                            break;
                        }
                } else if (step[t].picture != full[t].picture) wrong << name + " (its picture)";
            }
            if (buildAfterStep != w.build_) wrong << QString("the build after ") + (redo ? "Redo" : "Undo");
        }
        w.undoRedo(false);
        check(wrong.isEmpty(), "Undo and Redo of " + what + " leave every tab as a full reload does" +
                                   (wrong.isEmpty() ? QString() : " (not: " + wrong.join("; ") + ")"));
    }
    w.summary_->setSectionHidden("Config", configHidden);
    editTabs->setCurrentWidget(openTab);
    check(w.build_ == before, "the parts undone, the build is as it was");
    effects::setTalentPage(talentEffects);
    effects::setSlateAnimations(slateAnimations);
}

void windowcheck::reload(Run& run) { checkStepReloads(run.w, 0, run.check, run.lines); }
void windowcheck::reload2(Run& run) { checkStepReloads(run.w, 1, run.check, run.lines); }
