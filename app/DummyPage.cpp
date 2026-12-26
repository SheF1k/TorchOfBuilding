#include "DummyPage.h"

#include "tob/Constants.h"

#include "DefenceGlance.h"
#include "EngineWords.h"
#include "Theme.h"

#include <QCheckBox>
#include <QApplication>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace tob;

namespace {

// 7.941e12 -> "7.941T".
QString shortNumber(double v) {
    static const char* kSuffix[] = {"", "K", "M", "B", "T", "Qa", "Qi"};
    int i = 0;
    double a = std::abs(v);
    while (a >= 1000.0 && i < 6) {
        a /= 1000.0;
        v /= 1000.0;
        ++i;
    }
    return QString::number(v, 'f', i == 0 ? 1 : 3) + kSuffix[i];
}

QColor withAlpha(QColor c, int alpha) {
    c.setAlpha(alpha);
    return c;
}

QColor mix(const QColor& a, const QColor& b, double t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

// The chart's and timelines' card: the theme's panel gradient with its border and corners.
void paintCard(QPainter& p, const QRectF& card) {
    const theme::Tokens& t = theme::current();
    QLinearGradient back(card.topLeft(), card.bottomLeft());
    back.setColorAt(0.0, t.panelTop);
    back.setColorAt(1.0, t.base);
    p.setPen(QPen(t.border, 1.0));
    p.setBrush(back);
    p.drawRoundedRect(card, theme::radius(), theme::radius());
}

// The meter panel's style: the theme's panel with a gold glow under its title, and Recount as a wide button in the
// text colour (silver on the dark themes, as the game's).
QString meterStyle() {
    const theme::Tokens& t = theme::current();
    return QString(
               "#dummyMeterPanel { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:1 %2);"
               " border: 1px solid %3; border-radius: %4px; }"
               "#dummyMeterPanel QLabel { color: %5; background: transparent; }"
               "#dummyMeterTitle { font-size: 15px; padding: 2px 0 4px 0; }"
               "#dummyMeterGlow { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %6, stop:0.5 %7, stop:1 %6); }"
               "#dummyMeterPanel QFrame[meterRow=\"true\"] { border: none; border-bottom: 1px solid %8; background: %9; }"
               "#dummyMeterPanel QFrame[meterRow=\"true\"] QLabel { font-size: 14px; }")
               .arg(theme::css(t.panelTop, 245), theme::css(t.panel, 245), theme::css(t.border))
               .arg(theme::radius())
               .arg(theme::css(t.textStrong), theme::css(t.gold, 0), theme::css(t.gold), theme::css(t.text, 30),
                    theme::css(t.text, 6)) +
           QString(
               "#dummyRecount { color: %1; font-size: 14px; font-weight: bold; padding: 7px; border-radius: %2px;"
               " border: 1px solid %3; background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %4, stop:0.5 %5, stop:1 %6); }"
               "#dummyRecount:hover { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %4, stop:1 %5); }"
               "#dummyRecount:pressed { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %6, stop:1 %5); }"
               "#dummyRecount:disabled { color: %7; }")
               .arg(theme::css(t.window))
               .arg(theme::radiusSmall())
               .arg(theme::css(t.borderStrong), theme::css(t.textStrong), theme::css(t.text),
                    theme::css(mix(t.text, t.muted, 0.5)), theme::css(t.muted));
}

// The spread table: the theme's base with a panel header, in a rounded box.
QString tableStyle() {
    const theme::Tokens& t = theme::current();
    return QString("#dummyTable { background: %1; color: %2; gridline-color: %3; border: 1px solid %4; border-radius: %5px; }"
                   "#dummyTable QHeaderView::section { background: %6; color: %7; border: none;"
                   " border-bottom: 1px solid %3; padding: 4px; }"
                   "#dummyTable QTableCornerButton::section { background: %6; border: none; }")
        .arg(theme::css(t.base), theme::css(t.textStrong), theme::css(t.text, 28), theme::css(t.border))
        .arg(theme::radius())
        .arg(theme::css(t.panelTop), theme::css(t.text));
}

QSpinBox* spin(int lo, int hi, int value, const QString& name, const QString& tip) {
    auto* box = new QSpinBox;
    box->setRange(lo, hi);
    box->setValue(value);
    box->setObjectName(name);
    box->setToolTip(tip);
    return box;
}

} // namespace

// The run's "Average DPS in 5s" over time so far, on a card of its own in the meter panel's colours: a gold line with a
// soft fill under it over a faint grid, and the app's DPS ("App Prediction") as a dashed line.
class DummyChart : public QWidget {
public:
    DummyChart() { setMinimumHeight(200); }
    // `capped`: the dummy's damage cap is on; once the figures near its 15T a second the scale tops at 16T, below that
    // it fits them as without the cap (owner, 2026-11-09).
    void setSeries(std::vector<double> points, double seconds, double average, bool capped) {
        points_ = std::move(points);
        seconds_ = seconds;
        average_ = average;
        capped_ = capped;
        update();
    }
    int points() const { return static_cast<int>(points_.size()); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        paintCard(p, card);
        const theme::Tokens& tokens = theme::current();
        const QColor label = tokens.text, grid = withAlpha(tokens.text, 22), gold = tokens.gold;
        QFont small = font();
        small.setPointSizeF(small.pointSizeF() * 0.9);
        p.setFont(small);
        const QFontMetrics fm(small);
        p.setPen(label);
        p.drawText(card.adjusted(12, 8, -12, 0), Qt::AlignLeft | Qt::AlignTop, DummyPage::tr("Average DPS in 5s"));
        const QRectF area = card.adjusted(62, 14 + fm.height(), -16, -10 - fm.height());
        if (area.width() <= 0 || area.height() <= 0) return;
        const double most = points_.empty() ? 0.0 : *std::ranges::max_element(points_);
        constexpr double kCappedTop = 16e12;
        const double fitted = std::max(average_, most) * 1.1;
        const bool fixedTop = capped_ && fitted > constants::kDamageCapPerSecond;
        const double top = fixedTop ? kCappedTop : fitted;
        if (points_.empty() || seconds_ <= 0.0 || top <= 0.0) {
            p.setPen(label);
            p.drawText(area, Qt::AlignCenter, DummyPage::tr("Press Recount to start a run"));
            return;
        }
        auto y = [&](double v) { return area.bottom() - v / top * area.height(); };
        auto x = [&](std::size_t i) { return area.left() + (i + 1.0) / kDummyFramesPerSecond / seconds_ * area.width(); };
        for (int g = 0; g <= 4; ++g) {   // the grid: DPS up, time across
            const double v = (fixedTop ? top : top / 1.1) * g / 4.0;
            p.setPen(QPen(grid, 1.0));
            p.drawLine(QPointF(area.left(), y(v)), QPointF(area.right(), y(v)));
            p.setPen(label);
            const QString text = shortNumber(v);
            p.drawText(QPointF(area.left() - 8 - fm.horizontalAdvance(text), y(v) + fm.ascent() / 2.0 - 1.0), text);
            const double at = area.left() + area.width() * g / 4.0;
            p.setPen(QPen(grid, 1.0));
            p.drawLine(QPointF(at, area.top()), QPointF(at, area.bottom()));
            p.setPen(label);
            const QString when = DummyPage::tr("%1 s").arg(seconds_ * g / 4.0, 0, 'f', seconds_ < 10.0 ? 1 : 0);
            const double left = std::clamp(at - fm.horizontalAdvance(when) / 2.0, area.left() - 20.0, area.right() - fm.horizontalAdvance(when));
            p.drawText(QPointF(left, area.bottom() + fm.height() + 2), when);
        }
        // At most one point a pixel column.
        const std::size_t step = std::max<std::size_t>(1, points_.size() / static_cast<std::size_t>(std::max(1.0, area.width())));
        QPainterPath line;
        line.moveTo(x(0), y(points_[0]));
        for (std::size_t i = step; i < points_.size(); i += step) line.lineTo(x(i), y(points_[i]));
        line.lineTo(x(points_.size() - 1), y(points_.back()));
        QPainterPath fill = line;
        fill.lineTo(x(points_.size() - 1), area.bottom());
        fill.lineTo(x(0), area.bottom());
        fill.closeSubpath();
        QLinearGradient under(area.topLeft(), area.bottomLeft());
        under.setColorAt(0.0, withAlpha(gold, 110));
        under.setColorAt(1.0, withAlpha(gold, 8));
        p.setPen(Qt::NoPen);
        p.setBrush(under);
        p.drawPath(fill);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(gold, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(line);
        p.setBrush(gold);   // where the run is now
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(x(points_.size() - 1), y(points_.back())), 3.0, 3.0);
        if (fixedTop) {   // the cap: 3T in every 6 frames, 15T a second
            const double cap = constants::kDamageCapPerSecond;
            const QColor red = tokens.error;
            p.setPen(QPen(red, 1.0, Qt::DotLine));
            p.drawLine(QPointF(area.left(), y(cap)), QPointF(area.right(), y(cap)));
            p.setPen(red);
            p.drawText(QPointF(area.left() + 4, y(cap) - 4), DummyPage::tr("Cap %1").arg(shortNumber(cap)));
        }
        // The app's DPS; over the scale (a capped build past 16T), at its top with an arrow.
        const QColor avg = tokens.link;
        const bool over = average_ > top;
        const double at = over ? area.top() : y(average_);
        p.setPen(QPen(avg, 1.2, Qt::DashLine));
        if (!over) p.drawLine(QPointF(area.left(), at), QPointF(area.right(), at));
        p.setPen(avg);
        const QString tag = DummyPage::tr("App Prediction %1").arg(shortNumber(average_)) + (over ? QString(QChar(0x2191)) : QString());
        p.drawText(QPointF(area.right() - fm.horizontalAdvance(tag) - 4, over ? at + fm.ascent() + 2 : at - 4), tag);
    }

private:
    std::vector<double> points_;
    double seconds_ = 0.0, average_ = 0.0;
    bool capped_ = false;
};

// A timeline (owner, 2026-11-09/10): the Buff Timeline (Rehan's cycle and your buffs) or the Debuff Timeline (debuffs on
// the dummy). A row for each, filled where it is up (a stack count or rating as the bar's height) as the run plays, with
// markers every 5 s, its value at the playhead ("Value") and its uptime so far ("Uptime") on the right.
class DummyTimeline : public QWidget {
public:
    DummyTimeline(QString title, QString empty) : title_(std::move(title)), empty_(std::move(empty)) { setTracks({}, 0.0, 0.0); }
    void setTracks(std::vector<DummyTrack> tracks, double seconds, double shown) {
        tracks_ = std::move(tracks);
        seconds_ = seconds;
        shown_ = shown;
        setMinimumHeight(kTop + std::max<int>(1, static_cast<int>(tracks_.size())) * kRow + 8);
        update();
    }
    int rows() const { return static_cast<int>(tracks_.size()); }

protected:
    static constexpr int kTitle = 22, kRuler = 16, kTop = kTitle + kRuler, kRow = 20, kLabel = 150, kValue = 64, kUptime = 56;
    static constexpr double kMarkEvery = 5.0;
    // The row's value at the playhead: "Up" or "Down", or its stacks / rating.
    QString valueAt(const DummyTrack& t) const {
        if (shown_ <= 0.0 || t.steps.empty()) return QString(QChar(0x2013));
        double v = t.steps.front().second;
        for (const auto& [at, value] : t.steps)
            if (at <= shown_) v = value;
        if (t.max <= 0.0) return v > 0.5 ? DummyPage::tr("Up") : DummyPage::tr("Down");
        return QString::number(v, 'f', std::abs(v - std::round(v)) < 1e-9 ? 0 : 1);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        paintCard(p, card);
        const theme::Tokens& tokens = theme::current();
        const QColor label = tokens.text, faint = withAlpha(tokens.text, 26);
        QFont small = font();
        small.setPointSizeF(small.pointSizeF() * 0.9);
        QFont bold = small;
        bold.setBold(true);
        const QFontMetrics fm(small);
        const double left = card.left() + kLabel, valueLeft = card.right() - kUptime - kValue, right = valueLeft - 6;
        // The title and the two columns' labels.
        p.setPen(label);
        p.setFont(bold);
        p.drawText(QRectF(card.left() + 12, card.top() + 4, kLabel + 200, kTitle), Qt::AlignLeft | Qt::AlignVCenter, title_);
        p.drawText(QRectF(valueLeft, card.top() + 4, kValue - 4, kTitle), Qt::AlignRight | Qt::AlignVCenter, DummyPage::tr("Value"));
        p.drawText(QRectF(valueLeft + kValue, card.top() + 4, kUptime - 10, kTitle), Qt::AlignRight | Qt::AlignVCenter, DummyPage::tr("Uptime"));
        p.setFont(small);
        if (tracks_.empty()) {
            p.drawText(card.adjusted(12, kTop - 6, -12, -4), Qt::AlignLeft | Qt::AlignVCenter, empty_);
            return;
        }
        if (right <= left || seconds_ <= 0.0) return;
        auto x = [&](double t) { return left + std::clamp(t / seconds_, 0.0, 1.0) * (right - left); };
        const double rowsTop = card.top() + kTop, rowsBottom = rowsTop + static_cast<double>(tracks_.size()) * kRow;
        // Markers every 5 s; a label where there is room for one.
        double lastLabel = -1e9;
        for (double t = kMarkEvery; t < seconds_ + 1e-9; t += kMarkEvery) {
            p.setPen(QPen(faint, 1.0));
            p.drawLine(QPointF(x(t), rowsTop), QPointF(x(t), rowsBottom));
            const QString text = DummyPage::tr("%1 s").arg(t, 0, 'f', 0);
            const double w = fm.horizontalAdvance(text);
            if (x(t) - w / 2.0 - lastLabel < 6.0 || x(t) + w / 2.0 > right + 4.0) continue;
            p.setPen(label);
            p.drawText(QPointF(x(t) - w / 2.0, rowsTop - 4), text);
            lastLabel = x(t) + w / 2.0;
        }
        for (std::size_t i = 0; i < tracks_.size(); ++i) {
            const DummyTrack& t = tracks_[i];
            const double top = rowsTop + static_cast<double>(i) * kRow;
            const QRectF lane(left, top + 3, right - left, kRow - 6);
            p.setPen(Qt::NoPen);
            p.setBrush(withAlpha(tokens.text, 10));
            p.drawRoundedRect(lane, std::min(3, theme::radiusSmall()), std::min(3, theme::radiusSmall()));
            const QColor colour = t.group == "Berserk" ? QColor(232, 96, 72) : t.group == "Enemy debuffs" ? QColor(170, 120, 235)
                                                                                                            : QColor(255, 206, 84);
            for (std::size_t k = 0; k < t.steps.size(); ++k) {
                const double from = t.steps[k].first, to = k + 1 < t.steps.size() ? t.steps[k + 1].first : seconds_;
                const double end = std::min(to, shown_), share = t.max > 0.0 ? t.steps[k].second / t.max : t.steps[k].second;
                if (end <= from || share <= 0.0) continue;
                const double h = lane.height() * std::clamp(share, 0.0, 1.0);
                p.setBrush(colour);
                p.drawRect(QRectF(x(from), lane.bottom() - h, x(end) - x(from), h));
            }
            p.setPen(label);
            const QString name = fm.elidedText(enginewords::shown(QString::fromStdString(t.name)), Qt::ElideRight, kLabel - 16);
            p.drawText(QRectF(card.left() + 10, top, kLabel - 12, kRow), Qt::AlignLeft | Qt::AlignVCenter, name);
            p.drawText(QRectF(valueLeft, top, kValue - 4, kRow), Qt::AlignRight | Qt::AlignVCenter, valueAt(t));
            const double seen = std::min(shown_, seconds_);
            const QString up = seen > 0.0 ? QString::number(t.uptime(seen) * 100.0, 'f', 0) + "%" : QString(QChar(0x2013));
            p.drawText(QRectF(valueLeft + kValue, top, kUptime - 10, kRow), Qt::AlignRight | Qt::AlignVCenter, up);
        }
        if (shown_ > 0.0 && shown_ < seconds_) {   // where the run is now
            p.setPen(QPen(withAlpha(tokens.textStrong, 140), 1.0));
            p.drawLine(QPointF(x(shown_), rowsTop), QPointF(x(shown_), rowsBottom));
        }
    }

private:
    QString title_, empty_;
    std::vector<DummyTrack> tracks_;
    double seconds_ = 0.0, shown_ = 0.0;
};

DummyPage::DummyPage(bool advanced, QWidget* parent) : QWidget(parent) {
    // The page scrolls when the window is short (owner, 2026-11-10: on a 1080p screen the meter and the table were
    // squeezed); its parts keep their full height.
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setObjectName("dummyScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget;
    scroll->setWidget(content);
    outer->addWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    auto* inputs = new QFormLayout;
    // How the run starts (owner, 2026-11-09): as the app averages every buff, or from town with only the always-on ones.
    start_ = new QComboBox(this);   // parented: the tab keeps it hidden, out of its layout
    start_->setObjectName("dummyStart");
    start_->addItem(tr("Pre-buffed"));
    start_->addItem(tr("Cold Start"));
    start_->setToolTip(tr("Pre-buffed: every buff up from the first hit, as the app averages them.\n"
                       "Cold Start: from town; combat buffs (Fervor, Blessings, crit \"recently\" lines, ...) build up as you hit"));
    connect(start_, &QComboBox::currentIndexChanged, this, [this] {
        if (!running()) clearRun();
    });
    mode_ = new QComboBox;
    mode_->setObjectName("dummyMode");
    mode_->addItem(tr("Live"));
    mode_->addItem(tr("Instant"));
    mode_->setToolTip(tr("Live: the run plays out as on the game's dummy, until Stop recounting or the run length.\n"
                      "Instant: the whole run length at once"));
    seconds_ = spin(1, 3600, prefs::Dummy{}.seconds, "dummySeconds",
                    tr("The run's length from the first hit (Live: it stops by itself then, if not stopped before)"));
    seconds_->setSuffix(tr(" s"));
    speed_ = new QComboBox;
    speed_->setObjectName("dummySpeed");
    speed_->setToolTip(tr("How fast the run plays: 1x as in game"));
    for (int times : prefs::kDummySpeeds) speed_->addItem(QString("%1x").arg(times), times);
    connect(mode_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index != 0) stop();
        speed_->setEnabled(index == 0);
    });
    runs_ = spin(1, 5000, prefs::Dummy{}.runs, "dummyRuns", tr("Once stopped, how many runs of the same length this one is compared with"));
    if (advanced) inputs->addRow(tr("Start"), start_);
    else start_->hide();   // the tab runs Pre-buffed
    inputs->addRow(tr("Mode"), mode_);
    inputs->addRow(tr("Run length"), seconds_);
    inputs->addRow(tr("Speed"), speed_);
    inputs->addRow(tr("Runs to compare"), runs_);
    cap_ = new QCheckBox(tr("Dummy damage cap"));
    cap_->setObjectName("dummyCap");
    cap_->setToolTip(tr("The game's damage cap: 3T per player in every 6 frames (0.2 s), window by window on the run's own hits.\n"
                     "The App Prediction line stays the app's DPS."));
    connect(cap_, &QCheckBox::toggled, this, [this] {
        if (!running()) clearRun();   // the shown run was without it (or with it)
    });
    inputs->addRow("", cap_);
    layout->addLayout(inputs);
    summary_ = new QLabel;
    summary_->setWordWrap(true);
    summary_->setObjectName("dummySummary");
    layout->addWidget(summary_);
    layout->addWidget(meterPanel());
    // Your Life, Mana and Energy Shield as the run goes: Life moves with the Life swing (Seething Silhouette's
    // self-damage, Life costs, Regain); the rest stays full (the dummy does not hit back).
    defences_ = new DefenceGlance;
    defences_->setObjectName("dummyDefences");
    layout->addWidget(defences_);
    // Once stopped: how this run compares with many of the same length.
    table_ = new QTableWidget(6, 3);
    table_->setObjectName("dummyTable");
    table_->setHorizontalHeaderLabels({tr("Span average"), tr("Highest in 5s"), tr("Average in 5s")});
    table_->horizontalHeaderItem(0)->setToolTip(tr("Average DPS in a span of time"));
    table_->horizontalHeaderItem(1)->setToolTip(tr("Highest DPS in 5s: the best sliding 5 s window"));
    table_->horizontalHeaderItem(2)->setToolTip(tr("Average DPS in 5s: the last 5 s of the run"));
    table_->setVerticalHeaderLabels({tr("This run"), "5%", "25%", tr("Median"), "75%", "95%"});
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    table_->setFixedHeight(table_->horizontalHeader()->sizeHint().height() + 6 * table_->verticalHeader()->defaultSectionSize() + 4);
    table_->setToolTip(tr("Once a run stops: this run beside many runs of the same length"));
    theme::onChange(table_, [this] { table_->setStyleSheet(tableStyle()); });
    layout->addWidget(table_);   // always there: empty until a run stops (owner, 2026-11-09: not popping up at the end)
    table_->setVisible(!advanced);   // not in the Advanced Dummy (owner, 2026-11-10)
    chart_ = new DummyChart;
    layout->addWidget(chart_, 1);
    // The Buff Timeline and the Debuff Timeline (owner, 2026-11-10), in the Advanced Dummy only.
    timeline_ = new DummyTimeline(tr("Buff Timeline"), tr("No buffs to show: this build has no cycle or combat buffs the app tracks yet"));
    timeline_->setObjectName("dummyTimeline");
    layout->addWidget(timeline_);
    timeline_->setVisible(advanced);
    debuffs_ = new DummyTimeline(tr("Debuff Timeline"), tr("No debuffs on the dummy are tracked yet"));
    debuffs_->setObjectName("dummyDebuffTimeline");
    layout->addWidget(debuffs_);
    debuffs_->setVisible(advanced);
    if (!advanced) {
        auto* more = new QPushButton(tr("Advanced Dummy"));
        more->setObjectName("dummyAdvanced");
        more->setToolTip(tr("A window with how the run starts (Pre-buffed or Cold Start) and a timeline of the buffs and Rehan's cycle"));
        connect(more, &QPushButton::clicked, this, &DummyPage::advancedRequested);
        layout->addWidget(more);
    }
    timer_ = new QTimer(this);
    timer_->setInterval(50);
    connect(timer_, &QTimer::timeout, this, &DummyPage::tick);
    connect(runs_, &QSpinBox::valueChanged, this, [this] {
        if (!running() && shownFrames_ > 0) showSpread();
    });
    clearRun();
    takeDefaults({}, prefs::dummy());
}

