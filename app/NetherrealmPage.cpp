#include "NetherrealmPage.h"

#include "Theme.h"
#include "Wording.h"

#include "tob/Constants.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

using nlohmann::json;
using Kind = tob::MapLine::Kind;

namespace {

constexpr const char* kSetting = "netherrealm/map";
constexpr const char* kLearned = "netherrealm/modifiers";
constexpr const char* kFollow = "netherrealm/follow";
constexpr int kDefaultTimemark = 9;   // TM8

json readFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return json::object();
    json j = json::parse(file.readAll().toStdString(), nullptr, false);
    return j.is_object() ? j : json::object();
}

const json& listIn(const json& j, const char* key) {
    static const json none = json::array();
    const auto it = j.find(key);
    return it != j.end() && it->is_array() ? *it : none;
}

QString text(const json& j, const char* key) { return QString::fromStdString(j.value(key, std::string())); }

QString shortNumber(double v) {
    if (std::isinf(v)) return "No limit";
    static const char* kSuffix[] = {"", "K", "M", "B", "T", "Qa", "Qi"};
    int i = 0;
    while (std::abs(v) >= 1000.0 && i < 6) {
        v /= 1000.0;
        ++i;
    }
    return QString::number(v, 'f', i == 0 ? 0 : 2) + kSuffix[i];
}

QString signedPercent(double change) { return QString("%1%2%").arg(change > 0 ? "+" : "").arg(change * 100.0, 0, 'f', 1); }

QTableWidgetItem* cell(const QString& t, bool right = false) {
    auto* item = new QTableWidgetItem(t);
    if (right) item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

QTableWidget* makeTable(const QStringList& headers) {
    auto* t = new QTableWidget(0, static_cast<int>(headers.size()));
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    t->verticalHeader()->setVisible(false);
    t->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionMode(QAbstractItemView::NoSelection);
    t->setFocusPolicy(Qt::NoFocus);
    t->setWordWrap(true);
    return t;
}

QStringList rowsOf(const QTableWidget* t, int columns) {
    QStringList out;
    for (int r = 0; r < t->rowCount(); ++r) {
        QStringList cells;
        for (int c = 0; c < columns; ++c) cells << (t->item(r, c) ? t->item(r, c)->text() : QString());
        out << cells.join(" | ");
    }
    return out;
}

// What a change is worth: `better` +1 when more is better, -1 when less is.
void setChange(QTableWidgetItem* item, double change, int better) {
    if (std::abs(change) < 5e-4) item->setForeground(theme::current().muted);
    else item->setForeground(change * better > 0 ? theme::current().gain : theme::current().loss);
}

} // namespace

