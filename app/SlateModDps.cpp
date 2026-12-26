// Slate crafting's DPS beside each talent (owner, 2026-12-10; ModDps.h): the slate's nodes and the talents the selected
// one can take. Each value is the build's DPS with the board as it is against the same with that one talent changed,
// the copies and the Nether King's effects it brings included.
#include "SlateEditor.h"
#include "CraftBoard.h"
#include "ModDps.h"
#include "Theme.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
// Into the slot's list: in its place, or after the last one (craftPick).
void putAt(nlohmann::json& list, int index, const nlohmann::json& value) {
    if (!list.is_array()) list = nlohmann::json::array();
    if (index < static_cast<int>(list.size())) list[static_cast<std::size_t>(index)] = value;
    else list.push_back(value);
}
const char* listOf(int group) { return group == 0 ? "fixed" : group == 1 ? "branded" : group == 2 ? "mods" : "core_talents"; }
} // namespace

// What craftPick puts in the slot's list.
std::pair<std::string, nlohmann::json> SlateEditor::craftEntry(const CraftSlot& slot, const CraftOption& option) {
    nlohmann::json value = option.text.toStdString();
    if (slot.group == 2)
        value = {{"god", option.pool.toStdString()}, {"kind", option.kind}, {"text", option.text.toStdString()}, {"name", option.name.toStdString()}};
    if (slot.group == 3) value = option.data.toString().toStdString();
    return {listOf(slot.group), value};
}

nlohmann::json SlateEditor::withCraft(const std::function<void(nlohmann::json&)>& change, bool moves) {
    nlohmann::json copy = *build_;
    nlohmann::json* const own = build_;
    build_ = &copy;
    craftChange(slates()[static_cast<std::size_t>(selected_)], change, moves);
    updateSparks();
    build_ = own;
    nlohmann::json& s = copy["slates"][static_cast<std::size_t>(selected_)];
    if (!s.contains("cell")) {
        for (const char* key : {"effective_lines", "core_talent_effect", "unsettled"}) s.erase(key);
        s["cell"] = nlohmann::json::array({-1, -1});
    }
    return copy;
}

ModDpsPass SlateEditor::modDpsPass() {
    ModDpsPass pass;
    const nlohmann::json* s = selected();
    if (!build_ || !s || !crafter_ || !crafter_->isVisible()) return pass;
    const auto nodes = craftSlots();
    if (nodes.size() != craftSlotRows_.size() || craftSlot_ >= static_cast<int>(nodes.size())) return pass;
    const bool netherKing = s->value("kind", "") == "netherking";
    pass.key = std::to_string(std::hash<std::string>{}(build_->dump())) + "|" + std::to_string(selected_);
    const bool placed = s->contains("cell");
    pass.build = [this, placed] { return placed ? *build_ : withCraft([](nlohmann::json&) {}, false); };
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const CraftSlot& slot = nodes[i];
        if (slot.text.isEmpty()) continue;
        ModDpsAsk ask;
        ask.id = QString("node %1").arg(i);
        ask.own = true;
        ask.key = pass.key + "|without " + std::to_string(i);
        ask.build = [this, slot, moves = netherKing && slot.group == 1] {
            return withCraft([&](nlohmann::json& t) {
                nlohmann::json& list = t[listOf(slot.group)];
                if (list.is_array() && slot.index < static_cast<int>(list.size())) list.erase(static_cast<std::size_t>(slot.index));
            }, moves);
        };
        ask.show = [box = QPointer<BoardSlot>(craftSlotRows_[i])](const ModDpsValue& v) {
            if (box) box->setDps(v);
        };
        ask.onScreen = ModDps::onScreen(craftSlotRows_[i]);
        pass.asks.push_back(std::move(ask));
    }
    const CraftSlot& slot = nodes[static_cast<std::size_t>(craftSlot_)];
    for (std::size_t k = 0; k < craftShown_.size() && k < craftOptionRows_.size(); ++k) {
        const CraftOption& option = craftShown_[k];
        if (!option.enabled) continue;
        ModDpsAsk ask;
        ask.id = QString("pick %1 %2").arg(craftSlot_).arg(option.text);
        const auto [key, value] = craftEntry(slot, option);
        ask.key = option.text == slot.text ? pass.key : pass.key + "|" + key + std::to_string(slot.index) + value.dump();
        ask.build = [this, key, value, index = slot.index, moves = netherKing && slot.group == 1] {
            return withCraft([&](nlohmann::json& t) { putAt(t[key], index, value); }, moves);
        };
        ask.show = [this, row = QPointer<PickRow>(craftOptionRows_[k])](const ModDpsValue& v) {
            if (row) row->setDps(v);
            craftValueIn();
        };
        ask.onScreen = ModDps::onScreen(craftOptionRows_[k]);
        pass.asks.push_back(std::move(ask));
    }
    // A Banishment slate's effect.
    if (!craftEffect_->isVisibleTo(crafter_)) return pass;
    ModDpsDelegate* column = ModDpsDelegate::on(craftEffect_);
    for (int k = 0; k < craftEffect_->count(); ++k) {
        const QString text = craftEffect_->itemText(k);
        const std::string effect = craftEffect_->itemData(k).toString().toStdString();
        ModDpsAsk ask;
        ask.id = "effect " + text;
        ask.key = effect == s->value("effect", "") ? pass.key : pass.key + "|effect " + effect;
        ask.build = [this, effect] { return withCraft([&](nlohmann::json& t) { t["effect"] = effect; }, false); };
        ask.show = [column = QPointer<ModDpsDelegate>(column), text](const ModDpsValue& v) {
            if (column) column->set(text, v);
        };
        ask.onScreen = ModDps::onScreen(craftEffect_->view()->viewport());
        pass.asks.push_back(std::move(ask));
    }
    return pass;
}

