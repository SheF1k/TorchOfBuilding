#include "PactGives.h"

#include "Keywords.h"
#include "PactEditor.h"
#include "Theme.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QResizeEvent>
#include <QLabel>
#include <QRegularExpression>
#include <QVBoxLayout>

#include <algorithm>

namespace {

// A line without its numbers: the lines PactEditor::summed adds up share it ("additional" ones are never summed).
QString keyOf(QString line) {
    static const QRegularExpression number(R"(\d+(?:\.\d+)?)");
    return line.contains("additional", Qt::CaseInsensitive) ? line : line.replace(number, "#");
}

// "+24% Attack Damage": the value and the stat's name. A sentence ("+2 to Max ... stacks", "+3% ... when ...") is neither.
bool splitStat(const QString& line, QString& value, QString& name) {
    static const QRegularExpression stat(R"(^([+-]?\d+(?:\.\d+)?%?) (\D{1,40})$)");
    static const QRegularExpression sentence(R"(^(to|of|for|chance)\b|\b(when|while|for|per|if|every|after|recently|dealt)\b|[,.])",
                                             QRegularExpression::CaseInsensitiveOption);
    const auto m = stat.match(line);
    if (!m.hasMatch() || sentence.match(m.captured(2)).hasMatch()) return false;
    value = m.captured(1);
    name = m.captured(2);
    name[0] = name[0].toUpper();
    return true;
}

// A game line as rich text: its keywords as links and its numbers bold.
QString lineHtml(const QString& line, const QColor& ink) {
    static const QRegularExpression piece(R"(<[^>]*>|&[^;\s]+;|[+-]?\d+(?:\.\d+)?%?)");
    const QString html = keywords::html(line, ink);
    QString out;
    qsizetype last = 0;
    for (auto it = piece.globalMatch(html); it.hasNext();) {
        const auto m = it.next();
        const QString text = m.captured(0);
        out += html.mid(last, m.capturedStart() - last);
        out += text.startsWith('<') || text.startsWith('&') ? text : "<b>" + text + "</b>";
        last = m.capturedEnd();
    }
    return out + html.mid(last);
}

keywords::Label* lineLabel(const QString& line, const QColor& ink) {
    auto* l = new keywords::Label;
    l->setTextFormat(Qt::RichText);
    l->setWordWrap(true);
    l->setText(lineHtml(line, ink));
    l->setStyleSheet("color: " + theme::css(ink));
    return l;
}

QLabel* headLabel(const QString& text) {
    auto* l = new QLabel(text);
    l->setStyleSheet("font-weight: bold; color: " + theme::css(theme::current().heading));
    return l;
}

QLabel* mutedLabel(const QString& text) {
    auto* l = new QLabel(text);
    l->setStyleSheet("color: " + theme::css(theme::current().muted));
    return l;
}

}  // namespace

std::vector<PactGives::Total> PactGives::totals(const Groups& groups) {
    QStringList all;
    for (const auto& [group, lines] : groups) all << lines;
    std::vector<Total> out;
    for (const QString& line : PactEditor::summed(all)) {
        Total t{line, {}, {}, {}};
        // A line shown once with its count ("...  (x2)") is looked for without it.
        static const QRegularExpression count(R"(  \(x\d+\)$)");
        const QString key = keyOf(QString(line).remove(count));
        const bool plain = splitStat(line, t.value, t.name);
        QStringList from;
        for (const auto& [group, lines] : groups) {
            QStringList mine;
            for (const QString& l : lines)
                if (keyOf(l) == key) mine << l;
            for (const QString& l : PactEditor::summed(mine)) {
                QString value, name;
                from << PactEditor::tr("%1: %2").arg(PactEditor::groupShown(group), plain && splitStat(l, value, name) ? value : PactEditor::shown({l}).first());
            }
        }
        t.from = from.join('\n');
        t.line = PactEditor::shown({line}).first();
        if (plain && t.line != line) {   // another language may put the number inside: then it stays a line
            const bool first = t.line.startsWith(t.value + " ");
            t.name = first ? t.line.mid(t.value.size() + 1) : QString();
            if (!first) t.value.clear();
        }
        out.push_back(std::move(t));
    }
    std::stable_partition(out.begin(), out.end(), [](const Total& t) { return !t.name.isEmpty(); });
    return out;
}