NetherrealmPage::NetherrealmPage(const tob::GameData& data, const QString& dataDir, QWidget* parent) : QWidget(parent), data_(data) {
    const QDir dir(QDir(dataDir).filePath("json"));
    maps_ = readFile(dir.filePath("netherrealm.json"));
    for (const json& m : listIn(readFile(dir.filePath("map_modifiers_owner.json")), "modifiers")) known_ << text(m, "text");
    for (const QString& t : QSettings().value(kLearned).toStringList())
        if (!known_.contains(t)) known_ << t;

    auto* layout = new QVBoxLayout(this);
    auto* top = new QHBoxLayout;
    follow_ = new QCheckBox("Follow my game");
    follow_->setObjectName("netherrealmFollow");
    follow_->setToolTip("Take the map from the game's log each time you enter one: its Timemark, level and modifiers.\n"
                        "Changing the map here by hand turns it off.");
    top->addWidget(follow_);
    status_ = new QLabel;
    status_->setObjectName("netherrealmStatus");
    status_->setWordWrap(true);
    top->addWidget(status_, 1);
    layout->addLayout(top);

    auto* where = new QHBoxLayout;
    timemark_ = new QComboBox;
    timemark_->setObjectName("netherrealmTimemark");
    where->addWidget(timemark_);
    map_ = new QComboBox;
    map_->setObjectName("netherrealmMap");
    map_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    map_->setMinimumContentsLength(16);
    where->addWidget(map_, 1);
    level_ = new QLabel;
    level_->setObjectName("netherrealmLevel");
    level_->setToolTip("The monsters' level: it sets how much your Armor and Evasion do.");
    where->addWidget(level_);
    layout->addLayout(where);

    auto* add = new QHBoxLayout;
    picker_ = new QComboBox;
    picker_->setObjectName("netherrealmPicker");
    picker_->setEditable(true);
    picker_->setInsertPolicy(QComboBox::NoInsert);
    picker_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    picker_->setMinimumContentsLength(20);
    picker_->lineEdit()->setPlaceholderText("Compass, Probe or map modifier (pick, search or type it)");
    picker_->completer()->setCompletionMode(QCompleter::PopupCompletion);
    picker_->completer()->setFilterMode(Qt::MatchContains);
    add->addWidget(picker_, 1);
    auto* addButton = new QPushButton("Add");
    addButton->setObjectName("netherrealmAdd");
    add->addWidget(addButton);
    auto* clear = new QPushButton("Clear");
    clear->setObjectName("netherrealmClear");
    clear->setToolTip("Take every modifier, Compass and Probe off the map.");
    add->addWidget(clear);
    layout->addLayout(add);

    modifiers_ = makeTable({"Map modifiers", "From", "Damage", "Toughness", ""});
    modifiers_->setObjectName("netherrealmModifiers");
    modifiers_->horizontalHeaderItem(2)->setToolTip("What this line alone does to your damage, before the damage cap.");
    modifiers_->horizontalHeaderItem(3)->setToolTip("What this line alone does to the hit or damage over time you survive: the damage type it hurts most.");
    layout->addWidget(modifiers_, 2);

    table_ = makeTable({"Your build", "In town", "On the map", "Change"});
    table_->setObjectName("netherrealmTable");
    layout->addWidget(table_, 3);
    note_ = new QLabel;
    note_->setWordWrap(true);
    layout->addWidget(note_);

    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    timer_->setInterval(120);
    connect(timer_, &QTimer::timeout, this, &NetherrealmPage::calculate);

    for (const json& t : listIn(maps_, "timemarks")) timemark_->addItem(QString::fromStdString(t.get<std::string>()));
    timemark_->setCurrentIndex(std::min(kDefaultTimemark, timemark_->count() - 1));
    map_->addItem("Any map");
    for (const json& plane : listIn(maps_, "planes"))
        for (const json& m : listIn(plane, "maps")) {
            map_->addItem(text(plane, "name") + ": " + text(m, "name"));
            map_->setItemData(map_->count() - 1, QString::fromStdString(m.value("levels", json::array()).dump()));
        }
    fillPicker();
    restore();
    follow_->setChecked(QSettings().value(kFollow, true).toBool());

    connect(follow_, &QCheckBox::toggled, this, [this](bool on) {
        QSettings().setValue(kFollow, on);
        if (on) takeGameMap();
        showStatus();
    });
    connect(timemark_, &QComboBox::currentIndexChanged, this, [this] { changed(true); });
    connect(map_, &QComboBox::currentIndexChanged, this, [this] { changed(true); });
    connect(addButton, &QPushButton::clicked, this, &NetherrealmPage::addPicked);
    connect(picker_->lineEdit(), &QLineEdit::returnPressed, this, &NetherrealmPage::addPicked);
    connect(clear, &QPushButton::clicked, this, [this] {
        lines_.clear();
        changed(true);
    });
    theme::onChange(this, [this] {
        showLines();
        showReport();
        showStatus();
    });
    showLines();
    showStatus();
}

// The Compasses and Probes that do something to the numbers, or to a fight, then the known map modifiers.
void NetherrealmPage::fillPicker() {
    const QString typed = picker_->currentText();
    picker_->clear();
    for (const QString& t : std::as_const(known_)) picker_->addItem(t);
    for (const json& item : listIn(maps_, "items")) {
        bool fights = false;
        QStringList lines;
        for (const json& l : listIn(item, "lines")) {
            lines << QString::fromStdString(l.get<std::string>());
            fights = fights || tob::readMapLine(l.get<std::string>()).kind != Kind::NoEffect;
        }
        if (!fights) continue;
        picker_->addItem(text(item, "name"), lines);
        picker_->setItemData(picker_->count() - 1, lines.join('\n'), Qt::ToolTipRole);
    }
    picker_->setCurrentIndex(-1);
    picker_->setEditText(typed);
}

void NetherrealmPage::addPicked() {
    const QString typed = picker_->currentText().trimmed();
    if (typed.isEmpty()) return;
    addLine(typed);
    picker_->setCurrentIndex(-1);
    picker_->clearEditText();
}

