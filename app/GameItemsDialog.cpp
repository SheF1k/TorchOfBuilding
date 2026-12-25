#include "GameItemsDialog.h"

#include "CheckColour.h"
#include "Preferences.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

GameItemsDialog::GameItemsDialog(std::vector<PriceCheckedItem>& items, GameItemsShelf shelf, std::function<QString()> logState,
                                 std::function<void()> chooseFolder, QWidget* parent)
    : QDialog(parent), items_(items), shelf_(std::move(shelf)), logState_(std::move(logState)) {
    setWindowTitle(tr("Import from game"));
    resize(760, 560);
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("The %1 you price-checked in game while the app is open, newest first. In game, "
                             "open its Price Check, tick every row (on each tab) and press Search. Tick the ones to add to "
                             "the build. The list is kept until the app closes.").arg(shelf_.what));
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto* logRow = new QHBoxLayout;
    log_ = new QLabel;
    log_->setWordWrap(true);
    log_->setTextFormat(Qt::RichText);
    logRow->addWidget(log_, 1);
    auto* folder = folder_ = new QPushButton;   // only while something is missing (refresh); after that it is in Settings
    connect(folder, &QPushButton::clicked, this, [this, chooseFolder] {
        if (chooseFolder) chooseFolder();
        refresh();
    });
    logRow->addWidget(folder, 0, Qt::AlignTop);
    layout->addLayout(logRow);

    empty_ = new QLabel(tr("No %1 price-checked yet.").arg(shelf_.what));
    empty_->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty_);
    grid_ = new TileGrid;
    auto* scroll = new QScrollArea;
    scroll->setWidget(grid_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll, 1);
    popup_ = new ItemCardPopup(this);
    popup_->setDetails(true);
    popup_->hide();

    auto* buttons = new QHBoxLayout;
    all_ = new QPushButton(tr("Tick all"));
    clear_ = new QPushButton(tr("Clear list"));
    clear_->setToolTip(tr("Forget the price-checked %1 (the build keeps the ones already added)").arg(shelf_.what));
    add_ = new QPushButton(shelf_.addText);
    stylePrimaryButton(add_);
    auto* close = new QPushButton(tr("Close"));
    buttons->addWidget(all_);
    buttons->addWidget(clear_);
    buttons->addStretch(1);
    buttons->addWidget(add_);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(all_, &QPushButton::clicked, this, [this] {
        const bool every = picked().size() < static_cast<std::size_t>(std::count_if(tileItem_.begin(), tileItem_.end(), [this](int i) {
                               return mine(i);
                           }));
        for (int i : tileItem_) pick(i, every);
    });
    connect(clear_, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Clear list"), tr("Forget the price-checked %1 in the list?").arg(shelf_.what)) != QMessageBox::Yes)
            return;
        std::erase_if(items_, [this](const PriceCheckedItem& i) { return i.kind == shelf_.kind; });
        picked_.clear();
        refresh();
    });
    connect(add_, &QPushButton::clicked, this, &QDialog::accept);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    refresh();
}

void GameItemsDialog::hideCards() {
    popup_->hide();
    if (shelf_.hideCard) shelf_.hideCard();
}

bool GameItemsDialog::mine(int index) const {
    return index >= 0 && index < static_cast<int>(items_.size()) && items_[static_cast<std::size_t>(index)].kind == shelf_.kind &&
           !items_[static_cast<std::size_t>(index)].item.is_null();
}

void GameItemsDialog::refresh() {
    hideCards();
    const QString state = logState_ ? logState_() : QString();
    log_->setText(state);
    log_->setVisible(!state.isEmpty());
    folder_->setVisible(!state.isEmpty());
    const bool watching = prefs::watchGameLog();
    folder_->setText(watching ? tr("Game folder...") : tr("Turn on"));
    folder_->setToolTip(watching ? tr("Where Torchlight Infinite is installed (or its Saved\\Logs folder, with UE_game.log)")
                                 : tr("Read price checks from the game's log while the app is open"));
    picked_.resize(items_.size(), false);
    tiles_.clear();
    tileItem_.clear();
    for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i) {
        const PriceCheckedItem& entry = items_[static_cast<std::size_t>(i)];
        if (entry.kind != shelf_.kind) continue;
        auto* tile = new ItemTile;
        tile->setDraggable(false);
        if (entry.item.is_null()) {
            tile->setEmpty("?");
            tile->setDisabledText(entry.notes.join("\n"));
        } else {
            if (shelf_.fillTile) shelf_.fillTile(tile, i + 1, entry.item);
            tile->setPick(true, picked_[static_cast<std::size_t>(i)]);
            if (!entry.notes.isEmpty()) tile->setTint(checkcolour::colour());
        }
        tile->setCaption(entry.time + (entry.added ? tr("  added") : ""));
        tile->setToolTip(entry.item.is_null() ? tr("Can't read this price check: %1").arg(entry.notes.join("; ")) : QString());
        connect(tile, &ItemTile::clicked, this, [this, i] { pick(i, !picked_[static_cast<std::size_t>(i)]); });
        connect(tile, &ItemTile::hovered, this, [this, tile, i] {
            const PriceCheckedItem& e = items_[static_cast<std::size_t>(i)];
            if (e.item.is_null()) return;
            const QRect anchor(tile->mapToGlobal(QPoint(0, 0)), tile->size());
            if (shelf_.showCard) {
                shelf_.showCard(e.item, e.notes, anchor);
                return;
            }
            if (!shelf_.card) return;
            ItemCard card = shelf_.card(e.item);
            for (const QString& n : e.notes) card.notes << checkcolour::span(tr("Check: %1").arg(n.toHtmlEscaped()));
            popup_->showCard(card, anchor);
        });
        connect(tile, &ItemTile::left, this, [this] { hideCards(); });
        tiles_.push_back(tile);
        tileItem_.push_back(i);
    }
    grid_->setTiles(tiles_);
    empty_->setVisible(tiles_.empty());
    updateButtons();
}

void GameItemsDialog::pick(int index, bool on) {
    if (!mine(index)) return;
    if (shelf_.single && on)
        for (int other : tileItem_)
            if (other != index && picked_[static_cast<std::size_t>(other)]) pick(other, false);
    picked_[static_cast<std::size_t>(index)] = on;
    const auto at = std::find(tileItem_.begin(), tileItem_.end(), index);
    if (at != tileItem_.end()) tiles_[static_cast<std::size_t>(at - tileItem_.begin())]->setPick(true, on);
    updateButtons();
}

std::vector<int> GameItemsDialog::picked() const {
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(picked_.size()); ++i)
        if (picked_[static_cast<std::size_t>(i)] && mine(i)) out.push_back(i);
    return out;
}

int GameItemsDialog::shown() const { return static_cast<int>(tiles_.size()); }

void GameItemsDialog::updateButtons() {
    const std::size_t n = picked().size();
    add_->setEnabled(n > 0);
    add_->setText(n > 1 ? tr("Add %1 to inventory").arg(n) : shelf_.addText);
    all_->setEnabled(!tiles_.empty() && !shelf_.single);
    clear_->setEnabled(!tiles_.empty());
}