void DummyPage::takeDefaults(const prefs::Dummy& before, const prefs::Dummy& now) {
    if (running()) return;
    if (now.seconds != before.seconds) seconds_->setValue(now.seconds);
    if (now.instant != before.instant) mode_->setCurrentIndex(now.instant ? 1 : 0);
    if (now.speed != before.speed) speed_->setCurrentIndex(speed_->findData(now.speed));
    if (now.runs != before.runs) runs_->setValue(now.runs);
    if (now.cap != before.cap) cap_->setChecked(now.cap);
}

// The game's damage meter panel (owner's screenshots, 2026-11-09): a dark blue glass panel, "Damage" over a gold glow,
// four rows split by faint lines (the name on the left, the figure on the right), and a wide silver button.
QWidget* DummyPage::meterPanel() {
    auto* panel = new QFrame;
    panel->setObjectName("dummyMeterPanel");
    panel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);   // its rows never squeezed
    theme::onChange(panel, [panel] { panel->setStyleSheet(meterStyle()); });
    auto* v = new QVBoxLayout(panel);
    v->setContentsMargins(10, 8, 10, 10);
    v->setSpacing(0);
    auto* title = new QLabel(tr("Damage"));
    title->setObjectName("dummyMeterTitle");
    title->setAlignment(Qt::AlignHCenter);
    v->addWidget(title);
    auto* glow = new QFrame;   // the gold glow under the picked tab
    glow->setObjectName("dummyMeterGlow");
    glow->setFixedHeight(2);
    v->addWidget(glow);
    v->addSpacing(6);
    auto row = [&](const QString& name, QLabel*& value, const char* object) {
        auto* line = new QFrame;
        line->setProperty("meterRow", true);
        auto* h = new QHBoxLayout(line);
        h->setContentsMargins(4, 9, 4, 9);
        auto* label = new QLabel(name);
        label->setWordWrap(true);   // the name wraps in a narrow panel; the figure keeps its width
        h->addWidget(label, 1);
        value = new QLabel;
        value->setObjectName(object);
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        h->addWidget(value);
        v->addWidget(line);
    };
    row(tr("Average DPS in a span of time"), span_, "dummySpan");
    row(tr("Duration"), duration_, "dummyDuration");
    row(tr("Highest DPS in 5s"), highest_, "dummyHighest");
    row(tr("Average DPS in 5s"), last_, "dummyLast");
    v->addSpacing(10);
    recount_ = new QPushButton(tr("Recount"));
    recount_->setObjectName("dummyRecount");
    recount_->setCursor(Qt::PointingHandCursor);
    connect(recount_, &QPushButton::clicked, this, [this] { running() ? stop() : recount(); });
    v->addWidget(recount_);
    return panel;
}

