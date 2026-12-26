// The Crafter self-check, area "undo" (craft_selftest.h).
// The editing windows' DPS strips and Undo: the Crafter, Memory Enhancing and slate crafting.
#include "craft_selftest.h"

#include "CraftUndo.h"
#include "DpsStrip.h"
#include "HeroEditor.h"
#include "SlateEditor.h"

#include "tob/Build.h"
#include "tob/Upgrades.h"

#include <QElapsedTimer>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>

#include <cmath>
#include <cstdio>
#include <functional>
#include <thread>

namespace {

// The Crafter's DPS strip (owner, 2026-11-21): editing a worn item shows the build's DPS with it as edited against the
// build as it is; emptying a damage affix lowers it. A Crafter opened with no build shows no strip.
void checkCrafterDps(const tob::GameData& game, const CraftData& data, nlohmann::json mia) {
    GearEditor gearTab(data);
    gearTab.setDpsFunction([&game](const nlohmann::json& b) { return tob::buildDps(game, b); });
    gearTab.setBuild(&mia);
    const nlohmann::json* wand = nullptr;
    for (const auto& it : mia["inventory"])
        if (it.value("id", 0LL) == 12) wand = &it;   // Headless Cleric Wand, worn in the main hand
    CraftDialog alone(data, "Main Hand", *wand);
    CraftDialog dialog(data, "Main Hand", *wand);
    gearTab.previewDps(dialog, 12, *wand);
    const auto settle = [&dialog] {
        QElapsedTimer t;
        t.start();
        do {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } while (dialog.dpsShown().pending && t.elapsed() < 30000);
        return dialog.dpsShown();
    };
    const CraftDialog::DpsShown before = settle();
    const double dps = tob::buildDps(game, mia);
    int elemental = -1;
    for (int s = 0; s < 6; ++s)
        if (dialog.slotText(s).contains("Elemental Damage")) elemental = s;
    if (elemental >= 0) dialog.setAffix(elemental, 0);
    const CraftDialog::DpsShown after = settle();
    std::printf("    Crafter DPS: %s\n      after emptying slot %d: %s\n", qPrintable(before.text), elemental, qPrintable(after.text));
    check(!alone.dpsShown().visible && before.visible && !before.pending && std::abs(before.base - dps) <= dps * 1e-9 &&
              std::abs(before.now - dps) <= dps * 1e-9 && before.text.contains("No change") &&
              before.text.contains("Main Hand") && before.text.contains("Before these changes"),
          "the Crafter shows the build's DPS with the item as worn (none without a build)");
    check(elemental >= 0 && !after.pending && after.now < after.base * 0.999 && std::abs(after.base - dps) <= dps * 1e-9 &&
              after.text.contains(QString::fromUtf8("−")),
          "emptying a damage affix in the Crafter lowers the DPS it shows");
    if (const char* shot = env("TOB_CRAFT_DPS_SHOT")) {
        dialog.resize(1280, 860);
        dialog.show();
        for (int k = 0; k < 5; ++k) QApplication::processEvents();
        dialog.grab().save(shot);
    }
}

// Waits (at most 30 s) until the strip has worked out its figures.
DpsStrip::Shown settleStrip(const std::function<DpsStrip::Shown()>& shown) {
    QElapsedTimer t;
    t.start();
    do {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } while (shown().pending && t.elapsed() < 30000);
    return shown();
}

// Memory Enhancing's DPS strip (owner, 2026-11-22): the window weighs the memory as edited against the build as it was
// when the window opened; swapping one of Mia's Progress memory's random affixes changes it.
void checkHeroMemoryDps(const tob::GameData& game, const CraftData& data, nlohmann::json mia) {
    HeroEditor page(game.traits, data.crafting);
    page.setBuild(&mia);
    check(page.enhancingDps(2)->shown().visible == false, "Memory Enhancing shows no DPS strip without a DPS function");
    page.setDpsFunction([&game](const nlohmann::json& b) { return tob::buildDps(game, b); });
    const double dps = tob::buildDps(game, mia);
    QDialog* enhance = page.enhancingDialog(2);   // Progress
    enhance->show();
    DpsStrip* strip = page.enhancingDps(2);
    const DpsStrip::Shown before = settleStrip([strip] { return strip->shown(); });
    page.selectAffix(2, 2);   // the first random affix: +104% Spell Critical Strike Rating
    QString other;
    for (const QString& a : page.possibleAffixes(2))
        if (other.isEmpty() && a.contains("Max Life")) other = QString(a).replace("X", "#");
    page.reconstruct(2, other);
    const DpsStrip::Shown after = settleStrip([strip] { return strip->shown(); });
    std::printf("    Memory Enhancing DPS: %s\n      with %s: %s\n", qPrintable(before.text), qPrintable(other), qPrintable(after.text));
    check(before.visible && !before.pending && std::abs(before.base - dps) <= dps * 1e-9 &&
              std::abs(before.now - dps) <= dps * 1e-9 && before.text.contains("No change") &&
              before.text.contains("Before these changes"),
          "Memory Enhancing shows the build's DPS with the memory as worn");
    check(!other.isEmpty() && !after.pending && after.now < after.base * 0.999 && std::abs(after.base - dps) <= dps * 1e-9 &&
              std::abs(after.now - tob::buildDps(game, mia)) <= after.now * 1e-9,
          "swapping a memory's crit affix for Max Life lowers the DPS Memory Enhancing shows");
    if (const char* shot = env("TOB_HERO_DPS_SHOT")) {
        QApplication::processEvents();
        enhance->grab().save(shot);
    }
    enhance->hide();
}

// Slate crafting's DPS strip (owner, 2026-11-22): clearing a Goddess of Knowledge slate's +1 Spell Skill Level node
// lowers the DPS it shows, against the board as it was when the window opened.
void checkSlateDps(const tob::GameData& game, const CraftData& data, nlohmann::json mia) {
    SlateEditor editor(data.slates);
    editor.setDpsFunction([&game](const nlohmann::json& b) { return tob::buildDps(game, b); });
    editor.setBuild(&mia);
    const double dps = tob::buildDps(game, mia);
    editor.selectSlateForTest(4);   // Goddess of Knowledge's Divinity (L), on the board
    editor.openCrafter();
    DpsStrip* strip = editor.crafterDpsForTest();
    const DpsStrip::Shown before = settleStrip([strip] { return strip->shown(); });
    int level = -1;
    const QStringList nodes = editor.craftSlotsForTest();
    for (int k = 0; k < nodes.size(); ++k)
        if (level < 0 && nodes[k].endsWith("+1 Spell Skill Level")) level = k;
    if (level >= 0) {
        editor.craftSelectForTest(level);
        editor.craftRemoveForTest();
    }
    const DpsStrip::Shown after = settleStrip([strip] { return strip->shown(); });
    std::printf("    Slate crafting DPS: %s\n      without its +1 Spell Skill Level: %s\n", qPrintable(before.text),
                qPrintable(after.text));
    check(before.visible && !before.pending && std::abs(before.base - dps) <= dps * 1e-9 &&
              std::abs(before.now - dps) <= dps * 1e-9 && before.text.contains("No change"),
          "slate crafting shows the build's DPS with the slate as placed");
    check(level >= 0 && !after.pending && after.now < after.base * 0.999 && std::abs(after.base - dps) <= dps * 1e-9 &&
              after.text.contains(QString::fromUtf8("−")),
          "clearing a slate's +1 Spell Skill Level lowers the DPS slate crafting shows");
    if (const char* shot = env("TOB_SLATE_DPS_SHOT")) {
        QApplication::processEvents();
        editor.crafterForTest()->grab().save(shot);
    }
    editor.crafterForTest()->hide();
}

// The editors' DPS strips: the Crafter, Memory Enhancing and slate crafting.
void checkDpsStrips(const tob::GameData& game, const CraftData& data, const nlohmann::json& mia) {
    checkCrafterDps(game, data, mia);
    checkHeroMemoryDps(game, data, mia);
    checkSlateDps(game, data, mia);
}

// --- Undo / Redo in the crafting windows (owner, 2026-11-23) ---------------------------------------------------------

// An edit becomes its step once control is back in the event loop.
void settleUndo() {
    for (int k = 0; k < 3; ++k) QApplication::processEvents();
}

// The window's Ctrl+Z, and its Ctrl+Y and Ctrl+Shift+Z, as pressing them (their shortcuts' activated signal).
bool pressUndoKey(QWidget* window, bool redo) {
    for (QShortcut* key : window->findChildren<QShortcut*>()) {
        const QList<QKeySequence> keys = key->keys();
        const bool isUndo = keys.contains(QKeySequence(Qt::CTRL | Qt::Key_Z));
        const bool isRedo = keys.contains(QKeySequence(Qt::CTRL | Qt::Key_Y)) && keys.contains(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
        if (key->context() == Qt::WindowShortcut && (redo ? isRedo : isUndo)) {
            emit key->activated();
            return true;
        }
    }
    return false;
}

// The window's Undo and Redo buttons, enabled as its history allows.
bool undoButtonsShow(QWidget* window, bool undo, bool redo) {
    QPushButton *u = nullptr, *r = nullptr;
    for (QPushButton* b : window->findChildren<QPushButton*>()) {
        if (b->text() == "Undo") u = b;
        if (b->text() == "Redo") r = b;
    }
    return u && r && u->isEnabled() == undo && r->isEnabled() == redo;
}

// The Crafter: emptying two affixes is two steps, a slider dragged in one go one more; Ctrl+Z / the button go back
// step by step to the item as opened (the DPS strip back at "No change"), Redo forward again; a new edit after an Undo
// drops the steps undone.
void checkCrafterUndo(const tob::GameData& game, const CraftData& data, nlohmann::json mia) {
    GearEditor gearTab(data);
    gearTab.setDpsFunction([&game](const nlohmann::json& b) { return tob::buildDps(game, b); });
    gearTab.setBuild(&mia);
    const nlohmann::json* wand = nullptr;
    for (const auto& it : mia["inventory"])
        if (it.value("id", 0LL) == 12) wand = &it;   // Headless Cleric Wand, worn in the main hand
    CraftDialog dialog(data, "Main Hand", *wand);
    gearTab.previewDps(dialog, 12, *wand);
    CraftUndo* undo = dialog.undoHistory();
    const nlohmann::json opened = dialog.item();
    const auto slotTexts = [&dialog] {
        QStringList out;
        for (int s = 0; s < 6; ++s) out << dialog.slotText(s);
        return out;
    };
    const QStringList openedSlots = slotTexts();
    std::vector<int> filled;
    for (int s = 0; s < 6; ++s)
        if (dialog.slotText(s) != "Empty affix") filled.push_back(s);
    check(undo && undo->steps() == 0 && !undo->canUndo() && undoButtonsShow(&dialog, false, false),
          "the Crafter opens with nothing to undo");
    if (!undo || filled.size() < 2) {
        check(false, "the Crafter's wand has two affixes to empty");
        return;
    }
    dialog.setAffix(filled[0], 0);
    settleUndo();
    const nlohmann::json one = dialog.item();
    dialog.setAffix(filled[1], 0);
    settleUndo();
    const nlohmann::json two = dialog.item();
    check(undo->steps() == 2 && one != opened && two != one && undoButtonsShow(&dialog, true, false),
          "each emptied affix in the Crafter is one Undo step");
    // A slider moved through several values before the window gets control back: one step.
    QSlider* slider = nullptr;
    for (RollEditor* roll : dialog.findChildren<RollEditor*>())
        if (!roll->text().isEmpty())
            for (QSlider* sl : roll->findChildren<QSlider*>())
                if (!slider && !sl->isHidden() && sl->maximum() >= 3) slider = sl;
    if (slider) {
        const int start = slider->value();
        for (int k = 1; k <= 3; ++k) slider->setValue((start + k) % (slider->maximum() + 1));
        settleUndo();
    }
    const nlohmann::json rolled = dialog.item();
    check(slider && undo->steps() == 3 && rolled != two, "a roll's slider moved in one go is one Undo step in the Crafter");
    check(pressUndoKey(&dialog, false) && dialog.item() == two, "Ctrl+Z in the Crafter undoes the roll");
    check(undo->undo() && dialog.item() == one && undo->undo() && dialog.item() == opened && slotTexts() == openedSlots &&
              !undo->canUndo() && undoButtonsShow(&dialog, false, true),
          "Undo in the Crafter goes back step by step to the item as opened, each affix in its slot");
    const DpsStrip::Shown back = settleStrip([&dialog] {
        const auto d = dialog.dpsShown();
        return DpsStrip::Shown{d.visible, d.pending, d.base, d.now, d.text};
    });
    check(!back.pending && back.text.contains("No change"), "the Crafter's DPS strip follows Undo back to no change");
    check(pressUndoKey(&dialog, true) && dialog.item() == one && undo->redo() && dialog.item() == two &&
              undoButtonsShow(&dialog, true, true),
          "Ctrl+Y and Redo in the Crafter put the steps back");
    const DpsStrip::Shown redone = settleStrip([&dialog] {
        const auto d = dialog.dpsShown();
        return DpsStrip::Shown{d.visible, d.pending, d.base, d.now, d.text};
    });
    check(!redone.pending && redone.now < redone.base * 0.999, "the Crafter's DPS strip follows Redo");
    undo->undo();
    dialog.setAffix(filled[1], 0);
    settleUndo();
    check(dialog.item() == two && !undo->canRedo() && undo->steps() == 2, "an edit after an Undo in the Crafter drops the steps undone");
}

// Memory Enhancing: swapping an affix is one step; Undo puts the memory back as worn (and its DPS strip at no change),
// Redo the swap; opening the window again starts a new history.
void checkHeroMemoryUndo(const tob::GameData& game, const CraftData& data, nlohmann::json mia) {
    HeroEditor page(game.traits, data.crafting);
    page.setBuild(&mia);
    page.setDpsFunction([&game](const nlohmann::json& b) { return tob::buildDps(game, b); });
    QDialog* enhance = page.enhancingDialog(2);   // Progress
    enhance->show();
    CraftUndo* undo = page.enhancingUndo(2);
    DpsStrip* strip = page.enhancingDps(2);
    settleStrip([strip] { return strip->shown(); });
    const nlohmann::json worn = mia["hero_memories"][2];
    page.selectAffix(2, 2);
    QString other;
    for (const QString& a : page.possibleAffixes(2))
        if (other.isEmpty() && a.contains("Max Life")) other = QString(a).replace("X", "#");
    page.reconstruct(2, other);
    settleUndo();
    const nlohmann::json swapped = mia["hero_memories"][2];
    check(undo && undo->steps() == 1 && swapped != worn && undoButtonsShow(enhance, true, false),
          "a reconstructed affix is one Undo step in Memory Enhancing");
    check(pressUndoKey(enhance, false) && mia["hero_memories"][2] == worn && !undo->canUndo(),
          "Ctrl+Z in Memory Enhancing puts the memory back as worn");
    const DpsStrip::Shown back = settleStrip([strip] { return strip->shown(); });
    check(!back.pending && back.text.contains("No change"), "Memory Enhancing's DPS strip follows Undo back to no change");
    check(pressUndoKey(enhance, true) && mia["hero_memories"][2] == swapped && undoButtonsShow(enhance, true, false),
          "Ctrl+Y in Memory Enhancing redoes the swap");
    const DpsStrip::Shown redone = settleStrip([strip] { return strip->shown(); });
    check(!redone.pending && redone.now < redone.base * 0.999, "Memory Enhancing's DPS strip follows Redo");
    enhance->hide();
    page.enhancingDialog(2)->show();
    check(undo->steps() == 0 && !undo->canUndo(), "Memory Enhancing opened again starts a new history");
    enhance->hide();
}

// Slate crafting: clearing a node is one step; Undo inscribes it again (the board's lines and the DPS strip follow),
// Redo clears it; another slate selected starts a new history.
void checkSlateUndo(const tob::GameData& game, const CraftData& data, nlohmann::json mia) {
    SlateEditor editor(data.slates);
    editor.setDpsFunction([&game](const nlohmann::json& b) { return tob::buildDps(game, b); });
    editor.setBuild(&mia);
    editor.selectSlateForTest(4);   // Goddess of Knowledge's Divinity (L), on the board
    editor.openCrafter();
    QDialog* crafter = editor.crafterForTest();
    CraftUndo* undo = editor.crafterUndoForTest();
    DpsStrip* strip = editor.crafterDpsForTest();
    settleStrip([strip] { return strip->shown(); });
    const QStringList before = editor.craftSlotsForTest();
    const nlohmann::json lines = mia["slates"][4]["lines"];
    int level = -1;
    for (int k = 0; k < before.size(); ++k)
        if (level < 0 && before[k].endsWith("+1 Spell Skill Level")) level = k;
    editor.craftSelectForTest(std::max(0, level));
    settleUndo();
    check(undo && undo->steps() == 0, "selecting a slate's node is no Undo step in slate crafting");
    editor.craftRemoveForTest();
    settleUndo();
    const QStringList cleared = editor.craftSlotsForTest();
    check(level >= 0 && undo && undo->steps() == 1 && cleared != before && undoButtonsShow(crafter, true, false),
          "clearing a slate's node is one Undo step in slate crafting");
    check(pressUndoKey(crafter, false) && editor.craftSlotsForTest() == before && mia["slates"][4]["lines"] == lines,
          "Ctrl+Z in slate crafting inscribes the node again");
    const DpsStrip::Shown back = settleStrip([strip] { return strip->shown(); });
    check(!back.pending && back.text.contains("No change"), "slate crafting's DPS strip follows Undo back to no change");
    check(pressUndoKey(crafter, true) && editor.craftSlotsForTest() == cleared, "Ctrl+Shift+Z in slate crafting clears it again");
    const DpsStrip::Shown redone = settleStrip([strip] { return strip->shown(); });
    check(!redone.pending && redone.now < redone.base * 0.999, "slate crafting's DPS strip follows Redo");
    editor.selectSlateForTest(3);
    check(!undo->canUndo() && !undo->canRedo(), "another slate selected starts slate crafting's history again");
    crafter->hide();
}

void checkCraftUndo(const tob::GameData& game, const CraftData& data, const nlohmann::json& mia) {
    checkCrafterUndo(game, data, mia);
    checkHeroMemoryUndo(game, data, mia);
    checkSlateUndo(game, data, mia);
}

} // namespace

void selftestUndo(const Selftest& self) {
    const nlohmann::json mia = readJson(self.dataDir / "builds" / "Mia_Sage_2.json");
    checkDpsStrips(self.game, self.data, mia);
    checkCraftUndo(self.game, self.data, mia);
}
