#pragma once

#include "GearView.h"
#include "PriceCheck.h"

#include <QDialog>
#include <QString>
#include <QStringList>

#include <nlohmann/json.hpp>

#include <functional>
#include <vector>

class ItemCardPopup;
class QLabel;
class QPushButton;
class TileGrid;

// An item price-checked in game while the app was open: kept for this run only, never in the build (owner, 2026-12-06).
struct PriceCheckedItem {
    QString time;           // when it was checked, local clock ("14:08")
    nlohmann::json item;    // the inventory item it makes (no id); null when it cannot be read
    QStringList notes;      // what to check on it (amber), or why it cannot be read
    bool added = false;     // added to the build in this run
    gamelog::CheckKind kind = gamelog::CheckKind::Gear;   // the tab it goes to
    gamelog::PriceCheck check;   // the search it came from (a later one with more rows ticked replaces it)
};

// One tab's view of the list: its kind of item, its tiles, and its cards (an ItemCard shown by the list, or the tab's
// own card through showCard / hideCard).
struct GameItemsShelf {
    gamelog::CheckKind kind = gamelog::CheckKind::Gear;
    QString what;    // "items", "memories", "slates"
    bool single = false;                   // one at a time (a follower's skill goes in one slot)
    QString addText = "Add to inventory";  // the accept button
    std::function<void(ItemTile*, long long, const nlohmann::json&)> fillTile;
    std::function<ItemCard(const nlohmann::json&)> card;
    std::function<void(const nlohmann::json&, const QStringList&, const QRect&)> showCard;
    std::function<void()> hideCard;
};

// "Import from Game": the price-checked items of one tab's kind, newest first, as inventory tiles with their cards on
// hover. Tick some and Add to inventory; Clear list forgets that kind's.
class GameItemsDialog : public QDialog {
    Q_OBJECT

public:
    // `items` oldest first (as checked), of every kind; `shelf` the tab's; `logState` is the line about the game's log
    // ("" when it is being read) and `chooseFolder` sets the game folder (both from the main window).
    GameItemsDialog(std::vector<PriceCheckedItem>& items, GameItemsShelf shelf, std::function<QString()> logState,
                    std::function<void()> chooseFolder, QWidget* parent = nullptr);
    std::vector<int> picked() const;   // indexes into `items` of the ticked ones
    void pick(int index, bool on);     // as clicking its tile (the window check)
    int shown() const;                 // tiles shown
    void refresh();                    // the list again (a new price check came in)

private:
    void updateButtons();
    void hideCards();
    bool mine(int index) const;   // of this shelf's kind, readable

    std::vector<PriceCheckedItem>& items_;
    GameItemsShelf shelf_;
    std::function<QString()> logState_;
    std::vector<bool> picked_;
    std::vector<ItemTile*> tiles_;   // newest first
    std::vector<int> tileItem_;      // each tile's index into items_
    TileGrid* grid_;
    QLabel* empty_;
    QPushButton* folder_ = nullptr;
    QLabel* log_;
    QPushButton* add_;
    QPushButton* all_;
    QPushButton* clear_;
    ItemCardPopup* popup_;
};