void DummyPage::setBuild(const GameData* gameData, nlohmann::json build) {
    data_ = gameData;
    build_ = std::move(build);
}

// The plan for the start picked: Pre-buffed from the results; Cold Start recalculates the build as its combat states
// build up (a few seconds for a big build), once per build and run length.
const DummyPlan& DummyPage::plan() {
    const bool cold = start_->currentIndex() == 1 && data_;
    const int key = cold ? 1 + seconds_->value() : 0;
    if (planFor_ == key) return plan_;
    if (cold) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        try {
            plan_ = coldStartPlan(*data_, build_, results_, seconds_->value());
        } catch (const std::exception&) {
            plan_ = preBuffedPlan(results_);
        }
        QApplication::restoreOverrideCursor();
    } else {
        plan_ = preBuffedPlan(results_);
    }
    // Chance-based buffs and debuffs are rolled in every run (owner, 2026-11-10): a few recalculations of the build.
    if (data_ && !results_.empty()) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        try {
            addChanceStates(plan_, *data_, build_);
        } catch (const std::exception&) {
            plan_.chances.clear();
        }
        QApplication::restoreOverrideCursor();
    }
    planFor_ = key;
    return plan_;
}

void DummyPage::setResults(std::vector<SkillDpsResult> results) {
    planFor_ = -1;
    plan_ = {};
    results_ = std::move(results);
    averageDps_ = 0.0;
    for (const SkillDpsResult& r : results_) averageDps_ += r.dps;
    defences_->setDefences(results_.empty() ? Defences{} : results_.front().defences);
    clearRun();
}

