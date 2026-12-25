#include "NetherrealmPanel.h"
#include "Keywords.h"

#include "Theme.h"

#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kNameRole = Qt::UserRole;

}  // namespace

QColor panelLoss() { return theme::current().loss.lightnessF() < 0.52f ? QColor("#e46a6a") : theme::current().loss; }
QColor panelGain() { return theme::current().gain.lightnessF() < 0.52f ? QColor("#6cc56c") : theme::current().gain; }

AffixRow::AffixRow(const QString& text, int danger, QWidget* parent) : QWidget(parent), danger_(danger) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(22, 3, 0, 3);
    row->setSpacing(theme::kSpace);
    text_ = new keywords::Label(text);
    text_->setTextFormat(Qt::PlainText);
    text_->setWordWrap(true);
    text_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    text_->setTextInteractionFlags(Qt::NoTextInteraction);
    row->addWidget(text_, 1);
    effect_ = new QLabel;
    effect_->setTextFormat(Qt::RichText);
    effect_->setAlignment(Qt::AlignRight | Qt::AlignTop);
    row->addWidget(effect_, 0, Qt::AlignTop);
    auto* cross = new QToolButton;
    cross->setText(QString(QChar(0x00D7)));
    cross->setAutoRaise(true);
    cross->setToolTip("Take it off the map");
    cross->setFixedSize(20, 20);
    remove_ = cross;
    // Its room is kept, so the text does not wrap anew as the mouse passes.
    QSizePolicy keep = remove_->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    remove_->setSizePolicy(keep);
    remove_->hide();
    row->addWidget(remove_, 0, Qt::AlignTop);
    connect(remove_, &QAbstractButton::clicked, this, &AffixRow::removed);
    theme::onChange(this, [this] { setEffect(effect_->text(), faded_, toolTip()); });
}

QColor AffixRow::colour(const QColor& plain) const {
    return danger_ == 2 ? panelLoss() : danger_ == 1 ? QColor("#d3a546") : plain;   // the game's amber: the panel is always dark
}

void AffixRow::setEffect(const QString& effect, bool faded, const QString& tip) {
    faded_ = faded;
    effect_->setText(effect);
    setToolTip(tip);
    const theme::Tokens& t = theme::current();
    text_->setStyleSheet("color: " + theme::css(colour(t.cardText)) + "; background: transparent;");
    effect_->setStyleSheet("color: " + theme::css(t.cardMuted) + "; background: transparent;");
    remove_->setStyleSheet("QToolButton { color: " + theme::css(t.cardMuted) + "; background: transparent; border: none; }"
                           "QToolButton:hover { color: " + theme::css(t.cardText) + "; }");
    update();
}

void AffixRow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double half = 4.5, x = 9.0, y = 3 + text_->fontMetrics().height() / 2.0;
    QPainterPath diamond;
    diamond.moveTo(x, y - half);
    diamond.lineTo(x + half, y);
    diamond.lineTo(x, y + half);
    diamond.lineTo(x - half, y);
    diamond.closeSubpath();
    p.fillPath(diamond, colour(theme::current().cardMuted));
}

void AffixRow::enterEvent(QEnterEvent*) { remove_->show(); }
void AffixRow::leaveEvent(QEvent*) { remove_->hide(); }

SlotTile::SlotTile(const QString& kind, QWidget* parent) : QAbstractButton(parent), kind_(kind) {
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setEmpty();
    theme::onChange(this, [this] { update(); });
}

void SlotTile::setItem(const QString& name, const QPixmap& picture, const QString& effect, const QString& tip) {
    name_ = name;
    picture_ = picture;
    effect_ = effect;
    setText(name);
    setAccessibleName(kind_ + " slot: " + name);
    setToolTip(tip + "\n\nClick to change it, right-click to empty the slot");
    update();
}

void SlotTile::setEmpty() {
    name_.clear();
    effect_.clear();
    picture_ = {};
    setText({});
    setAccessibleName("Empty " + kind_ + " slot");
    setToolTip("Add a " + kind_);
    update();
}

void SlotTile::setLocked(const QString& why) {
    setEmpty();
    locked_ = !why.isEmpty();
    setEnabled(!locked_);
    setCursor(locked_ ? Qt::ArrowCursor : Qt::PointingHandCursor);
    if (!locked_) return;
    setAccessibleName(kind_ + " slot, locked");
    setToolTip(why);
}

void SlotTile::contextMenuEvent(QContextMenuEvent*) {
    if (!name_.isEmpty()) emit emptied();
}

