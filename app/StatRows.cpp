#include "StatRows.h"

#include "Theme.h"
#include "Wording.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {

// A row's box: the window's base with a touch of its text colour, as the Sheet tab's rows.
QColor rowFill() {
    const theme::Tokens& t = theme::current();
    const double k = 0.07;
    return QColor::fromRgbF(t.base.redF() + (t.text.redF() - t.base.redF()) * k, t.base.greenF() + (t.text.greenF() - t.base.greenF()) * k,
                            t.base.blueF() + (t.text.blueF() - t.base.blueF()) * k);
}

QLabel* richLabel(const QString& html, Qt::Alignment align) {
    auto* label = new QLabel(html);
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    label->setAlignment(align | Qt::AlignVCenter);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

// A grid whose rows after the header sit in boxes (painted behind the cells, so the columns line up across rows).
class GridBox : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent*) override {
        auto* grid = static_cast<QGridLayout*>(layout());
        if (!grid || grid->columnCount() == 0) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(rowFill());
        const int last = grid->columnCount() - 1;
        for (int r = 1; r < grid->rowCount(); ++r) {
            const QRect row = grid->cellRect(r, 0).united(grid->cellRect(r, last)).adjusted(-6, -3, 6, 3);
            p.drawRoundedRect(QRectF(row), theme::radiusSmall(), theme::radiusSmall());
        }
    }
};

}  // namespace

StatRows::StatRows(QWidget* parent) : QFrame(parent) {
    setObjectName("statRows");
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(4, 4, 4, 4);
    layout_->setSpacing(3);
    layout_->addStretch(1);   // the rows at the top; what is left over stays empty below them
    theme::onChange(this, [this] { restyle(); });
}

void StatRows::restyle() {
    const theme::Tokens& t = theme::current();
    setStyleSheet(QString("#statRows { background: %1; border: 1px solid %2; border-radius: %3px; }"
                          "#statRows QFrame#statRow { background: %4; border: none; border-radius: %5px; }"
                          "#statRows QLabel { background: transparent; color: %6; }")
                      .arg(t.base.name(), t.border.name())
                      .arg(theme::radius())
                      .arg(rowFill().name())
                      .arg(theme::radiusSmall())
                      .arg((dimmed_ ? t.muted : t.text).name()));
    update();
}

void StatRows::setDimmed(bool dimmed) {
    if (dimmed == dimmed_) return;
    dimmed_ = dimmed;
    restyle();
}

void StatRows::cut() {
    while (rows_.size() > next_) {
        QWidget* w = rows_.back().widget;
        rows_.pop_back();
        layout_->removeWidget(w);
        w->hide();   // gone at once; deleted when the event loop runs
        w->deleteLater();
    }
}

void StatRows::clear() {
    next_ = 0;
    cut();
}

void StatRows::begin() { next_ = 0; }
void StatRows::end() { cut(); }

bool StatRows::reuse(const QStringList& texts, const QString& kind) {
    if (next_ >= rows_.size() || rows_[next_].kind != kind || rows_[next_].texts.size() != texts.size()) return false;
    Row& row = rows_[next_++];
    for (qsizetype i = 0; i < texts.size(); ++i)
        if (row.texts[i] != texts[i]) row.labels[static_cast<std::size_t>(i)]->setText(texts[i]);
    row.texts = texts;
    return true;
}

void StatRows::put(QWidget* w, const QStringList& texts, const QString& kind) {
    cut();
    auto* own = qobject_cast<QLabel*>(w);   // a note is its own label
    std::vector<QLabel*> labels;
    if (own) labels.push_back(own);
    else
        for (QLabel* label : w->findChildren<QLabel*>(Qt::FindDirectChildrenOnly)) labels.push_back(label);   // as they were added
    w->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);   // never squeezed below its height: the list scrolls
    layout_->insertWidget(layout_->count() - 1, w);
    w->show();   // now, not at the layout's queued show: the scroll area sizes the list with every row in it
    rows_.push_back({w, kind, std::move(labels), texts});
    next_ = rows_.size();
}

void StatRows::addNote(const QString& html) {
    if (reuse({html}, "note")) return;
    QLabel* label = richLabel(html, Qt::AlignLeft);
    label->setContentsMargins(3, 2, 3, 2);
    label->setOpenExternalLinks(false);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    QObject::connect(label, &QLabel::linkActivated, this, [this](const QString& href) {
        if (onLink) onLink(href);
    });
    put(label, {html}, "note");
}

void StatRows::setHtml(const QString& html) {
    clear();
    addNote(html);
}

void StatRows::addRow(const QString& name, const QString& value) {
    const QStringList texts{wording::capital(name), "<b>" + value + "</b>"};
    if (reuse(texts, "row")) return;
    auto* row = new QFrame;
    row->setObjectName("statRow");
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(8, 6, 8, 6);
    h->setSpacing(10);
    h->addWidget(richLabel(texts[0], Qt::AlignLeft), 1);
    QLabel* figure = richLabel(texts[1], Qt::AlignRight);
    figure->setWordWrap(false);
    h->addWidget(figure);
    put(row, texts, "row");
}

void StatRows::addGrid(const QStringList& header, const std::vector<QStringList>& rows) {
    const QString muted = theme::current().muted.name();
    QStringList texts;
    QString kind = QString("grid %1").arg(header.size());   // and each row's cells: a grid is reused only in its own shape
    for (const QString& h : header) texts << QString("<span style='color:%1'>%2</span>").arg(muted, h);
    for (const QStringList& row : rows) {
        kind += QString(" %1").arg(row.size());
        for (qsizetype c = 0; c < row.size(); ++c) texts << (c == 1 ? "<b>" + row[c] + "</b>" : row[c]);
    }
    if (reuse(texts, kind)) return;
    auto* box = new GridBox;
    auto* grid = new QGridLayout(box);
    grid->setContentsMargins(8, 3, 8, 3);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(9);
    qsizetype next = 0;
    auto cell = [&](int r, int c) {
        QLabel* label = richLabel(texts[next++], c == 0 ? Qt::AlignLeft : Qt::AlignRight);
        label->setWordWrap(false);
        grid->addWidget(label, r, c);
    };
    for (int c = 0; c < header.size(); ++c) cell(0, c);
    for (std::size_t r = 0; r < rows.size(); ++r)
        for (int c = 0; c < rows[r].size(); ++c) cell(static_cast<int>(r) + 1, c);
    grid->setColumnStretch(0, 1);
    put(box, texts, kind);
}

QScrollArea* StatRows::scrolling(QWidget* rows) {
    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
    scroll->viewport()->setAutoFillBackground(false);
    rows->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::MinimumExpanding);
    scroll->setWidget(rows);
    return scroll;
}