// Back to before "Recount": the rows at 0, nothing simulated.
void DummyPage::clearRun() {
    timer_->stop();
    run_ = {};
    report_ = {};
    shownFrames_ = 0;
    played_ = 0.0;
    recount_->setText(tr("Recount"));
    recount_->setEnabled(!results_.empty());
    seconds_->setEnabled(true);
    cap_->setEnabled(true);
    for (int row = 0; row < table_->rowCount(); ++row)
        for (int c = 0; c < table_->columnCount(); ++c) {
            auto* item = new QTableWidgetItem(QString(QChar(0x2013)));   // an en dash until a run stops
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            item->setForeground(theme::current().muted);
            table_->setItem(row, c, item);
        }
    summary_->setText(results_.empty() ? tr("No main skill.")
                                       : tr("App Prediction: <b>%1</b> DPS. Press Recount to start a run.").arg(shortNumber(averageDps_)));
    showMeter();
}

void DummyPage::recount() {
    if (beforeRun) beforeRun();
    clearRun();
    if (results_.empty()) return;
    DummySettings settings;
    settings.seconds = seconds_->value();
    settings.seed = QRandomGenerator::global()->generate64();   // fresh rolls every run (owner, 2026-11-09)
    settings.damageCap = cap_->isChecked();
    run_ = simulateDummyRun(plan(), settings, 0);
    if (mode_->currentIndex() == 1) {   // Instant: the whole run at once
        shownFrames_ = run_.frames.size();
        showMeter();
        showSpread();
        return;
    }
    recount_->setText(tr("Stop recounting"));
    seconds_->setEnabled(false);   // the run is simulated ahead to its length
    cap_->setEnabled(false);
    summary_->setText(tr("App Prediction: <b>%1</b> DPS. Recounting...").arg(shortNumber(averageDps_)));
    clock_.start();
    timer_->start();
    tick();
}