void SlotTile::paintEvent(QPaintEvent*) {
    const theme::Tokens& t = theme::current();
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool hot = !locked_ && (underMouse() || hasFocus());
    QColor border = name_.isEmpty() ? t.cardBorder : t.highlight;
    if (hot) border = t.cardText;
    p.setPen(QPen(border, theme::kBorder));
    p.setBrush(t.cardTop);
    p.drawRoundedRect(box, theme::radiusSmall(), theme::radiusSmall());
    if (locked_) {
        QColor c = t.cardMuted;
        c.setAlphaF(0.6f);
        const QPointF at = box.center();
        p.setPen(QPen(c, 2));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(at.x() - 5, at.y() - 11, 10, 14), 0, 180 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(at.x() - 8, at.y() - 3, 16, 12), 2, 2);
        return;
    }
    if (name_.isEmpty()) {
        p.setPen(QPen(hot ? t.cardText : t.cardMuted, 2));
        const QPointF c = box.center();
        p.drawLine(c - QPointF(7, 0), c + QPointF(7, 0));
        p.drawLine(c - QPointF(0, 7), c + QPointF(0, 7));
        return;
    }
    const QRectF picture(box.center().x() - 20, box.top() + 2, 40, 40);
    if (!picture_.isNull()) {
        p.drawPixmap(picture, picture_, QRectF(picture_.rect()));
    } else {   // no picture on this PC: its first letters
        p.setPen(t.cardText);
        p.drawText(picture, Qt::AlignCenter, name_.left(2));
    }
    if (effect_.isEmpty()) return;
    QFont small = font();
    small.setPointSizeF(std::max(7.0, small.pointSizeF() * 0.85));
    p.setFont(small);
    p.setPen(t.cardText);
    p.drawText(box.adjusted(1, 0, -1, -1), Qt::AlignHCenter | Qt::AlignBottom, effect_);
}

PickPopup::PickPopup(const QString& hint, const std::vector<Entry>& entries, bool typed, std::function<void(const QString&)> picked,
                     QWidget* parent)
    : QFrame(parent, Qt::Popup), typed_(typed), picked_(std::move(picked)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setFrameShape(QFrame::StyledPanel);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    search_ = new QLineEdit;
    search_->setPlaceholderText(hint);
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    layout->addWidget(search_);
    list_ = new QListWidget;
    list_->setWordWrap(true);
    list_->setIconSize({28, 28});
    list_->setSpacing(3);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (const Entry& e : entries) {
        const QString& detail = e.blocked.isEmpty() ? e.detail : e.blocked;
        auto* item = new QListWidgetItem(e.icon, detail.isEmpty() ? e.name : e.name + "\n" + detail);
        if (!e.blocked.isEmpty()) {
            item->setFlags(Qt::NoItemFlags);
            item->setForeground(theme::current().muted);
        }
        item->setData(kNameRole, e.name);
        list_->addItem(item);
    }
    filter({});
    layout->addWidget(list_);
    connect(search_, &QLineEdit::textChanged, this, &PickPopup::filter);
    connect(search_, &QLineEdit::returnPressed, this, &PickPopup::take);
    connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!(item->flags() & Qt::ItemIsEnabled)) return;
        list_->setCurrentItem(item);
        take();
    });
}

void PickPopup::openAt(QWidget* anchor) {
    resize(340, 380);
    // Below its button, kept on the screen.
    QPoint at = anchor->mapToGlobal(QPoint(0, anchor->height() + 2));
    if (const QScreen* screen = anchor->screen()) {
        const QRect room = screen->availableGeometry();
        at.setX(std::clamp(at.x(), room.left(), std::max(room.left(), room.right() - width())));
        at.setY(std::clamp(at.y(), room.top(), std::max(room.top(), room.bottom() - height())));
    }
    move(at);
    show();
    search_->setFocus();
}

void PickPopup::filter(const QString& text) {
    const QStringList words = text.split(' ', Qt::SkipEmptyParts);   // each word, in any order
    int first = -1;
    for (int i = 0; i < list_->count(); ++i) {
        const QString entry = list_->item(i)->text();
        const bool fits = std::ranges::all_of(words, [&](const QString& w) { return entry.contains(w, Qt::CaseInsensitive); });
        list_->item(i)->setHidden(!fits);
        if (fits && first < 0 && (list_->item(i)->flags() & Qt::ItemIsEnabled)) first = i;
    }
    list_->setCurrentRow(first);
}

void PickPopup::take() {
    const QListWidgetItem* item = list_->currentItem();
    const QString name = item && !item->isHidden() ? item->data(kNameRole).toString() : typed_ ? search_->text().trimmed() : QString();
    if (name.isEmpty()) return;
    const auto picked = picked_;
    close();
    picked(name);
}

// Up and Down move in the list while the search box has the keys.
bool PickPopup::eventFilter(QObject* watched, QEvent* event) {
    if (watched == search_ && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Down || key == Qt::Key_Up) {
            const int step = key == Qt::Key_Down ? 1 : -1;
            for (int i = list_->currentRow() + step; i >= 0 && i < list_->count(); i += step)
                if (!list_->item(i)->isHidden() && (list_->item(i)->flags() & Qt::ItemIsEnabled)) {
                    list_->setCurrentRow(i);
                    break;
                }
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}