void NetherrealmPage::addLine(const QString& typed) {
    const int at = picker_->findText(typed, Qt::MatchFixedString);
    const QStringList item = at >= 0 ? picker_->itemData(at).toStringList() : QStringList();
    if (item.isEmpty()) lines_.push_back({typed, "Map"});
    // Only the item's lines about a fight: its drops change nothing here.
    for (const QString& l : item)
        if (tob::readMapLine(l.toStdString()).kind != Kind::NoEffect) lines_.push_back({l, picker_->itemText(at)});
    changed(true);
}

int NetherrealmPage::level() const {
    if (follow_->isChecked() && game_ && game_->level > 0) return game_->level;   // the game's own
    const int mark = std::max(0, timemark_->currentIndex());
    const json levels = json::parse(map_->currentData().toString().toStdString(), nullptr, false);
    if (levels.is_array() && mark < static_cast<int>(levels.size()) && levels[mark].get<int>() > 0) return levels[mark];
    // Any map, or one that is not there at this Timemark: the first map that is.
    for (const json& plane : listIn(maps_, "planes"))
        for (const json& m : listIn(plane, "maps"))
            if (const json& l = listIn(m, "levels"); mark < static_cast<int>(l.size()) && l[mark].get<int>() > 0) return l[mark];
    return 0;
}

void NetherrealmPage::changed(bool byHand) {
    if (filling_) return;
    if (byHand && follow_->isChecked()) follow_->setChecked(false);
    save();
    stale_ = true;
    report_ = {};
    showLines();
    showStatus();
    if (isVisible()) timer_->start();
}

void NetherrealmPage::setBuild(const json& build) {
    build_ = build;
    stale_ = true;
    if (isVisible()) timer_->start();
}

void NetherrealmPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    showStatus();
    if (stale_) timer_->start(0);
}

void NetherrealmPage::mapEntered(const gamelog::MapEntry& map, bool still) {
    const bool left = game_ && !still;
    game_ = map;
    still_ = still;
    for (const std::string& m : map.modifiers) learn(QString::fromStdString(m));
    if (follow_->isChecked() && (!left || lines_.empty())) takeGameMap();
    showStatus();
}

QString NetherrealmPage::itemWith(const QString& line) const {
    QString name, kind;
    for (const json& item : listIn(maps_, "items"))
        for (const json& l : listIn(item, "lines"))
            if (line == QString::fromStdString(l.get<std::string>())) {
                name = name.isEmpty() ? text(item, "name") : QString("several");
                kind = text(item, "kind");
            }
    return name == "several" ? kind : name;
}

// A map modifier the list lacks is kept for picking later. A Compass' or Probe's line is on its item already.
void NetherrealmPage::learn(const QString& line) {
    const Kind kind = tob::readMapLine(line.toStdString()).kind;
    if (kind == Kind::NoEffect || kind == Kind::Unreadable || known_.contains(line)) return;
    if (!itemWith(line).isEmpty()) return;
    known_ << line;
    QStringList learned = QSettings().value(kLearned).toStringList();
    learned << line;
    QSettings().setValue(kLearned, learned);
    fillPicker();
}

void NetherrealmPage::takeGameMap() {
    if (!game_) return;
    filling_ = true;
    if (game_->timemark >= 0 && game_->timemark < timemark_->count()) timemark_->setCurrentIndex(game_->timemark);
    map_->setCurrentIndex(0);   // the log names the plane, not the map
    lines_.clear();
    for (const std::string& m : game_->modifiers)
        if (tob::readMapLine(m).kind != Kind::NoEffect) {
            const QString line = QString::fromStdString(m), item = itemWith(line);
            lines_.push_back({line, item.isEmpty() ? QString("Map") : item});
        }
    filling_ = false;
    changed(false);
}

void NetherrealmPage::showStatus() {
    level_->setText(level() > 0 ? QString("Level %1").arg(level()) : QString());
    if (!follow_->isChecked()) return status_->setText("Map set by hand");
    if (const QString off = logState ? logState() : QString(); !off.isEmpty()) return status_->setText(off);
    if (!game_) return status_->setText("Waiting for you to enter a Netherrealm map");
    QString plane = "Netherrealm";
    for (const json& p : listIn(maps_, "planes"))
        if (p.value("game_id", 0) == game_->plane) plane = text(p, "name");
    status_->setText((still_ ? "On the map: " : "Your last map: ") + plane +
                     (game_->timemark >= 0 && game_->timemark < timemark_->count() ? ", " + timemark_->itemText(game_->timemark) : QString()));
}