bool DummyPage::running() const { return timer_->isActive(); }

// The run plays on: the meter as it stands now (the first hit lands at once).
void DummyPage::tick() {
    played_ += static_cast<double>(clock_.restart()) / 1000.0 * speed_->currentData().toInt();
    const auto frames = static_cast<std::size_t>(played_ * kDummyFramesPerSecond) + 1;
    shownFrames_ = std::min(frames, run_.frames.size());
    showMeter();
    if (frames >= run_.frames.size()) stop();
}

void DummyPage::stop() {
    if (!running()) return;
    timer_->stop();
    recount_->setText(tr("Recount"));
    seconds_->setEnabled(true);
    cap_->setEnabled(true);
    showMeter();
    showSpread();
}

// The game's four rows, whole numbers with separators as its panel shows them, and the chart so far.
void DummyPage::showMeter() {
    const DummyMeter m = dummyMeterAt(run_, shownFrames_);
    const int whole = static_cast<int>(std::floor(m.seconds + 1e-9));
    const QLocale english(QLocale::English);
    auto number = [&english](double v) { return english.toString(static_cast<qlonglong>(std::llround(v))); };
    span_->setText(number(m.spanDps));
    duration_->setText(QString("%1:%2:%3")
                           .arg(whole / 3600, 2, 10, QChar('0'))
                           .arg(whole / 60 % 60, 2, 10, QChar('0'))
                           .arg(whole % 60, 2, 10, QChar('0')));
    highest_->setText(number(m.highest5s));
    last_->setText(number(m.last5s));
    const std::vector<double> sofar(run_.rolling5s.begin(), run_.rolling5s.begin() + static_cast<std::ptrdiff_t>(shownFrames_));
    chart_->setSeries(sofar, std::max(kDummyWindowSeconds, m.seconds), averageDps_, cap_->isChecked());
    std::vector<DummyTrack> buffs, debuffs;
    for (const DummyTrack& t : run_.tracks) (t.group == "Enemy debuffs" ? debuffs : buffs).push_back(t);
    const double length = static_cast<double>(run_.frames.size()) / kDummyFramesPerSecond;
    timeline_->setTracks(std::move(buffs), length, m.seconds);
    debuffs_->setTracks(std::move(debuffs), length, m.seconds);
    defences_->setCurrentLife(shownFrames_ > 0 && shownFrames_ <= run_.life.size() ? run_.life[shownFrames_ - 1] : -1.0);
    defences_->setCurrentMana(shownMana());
}

