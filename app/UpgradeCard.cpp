#include "UpgradeCard.h"

#include "Theme.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace {

constexpr int kRowPicture = 36, kSmallPicture = 22;

class ElidedLabel : public QLabel {
public:
    explicit ElidedLabel(const QString& text) : QLabel(text) {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(palette().color(foregroundRole()));
        p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(text(), Qt::ElideRight, width()));
    }
    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        if (!property("noTip").toBool()) setToolTip(fontMetrics().horizontalAdvance(text()) > width() ? text() : QString());
    }
};

QLabel* coloured(QLabel* label, const QColor& colour) {
    label->setStyleSheet("color: " + colour.name());
    return label;
}

QLabel* rightText(const QString& text, const QColor& colour) {
    auto* l = coloured(new QLabel(text), colour);
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

}  // namespace

QLabel* elidedLabel(const QString& text) { return new ElidedLabel(text); }

UpgradeCard::UpgradeCard(const Content& content, QWidget* parent) : QFrame(parent) {
    const theme::Tokens& t = theme::current();
    setObjectName("upgradeCard");
    setStyleSheet(QString("QFrame#upgradeCard { background: %1; border: 1px solid %2; border-radius: %3px; }"
                          "QFrame#upgradeCard:hover, QFrame#upgradeCard:focus { border-color: %4; }")
                      .arg(t.panel.name(), t.border.name())
                      .arg(theme::radius())
                      .arg(t.borderStrong.name()));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(10, 8, 10, 8);
    v->setSpacing(6);
    v->addWidget(head(content));
    v->addWidget(summary_ = summary(content));
    v->addWidget(rows_ = rows(content));
    rows_->hide();
}

QWidget* UpgradeCard::head(const Content& content) {
    const theme::Tokens& t = theme::current();
    auto* box = new QWidget;
    auto* h = new QHBoxLayout(box);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(8);
    arrow_ = coloured(new QLabel("▸"), t.muted);
    arrow_->setFixedWidth(12);
    h->addWidget(arrow_);
    auto* gain = coloured(new QLabel(content.gain), content.stale ? t.muted : t.gain);
    QFont big = gain->font();
    big.setPointSizeF(big.pointSizeF() * 1.35);
    big.setBold(true);
    gain->setFont(big);
    h->addWidget(gain);
    h->addWidget(coloured(elidedLabel(content.dps), t.muted), 1);
    if (!content.cost.isEmpty()) {
        auto* cost = new QLabel(content.cost);
        cost->setObjectName("upgradeSetCost");
        cost->setToolTip(content.costTip);
        h->addWidget(cost);
    }
    auto* apply = new QPushButton(tr("Apply"));
    apply->setObjectName("applyUpgrade");
    apply->setEnabled(!content.stale);
    apply->setCursor(Qt::ArrowCursor);
    apply->setToolTip(content.stale ? tr("The build changed since: find upgrades again")
                                    : tr("Makes these changes in one Undo step; replaced items stay in the inventory"));
    connect(apply, &QPushButton::clicked, this, &UpgradeCard::applied);
    h->addWidget(apply);
    return box;
}

QLabel* UpgradeCard::picture(const Change& change, int size) const {
    auto* l = new QLabel;
    l->setFixedSize(size, size);
    l->setAlignment(Qt::AlignCenter);
    if (!change.picture.isNull()) {
        const qreal ratio = devicePixelRatioF();
        QPixmap scaled = change.picture.scaled(QSize(size, size) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(ratio);
        l->setPixmap(scaled);
        return l;
    }
    const theme::Tokens& t = theme::current();
    l->setText(change.under.left(1).toUpper());
    l->setStyleSheet(QString("background: %1; color: %2; border-radius: %3px;").arg(t.alternate.name(), t.muted.name()).arg(theme::radiusSmall()));
    return l;
}

QWidget* UpgradeCard::summary(const Content& content) {
    auto* box = new QWidget;
    auto* h = new QHBoxLayout(box);
    h->setContentsMargins(20, 0, 0, 0);
    h->setSpacing(4);
    QStringList titles;
    for (int k = 0; k < static_cast<int>(content.changes.size()); ++k) {
        const Change& c = content.changes[static_cast<std::size_t>(k)];
        h->addWidget(hoverArea(picture(c, kSmallPicture), k));
        titles << c.title;
    }
    h->addSpacing(4);
    h->addWidget(elidedLabel(titles.join("  ·  ")), 1);
    if (!content.losses.isEmpty()) {
        auto* loss = coloured(new QLabel(tr("Less defence")), theme::current().loss);
        loss->setToolTip(tr("You lose %1").arg(content.losses));
        h->addWidget(loss);
    }
    return box;
}

QWidget* UpgradeCard::rows(const Content& content) {
    const theme::Tokens& t = theme::current();
    auto* box = new QWidget;
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 2, 0, 0);
    v->setSpacing(10);
    for (int k = 0; k < static_cast<int>(content.changes.size()); ++k) v->addWidget(row(content.changes[static_cast<std::size_t>(k)], k));
    if (content.materials.isEmpty() && content.losses.isEmpty()) return box;
    auto* rule = new QFrame;
    rule->setFixedHeight(1);
    rule->setStyleSheet("background: " + t.border.name());
    v->addWidget(rule);
    auto* foot = new QGridLayout;
    foot->setHorizontalSpacing(12);
    foot->setVerticalSpacing(4);
    foot->setColumnStretch(1, 1);
    const auto add = [&](const QString& name, QLabel* value) {
        const int r = foot->rowCount();
        auto* l = coloured(new QLabel(name), t.muted);
        l->setAlignment(Qt::AlignTop);
        value->setWordWrap(true);
        foot->addWidget(l, r, 0);
        foot->addWidget(value, r, 1);
    };
    if (!content.materials.isEmpty()) {
        auto* l = new QLabel(content.materials);
        l->setToolTip(content.costTip);
        add(tr("Materials"), l);
    }
    if (!content.losses.isEmpty()) add(tr("You lose"), coloured(new QLabel(content.losses), t.loss));
    v->addLayout(foot);
    return box;
}