void NetherrealmPage::showLines() {
    modifiers_->setRowCount(0);
    int unreadable = 0;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        const tob::MapLine line = tob::readMapLine(lines_[i].text.toStdString());
        if (line.kind == Kind::Unreadable) {   // one row for all of them, below
            ++unreadable;
            continue;
        }
        const int r = modifiers_->rowCount();
        modifiers_->insertRow(r);
        const QString note = QString::fromStdString(line.note);
        auto* name = cell(wording::capital(lines_[i].text) + (note.isEmpty() ? QString() : "\n" + note));
        modifiers_->setItem(r, 0, name);
        modifiers_->setItem(r, 1, cell(lines_[i].from));
        const bool counted = line.kind == Kind::Counted;
        const bool known = counted && i < report_.rows.size();
        const double damage = known ? report_.rows[i].damage : 0.0, tough = known ? report_.rows[i].toughness : 0.0;
        auto* d = cell(!counted ? "Not counted" : known ? signedPercent(damage) : QString(), true);
        auto* t = cell(!counted ? "Not counted" : known ? signedPercent(tough) : QString(), true);
        if (counted) {
            setChange(d, damage, 1);
            setChange(t, tough, 1);
        } else {
            for (QTableWidgetItem* item : {name, d, t}) item->setForeground(theme::current().muted);
        }
        modifiers_->setItem(r, 2, d);
        modifiers_->setItem(r, 3, t);
        auto* off = new QToolButton;
        off->setText(QString(QChar(0x2715)));
        off->setAutoRaise(true);
        off->setToolTip("Take it off the map");
        connect(off, &QToolButton::clicked, this, [this, i] {
            // After the click is done with: the table, and this button, are made again.
            QTimer::singleShot(0, this, [this, i] {
                if (i < lines_.size()) lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(i));
                changed(true);
            });
        });
        modifiers_->setCellWidget(r, 4, off);
    }
    if (unreadable > 0) {
        const int r = modifiers_->rowCount();
        modifiers_->insertRow(r);
        auto* item = cell(QString("%1 more that the app cannot read").arg(unreadable));
        item->setForeground(theme::current().muted);
        modifiers_->setItem(r, 0, item);
        modifiers_->setItem(r, 1, cell("Map"));
    }
}

void NetherrealmPage::calculate() {
    timer_->stop();
    if (!stale_ || !build_.is_object()) return;
    stale_ = false;
    tob::MapSetup setup{level(), {}};
    for (const Line& l : lines_) setup.lines.push_back(l.text.toStdString());
    try {
        report_ = tob::netherrealmReport(data_, build_, setup);
    } catch (const std::exception& e) {
        report_ = {};
        table_->setRowCount(0);
        note_->setText(QString("Calculation failed: ") + e.what());
        return;
    }
    showLines();
    showReport();
}