PactGives::PactGives(QWidget* parent) : QScrollArea(parent) {
    setObjectName("pactGives");
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    viewport()->setAutoFillBackground(false);
    theme::onChange(this, [this] {
        const theme::Tokens& t = theme::current();
        setStyleSheet(QString("QScrollArea#pactGives { background: %1; border: 1px solid %2; border-radius: %3px; }")
                          .arg(theme::css(t.panel), theme::css(t.border))
                          .arg(theme::radius()));
        rebuild();
    });
}

void PactGives::show(const QStringList& major, bool majorOff, const QString& title, const QString& note, const Groups& groups) {
    setVisible(!major.isEmpty() || std::any_of(groups.begin(), groups.end(), [](const auto& g) { return !g.second.isEmpty(); }));
    if (major == major_ && majorOff == majorOff_ && title == title_ && note == note_ && groups == groups_) return;
    major_ = major;
    majorOff_ = majorOff;
    title_ = title;
    note_ = note;
    groups_ = groups;
    rebuild();
}

void PactGives::resizeEvent(QResizeEvent* e) {
    QScrollArea::resizeEvent(e);
    if (twoColumns() != columns_) rebuild();
    else if (e->size().width() != e->oldSize().width()) fit();
}

void PactGives::fit() {
    if (!widget()) return;
    const int room = width() - 2 * frameWidth();
    QLayout* rows = widget()->layout();
    rows->activate();
    const int height = (rows->hasHeightForWidth() ? rows->totalHeightForWidth(room) : rows->totalSizeHint().height()) + 2 * frameWidth();
    setMinimumHeight(std::min(height, 90));
    setMaximumHeight(height);
    updateGeometry();
}

QSize PactGives::sizeHint() const { return {QScrollArea::sizeHint().width(), maximumHeight()}; }

void PactGives::rebuild() {
    columns_ = twoColumns();
    if (QWidget* old = takeWidget()) {
        old->setParent(this);
        old->hide();
        old->deleteLater();   // a label in it may be the one a click or hover is on
    }
    auto* body = new QWidget;
    auto* rows = new QVBoxLayout(body);
    rows->setContentsMargins(10, 8, 10, 8);
    rows->setSpacing(3);
    const theme::Tokens& t = theme::current();
    if (!major_.isEmpty()) {
        rows->addWidget(headLabel(majorOff_ ? PactEditor::tr("Major node (deactivated)") : PactEditor::groupShown("Major node")));
        for (const QString& l : major_) {
            auto* label = lineLabel(PactEditor::shown({l}).first(), majorOff_ ? t.muted : t.text);
            label->setProperty("part", "major");
            rows->addWidget(label);
        }
    }
    const std::vector<Total> all = totals(groups_);
    if (!all.empty()) {
        if (!major_.isEmpty()) rows->addSpacing(6);
        auto* head = new QHBoxLayout;
        head->addWidget(headLabel(title_));
        head->addStretch(1);
        if (!note_.isEmpty()) head->addWidget(mutedLabel(note_));
        rows->addLayout(head);
        // Plain stats: the value, then the name, two to a row where there is room; sentences below them, whole.
        auto* grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(3);
        const int columns = columns_ ? 2 : 1;
        for (int c = 0; c < columns; ++c) grid->setColumnStretch(2 * c + 1, 1);
        int cell = 0;
        for (const Total& total : all) {
            if (total.name.isEmpty()) continue;
            auto* value = new QLabel(total.value);
            value->setStyleSheet("font-weight: bold; color: " + theme::css(t.textStrong));
            value->setAlignment(Qt::AlignRight | Qt::AlignTop);
            auto* name = new keywords::Label(total.name);
            name->setWordWrap(true);
            name->setStyleSheet("color: " + theme::css(t.text));
            for (QLabel* l : {value, static_cast<QLabel*>(name)}) l->setToolTip(total.from);
            value->setProperty("part", "value");
            grid->addWidget(value, cell / columns, cell % columns * 2);
            grid->addWidget(name, cell / columns, cell % columns * 2 + 1);
            ++cell;
        }
        rows->addLayout(grid);
        for (const Total& total : all) {
            if (!total.name.isEmpty()) continue;
            auto* label = lineLabel(total.line, t.text);
            label->setToolTip(total.from);
            rows->addWidget(label);
        }
    }
    rows->addStretch(1);
    setWidget(body);
    body->setAutoFillBackground(false);   // setWidget turns it on
    body->show();
    fit();
}