QWidget* UpgradeCard::hoverArea(QWidget* area, int index) {
    area->setProperty("upgradeChangeIndex", index);
    area->installEventFilter(this);
    return area;
}

bool UpgradeCard::eventFilter(QObject* watched, QEvent* event) {
    auto* area = qobject_cast<QWidget*>(watched);
    if (area && event->type() == QEvent::Enter) {
        const QRect at(area->mapToGlobal(QPoint(0, 0)), area->size());
        emit hovered(area->property("upgradeChangeIndex").toInt(), QRect(mapToGlobal(QPoint(0, 0)).x(), at.y(), width(), at.height()));
    } else if (area && (event->type() == QEvent::Leave || event->type() == QEvent::Hide)) {
        emit left();
    }
    return QFrame::eventFilter(watched, event);
}

QWidget* UpgradeCard::row(const Change& change, int index) {
    const theme::Tokens& t = theme::current();
    auto* box = new QWidget;
    auto* h = new QHBoxLayout(box);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);
    h->addWidget(hoverArea(picture(change, kRowPicture), index), 0, Qt::AlignTop);
    auto* text = new QVBoxLayout;
    text->setSpacing(1);
    auto* about = new QWidget;
    auto* what = new QVBoxLayout(about);
    what->setContentsMargins(0, 0, 0, 0);
    what->setSpacing(1);
    text->addWidget(hoverArea(about, index));
    auto* title = coloured(new QLabel(change.title), t.textStrong);
    title->setObjectName("upgradeChange");
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    what->addWidget(title);
    if (!change.detail.isEmpty()) {
        auto* detail = new QLabel(change.detail);
        detail->setTextFormat(Qt::PlainText);
        detail->setWordWrap(true);
        what->addWidget(detail);
    }
    QLabel* under = coloured(elidedLabel(change.under), t.muted);
    under->setProperty("noTip", true);   // the hover card says it
    what->addWidget(under);
    if (!change.craft.isEmpty()) {
        auto* craft = coloured(new QLabel(change.craft), t.muted);
        craft->setObjectName("upgradeTries");
        craft->setToolTip(tr("What one try takes, and how many it takes on average"));
        text->addWidget(craft);
    }
    h->addLayout(text, 1);
    auto* numbers = new QVBoxLayout;
    numbers->setSpacing(1);
    if (!change.gain.isEmpty()) {
        const QColor colour = change.forRules ? t.muted : change.needsRest ? t.gold : change.alone > 0.0 ? t.gain : t.loss;
        auto* l = rightText(change.forRules ? tr("For your rules") : change.needsRest ? tr("Needs the set") : change.gain, theme::readable(colour, t.panel));
        l->setToolTip(change.gainTip);
        numbers->addWidget(l);
    }
    if (!change.cost.isEmpty()) numbers->addWidget(rightText(change.cost, t.muted));
    numbers->addStretch();
    h->addLayout(numbers);
    return box;
}

void UpgradeCard::setOpen(bool open) {
    open_ = open;
    arrow_->setText(open ? "▾" : "▸");
    summary_->setVisible(!open);
    rows_->setVisible(open);
}

void UpgradeCard::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) emit toggled(!open_);
    else QFrame::mousePressEvent(event);
}

void UpgradeCard::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return) emit toggled(!open_);
    else QFrame::keyPressEvent(event);
}