void NetherrealmPage::showReport() {
    table_->setRowCount(0);
    if (stale_) return;
    auto row = [this](const QString& name, const QString& town, const QString& map, const QString& change, double by, int better, const QString& tip = {}) {
        const int r = table_->rowCount();
        table_->insertRow(r);
        auto* n = cell(name);
        n->setToolTip(tip);
        table_->setItem(r, 0, n);
        table_->setItem(r, 1, cell(town, true));
        table_->setItem(r, 2, cell(map, true));
        auto* c = cell(change, true);
        setChange(c, by, better);
        table_->setItem(r, 3, c);
    };
    auto amount = [&](const QString& name, double town, double map, const QString& tip = {}) {
        const double by = std::isinf(town) || !(town > 0.0) ? 0.0 : map / town - 1.0;
        row(name, shortNumber(town), shortNumber(map), signedPercent(by), by, 1, tip);
    };
    auto points = [&](const QString& name, double town, double map) {   // percentages: the difference
        const double by = map - town;
        row(name, QString::number(town, 'f', 1) + "%", QString::number(map, 'f', 1) + "%",
            QString("%1%2").arg(by > 0 ? "+" : "").arg(by, 0, 'f', 1), by / 100.0, 1);
    };
    const tob::MapSide &town = report_.town, &map = report_.map;
    amount("DPS", town.dps, map.dps,
           "Full DPS with the game's damage cap: 3T for all your skills together in every 6 frames (15T a second),\n"
           "damage landing once a frame and at most 30 uses a second.");
    if (town.uncappedDps > town.dps * 1.0005 || map.uncappedDps > map.dps * 1.0005) {
        amount("DPS without the damage cap", town.uncappedDps, map.uncappedDps);
        points("Time at the damage cap", town.cappedWindows * 100.0, map.cappedWindows * 100.0);
        // More time at the cap is neither good nor bad.
        table_->item(table_->rowCount() - 1, 3)->setForeground(theme::current().muted);
    }
    if (report_.killTime > 0.0)
        row("Time to kill the same monster", "x1.00", std::isinf(report_.killTime) ? "Never" : "x" + QString::number(report_.killTime, 'f', 2),
            std::isinf(report_.killTime) ? QString() : signedPercent(report_.killTime - 1.0), report_.killTime - 1.0, -1,
            "From your DPS and the monsters' extra Life. Their Life itself is not known, so there are no seconds.");
    const tob::Defences &a = town.defences, &b = map.defences;
    using E = tob::Defences;
    const std::pair<const char*, E::TypeEhp E::*> kTypes[] = {{"Physical", &E::physicalEhp}, {"Fire", &E::fireEhp}, {"Cold", &E::coldEhp},
                                                              {"Lightning", &E::lightningEhp}, {"Erosion", &E::erosionEhp}};
    for (const auto& [name, type] : kTypes) amount(QString("Max %1 hit").arg(name), (a.*type).maxHit, (b.*type).maxHit);
    for (const auto& [name, type] : kTypes) amount(QString("%1 damage over time survived").arg(name), (a.*type).dotEhp, (b.*type).dotEhp);
    points("Armor damage reduction", a.armorReduction * 100.0, b.armorReduction * 100.0);
    points("Evade chance (attacks)", a.evadeChance * 100.0, b.evadeChance * 100.0);
    points("Evade chance (spells)", a.spellEvadeChance * 100.0, b.spellEvadeChance * 100.0);
    points("Fire Resistance", a.fire.effective, b.fire.effective);
    points("Cold Resistance", a.cold.effective, b.cold.effective);
    points("Lightning Resistance", a.lightning.effective, b.lightning.effective);
    points("Erosion Resistance", a.erosion.effective, b.erosion.effective);
    points("Attack Block Chance", a.attackBlock, b.attackBlock);
    points("Spell Block Chance", a.spellBlock, b.spellBlock);
    points("Life Regain", a.lifeRegain, b.lifeRegain);
    points("Energy Shield Regain", a.shieldRegain, b.shieldRegain);
    amount("Life Regeneration per second", a.lifeRegenPerSecond, b.lifeRegenPerSecond);
    int missing = 0;
    for (const auto& r : report_.rows) missing += r.line.kind == Kind::NotCounted || r.line.kind == Kind::Unreadable;
    note_->setText((missing ? QString("%1 of the map's modifiers are not in these numbers. ").arg(missing) : QString()) +
                   "Monsters keep the enemy Resistance and Armor set for your build.");
}

void NetherrealmPage::save() const {
    json lines = json::array();
    for (const Line& l : lines_) lines.push_back({l.text.toStdString(), l.from.toStdString()});
    const json kept = {{"timemark", timemark_->currentIndex()}, {"map", map_->currentText().toStdString()}, {"lines", lines}};
    QSettings().setValue(kSetting, QString::fromStdString(kept.dump()));
}

void NetherrealmPage::restore() {
    const json kept = json::parse(QSettings().value(kSetting).toString().toStdString(), nullptr, false);
    if (!kept.is_object()) return;
    try {
        if (const int t = kept.value("timemark", -1); t >= 0 && t < timemark_->count()) timemark_->setCurrentIndex(t);
        map_->setCurrentIndex(std::max(0, map_->findText(text(kept, "map"))));
        for (const json& l : listIn(kept, "lines"))
            lines_.push_back({QString::fromStdString(l.at(0).get<std::string>()), QString::fromStdString(l.at(1).get<std::string>())});
    } catch (const json::exception&) {   // settings of another version: start empty
        lines_.clear();
    }
}

QStringList NetherrealmPage::lines() const { return rowsOf(modifiers_, 4); }
QStringList NetherrealmPage::rows() const { return rowsOf(table_, 4); }
QString NetherrealmPage::statusText() const { return status_->text(); }