double DummyPage::shownMana() const {
    return shownFrames_ > 0 && shownFrames_ <= run_.mana.size() ? run_.mana[shownFrames_ - 1] : -1.0;
}

double DummyPage::shownLife() const {
    return shownFrames_ > 0 && shownFrames_ <= run_.life.size() ? run_.life[shownFrames_ - 1] : -1.0;
}

// Runs of the stopped run's length, and where this one falls among them.
void DummyPage::showSpread() {
    const DummyMeter m = dummyMeterAt(run_, shownFrames_);
    if (results_.empty() || shownFrames_ == 0) return;
    DummySettings settings;
    settings.seconds = static_cast<double>(shownFrames_) / kDummyFramesPerSecond;
    settings.runs = runs_->value();
    settings.damageCap = cap_->isChecked();
    settings.seed = QRandomGenerator::global()->generate64();
    report_ = simulateDummy(plan(), settings);
    summary_->setText(tr("App Prediction: <b>%1</b> DPS. Stopped at %2 s; %3 runs of that length read a span average of "
                              "%4 (median %5).")
                          .arg(shortNumber(averageDps_))
                          .arg(m.seconds, 0, 'f', 1)
                          .arg(settings.runs)
                          .arg(shortNumber(report_.span.mean), shortNumber(report_.span.p50)));
    const std::pair<double, const DummySpread*> figures[] = {
        {m.spanDps, &report_.span}, {m.highest5s, &report_.highest5s}, {m.last5s, &report_.last5s}};
    for (int c = 0; c < 3; ++c) {
        const DummySpread& s = *figures[c].second;
        const double cells[] = {figures[c].first, s.p5, s.p25, s.p50, s.p75, s.p95};
        for (int row = 0; row < 6; ++row) {
            auto* item = new QTableWidgetItem(shortNumber(cells[row]));
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            table_->setItem(row, c, item);
        }
    }
}

QStringList DummyPage::rows() const {
    QStringList out;
    if (report_.averageDps <= 0.0) return out;   // no run stopped yet
    for (int c = 0; c < table_->columnCount(); ++c) {
        QString line = table_->horizontalHeaderItem(c)->toolTip();
        for (int row = 0; row < table_->rowCount(); ++row) line += "|" + (table_->item(row, c) ? table_->item(row, c)->text() : QString());
        out << line;
    }
    return out;
}

QString DummyPage::meterText() const {
    return QString("Average DPS in a span of time: %1\nDuration: %2\nHighest DPS in 5s: %3\nAverage DPS in 5s: %4")
        .arg(span_->text(), duration_->text(), highest_->text(), last_->text());
}

int DummyPage::chartPoints() const { return chart_->points(); }

QStringList DummyPage::timelineNames() const {
    QStringList out;
    for (const DummyTrack& t : run_.tracks) out << enginewords::shown(QString::fromStdString(t.name));
    return out;
}

int DummyPage::timelineRows() const { return timeline_->rows() + debuffs_->rows(); }