// "Sort by DPS%" (a tester's request, 2026-12-22), kept between runs.
QPushButton* SlateEditor::makeCraftSort() {
    const bool kept = !QCoreApplication::organizationName().isEmpty();   // not from the self-check
    craftSort_ = new QPushButton(tr("Sort by DPS%"));
    craftSort_->setCheckable(true);
    craftSort_->setToolTip(tr("Lists the talents by the DPS each would add, best first"));
    craftSort_->setChecked(kept && QSettings().value("slateSortByDps", false).toBool());
    craftSort_->setVisible(modDps_->active());
    theme::onChange(craftSort_, [b = craftSort_] { b->setStyleSheet(theme::colouredButton(theme::current().gain)); });
    craftSortTimer_ = new QTimer(crafter_);
    craftSortTimer_->setSingleShot(true);
    craftSortTimer_->setInterval(300);
    connect(craftSortTimer_, &QTimer::timeout, this, [this] {
        // Rows do not move under the pointer while values are still coming; once all are in, the list is put in
        // order wherever it is.
        if (!modDps_->pending() || !craftRowsHost_->visibleRegion().contains(craftRowsHost_->mapFromGlobal(QCursor::pos())))
            sortCraftOptions();
        else craftValueIn();   // looked at again shortly: the last value may have come meanwhile
    });
    connect(craftSort_, &QPushButton::toggled, this, [this, kept](bool on) {
        if (kept) QSettings().setValue("slateSortByDps", on);
        showCraftOptions();   // off: back in the game's order
    });
    return craftSort_;
}

void SlateEditor::craftValueIn() {
    if (craftSort_ && craftSort_->isChecked() && !craftSortTimer_->isActive()) craftSortTimer_->start();
}

void SlateEditor::sortCraftOptions() {
    if (!craftSort_ || !craftSort_->isChecked() || craftOptionRows_.size() != craftShown_.size()) return;
    // Those with a value first; one that cannot be picked, or has no value yet, after them.
    const auto known = [this](std::size_t i) {
        const ModDpsValue& v = craftOptionRows_[i]->dps();
        return v.known && !std::isnan(v.change);
    };
    std::vector<std::size_t> order(craftShown_.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (known(a) != known(b)) return known(a);
        if (!known(a)) return false;
        const ModDpsValue &x = craftOptionRows_[a]->dps(), &y = craftOptionRows_[b]->dps();
        return x.change != y.change ? x.change > y.change : x.amount > y.amount;   // both without end from 0 DPS: the amounts
    });
    if (std::is_sorted(order.begin(), order.end())) return;
    std::vector<CraftOption> shown;
    std::vector<PickRow*> rows;
    for (const std::size_t i : order) {
        shown.push_back(craftShown_[i]);
        rows.push_back(craftOptionRows_[i]);
    }
    craftShown_ = std::move(shown);
    craftOptionRows_ = std::move(rows);
    // The layout's own items, put back in the new order: taking each row out and adding it again searches the whole
    // list for it, 0.3 s on a named slate's 800.
    std::map<QWidget*, QLayoutItem*> items;
    std::vector<QLayoutItem*> others;   // the stretch at the end
    while (craftRows_->count() > 0) {
        QLayoutItem* item = craftRows_->takeAt(craftRows_->count() - 1);
        if (item->widget()) items[item->widget()] = item;
        else others.push_back(item);
    }
    for (PickRow* row : craftOptionRows_) craftRows_->addItem(items.at(row));
    for (QLayoutItem* item : others) craftRows_->addItem(item);
}

QStringList SlateEditor::craftRowsForTest() const {
    std::vector<std::pair<int, QString>> at;
    craftRows_->activate();
    for (std::size_t i = 0; i < craftOptionRows_.size(); ++i) at.emplace_back(craftOptionRows_[i]->y(), craftShown_[i].text);
    std::stable_sort(at.begin(), at.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    QStringList out;
    for (const auto& [y, text] : at) out << text;
    return out;
}

ModDpsValue SlateEditor::craftSlotDps(int slot) const {
    return slot >= 0 && slot < static_cast<int>(craftSlotRows_.size()) ? craftSlotRows_[static_cast<std::size_t>(slot)]->dps() : ModDpsValue{};
}

ModDpsValue SlateEditor::craftOptionDps(const QString& text) const {
    for (std::size_t k = 0; k < craftShown_.size() && k < craftOptionRows_.size(); ++k)
        if (craftShown_[k].text == text) return craftOptionRows_[k]->dps();
    return {};
}
