#include "UpgradeRules.h"

#include "Theme.h"
#include "UpgradeOptions.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

QStringList UpgradeRules::inWords() const {
    QStringList out;
    const auto resistance = [&](const char* name, int rule) {
        if (rule != AnyResistance) out << (rule == Capped ? UpgradeRulesPanel::tr("%1 at the cap") : UpgradeRulesPanel::tr("%1 no lower")).arg(UpgradeRulesPanel::tr(name));
    };
    resistance(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Elemental Resistance"), elemental);
    resistance(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Erosion Resistance"), erosion);
    const auto pool = [&](const char* name, int most) {
        if (most == 0) out << UpgradeRulesPanel::tr("%1 no lower").arg(UpgradeRulesPanel::tr(name));
        else if (most > 0) out << UpgradeRulesPanel::tr("%1 at most %2% lower").arg(UpgradeRulesPanel::tr(name)).arg(most);
    };
    pool(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Max Life"), life);
    pool(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Max Energy Shield"), shield);
    pool(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Movement Speed"), speed);
    if (maxHit > 0) out << UpgradeRulesPanel::tr("Max hit at least %L1").arg(maxHit);
    if (!affixes) out << UpgradeRulesPanel::tr("No new affixes");
    if (!legendaries) out << UpgradeRulesPanel::tr("No new legendaries");
    if (!supports) out << UpgradeRulesPanel::tr("No other supports");
    QStringList more;
    if (memories) more << UpgradeRulesPanel::tr("memories");
    if (pacts) more << UpgradeRulesPanel::tr("Pactspirits");
    if (talents) more << UpgradeRulesPanel::tr("talents");
    if (!more.isEmpty()) out << UpgradeRulesPanel::tr("With %1").arg(more.join(", "));
    if (affixes && keepResistanceAffixes) out << UpgradeRulesPanel::tr("Resistance affixes kept");
    return out;
}

bool UpgradeRules::restricts() const {
    UpgradeRules plain = *this;
    plain.memories = plain.pacts = plain.talents = false;
    return !plain.inWords().isEmpty();
}

std::set<std::string> UpgradeRules::kept() const {
    std::set<std::string> out;
    if (!affixes) out.insert(UpgradeOptions::kNoAffixes);
    if (!legendaries) out.insert(UpgradeOptions::kNoLegendaries);
    if (!supports) out.insert(UpgradeOptions::kNoSupports);
    if (!memories) out.insert(UpgradeOptions::kNoMemories);
    if (!pacts) out.insert(UpgradeOptions::kNoPacts);
    if (!talents) out.insert(UpgradeOptions::kNoTalents);
    if (keepResistanceAffixes) out.insert(UpgradeOptions::kResistanceAffixes);
    return out;
}

namespace {
std::vector<std::pair<const char*, double>> hitsOf(const tob::Defences& d) {
    return {{QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Physical"), d.physicalEhp.maxHit}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Fire"), d.fireEhp.maxHit}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Cold"), d.coldEhp.maxHit},
            {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Lightning"), d.lightningEhp.maxHit}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Erosion"), d.erosionEhp.maxHit}};
}
}  // namespace

std::pair<const char*, double> UpgradeRules::weakest(const tob::Defences& d) {
    const auto hits = hitsOf(d);
    return *std::ranges::min_element(hits, {}, &std::pair<const char*, double>::second);
}

UpgradeRules::Kept::Kept(const tob::Defences& d)
    : sealed(std::max(d.manaSealNeeded, d.lifeSealNeeded)), maxLife(d.maxLife), maxEnergyShield(d.maxEnergyShield), movementSpeed(d.movementSpeed),
      fire(d.fire), cold(d.cold), lightning(d.lightning), erosion(d.erosion) {
    std::ranges::transform(hitsOf(d), maxHits.begin(), &std::pair<const char*, double>::second);
}

std::function<std::vector<double>(const UpgradeRules::Kept&)> UpgradeRules::margins(const Kept& now) const {
    return [rules = *this, now](const Kept& d) {
        std::vector<double> out;
        out.push_back(std::max(100.0, now.sealed) - d.sealed);
        const auto resistance = [&](int rule, const tob::Defences::Resistance& was, const tob::Defences::Resistance& is) {
            if (rule == Capped) out.push_back(is.total - is.max);
            if (rule != NotLower) return;
            out.push_back(is.total - was.effective);
            out.push_back(is.max - was.effective);
        };
        resistance(rules.elemental, now.fire, d.fire);
        resistance(rules.elemental, now.cold, d.cold);
        resistance(rules.elemental, now.lightning, d.lightning);
        resistance(rules.erosion, now.erosion, d.erosion);
        const auto pool = [&](int most, double was, double is) {
            if (most != kAny && was > 0.0) out.push_back((is / was - 1.0) * 100.0 + most);
        };
        pool(rules.life, now.maxLife, d.maxLife);
        pool(rules.shield, now.maxEnergyShield, d.maxEnergyShield);
        if (rules.speed != kAny) out.push_back(d.movementSpeed - now.movementSpeed + rules.speed);
        if (rules.maxHit > 0)   // each type by itself: what mends one may do nothing for another. No more than ten times counts.
            for (double hit : d.maxHits) out.push_back((std::min(hit / rules.maxHit, 10.0) - 1.0) * 100.0);
        return out;
    };
}

namespace {

// Each saved rule by its name.
template <class Rules, class Do>
void eachRule(Rules& r, Do&& with) {
    with("elemental", r.elemental);
    with("erosion", r.erosion);
    with("life", r.life);
    with("shield", r.shield);
    with("speed", r.speed);
    with("maxHit", r.maxHit);
    with("affixes", r.affixes);
    with("legendaries", r.legendaries);
    with("supports", r.supports);
    with("memories", r.memories);
    with("pactspirits", r.pacts);
    with("talents", r.talents);
    with("keepResistanceAffixes", r.keepResistanceAffixes);
}

QString keyOf(const char* name) { return QString("upgrades/rules/") + name; }

}  // namespace

void UpgradeRules::load() {
    if (QCoreApplication::organizationName().isEmpty()) return;
    const QSettings settings;
    eachRule(*this, [&](const char* name, auto& value) {
        const QVariant saved = settings.value(keyOf(name));
        if (!saved.isValid()) return;
        if constexpr (std::is_same_v<std::remove_reference_t<decltype(value)>, bool>) value = saved.toBool();
        else value = saved.toInt();
    });
}

void UpgradeRules::save() const {
    if (QCoreApplication::organizationName().isEmpty()) return;
    QSettings settings;
    eachRule(*this, [&](const char* name, const auto& value) { settings.setValue(keyOf(name), value); });
}

UpgradeRulesPanel::UpgradeRulesPanel(QWidget* keep, QWidget* parent) : QFrame(parent) {
    setObjectName("upgradeRules");
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(10, 8, 10, 10);
    v->setSpacing(6);
    const auto heading = [&](const char* text) {
        auto* l = new QLabel(tr(text));
        QFont f = l->font();
        f.setBold(true);
        l->setFont(f);
        return l;
    };
    auto* top = new QHBoxLayout;
    top->addWidget(heading(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Every set must keep")), 1);
    auto* clear = new QPushButton(tr("Clear"));
    clear->setObjectName("clearUpgradeRules");
    clear->setToolTip(tr("Takes every rule away"));
    connect(clear, &QPushButton::clicked, this, [this] {
        setRules({});
        rules_.save();
        emit changed();
    });
    top->addWidget(clear);
    v->addLayout(top);
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(2, 1);
    using Choices = std::vector<std::pair<const char*, int>>;
    const auto choice = [&](const char* text, const char* name, const Choices& choices, const char* tip) {
        auto* box = new QComboBox;
        box->setObjectName(name);
        for (const auto& [label, value] : choices) box->addItem(tr(label), value);
        box->setToolTip(tr(tip));
        connect(box, &QComboBox::currentIndexChanged, this, &UpgradeRulesPanel::read);
        const int r = grid->rowCount();
        grid->addWidget(new QLabel(tr(text)), r, 0);
        grid->addWidget(box, r, 1);
        return box;
    };
    const Choices resistances = {{QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Can change"), UpgradeRules::AnyResistance}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "No lower than now"), UpgradeRules::NotLower}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "At the cap"), UpgradeRules::Capped}};
    const Choices pools = {{QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Can change"), UpgradeRules::kAny}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "No lower than now"), 0}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "At most 5% lower"), 5}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "At most 10% lower"), 10}, {QT_TRANSLATE_NOOP("UpgradeRulesPanel", "At most 20% lower"), 20}};
    elemental_ = choice(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Elemental Resistance"), "ruleElemental", resistances,
                        QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Fire, Cold and Lightning, each.\nNo lower than now: what you have now, up to its max, never drops.\nAt the cap: each one is at its max, also one that is not yet. The max itself may drop with an item that raised it."));
    erosion_ = choice(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Erosion Resistance"), "ruleErosion", resistances, QT_TRANSLATE_NOOP("UpgradeRulesPanel", "No lower than now: what you have now, up to its max, never drops.\nAt the cap: it is at its max, also when it is not yet."));
    life_ = choice(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Max Life"), "ruleLife", pools, QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Compared with the build as it is now"));
    shield_ = choice(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Max Energy Shield"), "ruleShield", pools, QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Compared with the build as it is now"));
    speed_ = choice(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Movement Speed"), "ruleSpeed", pools, QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Compared with the build as it is now"));
    maxHit_ = new QSpinBox;
    maxHit_->setObjectName("ruleMaxHit");
    maxHit_->setRange(0, 10'000'000);
    maxHit_->setSingleStep(100);
    maxHit_->setGroupSeparatorShown(true);
    maxHit_->setSpecialValueText(tr("Any"));
    maxHit_->setKeyboardTracking(false);
    maxHit_->setToolTip(tr("The biggest single hit you survive, of every damage type, is at least this: a normal hit, as Max hit under the results shows it"));
    connect(maxHit_, &QSpinBox::valueChanged, this, &UpgradeRulesPanel::read);
    maxHitNow_ = new QLabel;
    maxHitNow_->setObjectName("ruleMaxHitNow");
    const int row = grid->rowCount();
    grid->addWidget(new QLabel(tr("Minimum max hit")), row, 0);
    grid->addWidget(maxHit_, row, 1);
    grid->addWidget(maxHitNow_, row, 2);
    v->addLayout(grid);
    v->addSpacing(4);
    v->addWidget(heading(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "What may change")));
    const auto tick = [&](const char* text, const char* name, const char* tip) {
        auto* box = new QCheckBox(tr(text));
        box->setObjectName(name);
        box->setToolTip(tr(tip));
        connect(box, &QCheckBox::toggled, this, &UpgradeRulesPanel::read);
        return box;
    };
    auto* kinds = new QHBoxLayout;
    kinds->setSpacing(12);
    kinds->addWidget(affixes_ = tick(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Affixes"), "ruleAffixes", QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Crafts new affixes on your worn gear")));
    kinds->addWidget(legendaries_ = tick(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Legendaries"), "ruleLegendaries", QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Puts legendaries in place of your worn gear")));
    kinds->addWidget(supports_ = tick(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Supports"), "ruleSupports", QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Swaps supports on the main skill and the Full DPS skills")));
    kinds->addStretch();
    v->addLayout(kinds);
    auto* more = new QHBoxLayout;
    more->setSpacing(12);
    more->addWidget(memories_ = tick(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Hero Memories"), "ruleMemories", QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Rolls other base stats and affixes on your worn memories. Their Memory Revival stays.")));
    more->addWidget(pacts_ = tick(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Pactspirits"), "rulePacts", QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Swaps Pactspirits, at the level and with the Fates of the one replaced, and the Fates and Kismets on them")));
    more->addWidget(talents_ = tick(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Talents"), "ruleTalents", QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Moves talent points, swaps core talents and tries other professions, with as many points on each page. The search takes longer.")));
    more->addStretch();
    v->addLayout(more);
    v->addWidget(keepResistances_ = tick(QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Don't craft over resistance affixes"), "ruleKeepResistances",
                                         QT_TRANSLATE_NOOP("UpgradeRulesPanel", "Leaves every affix with a resistance on it alone. A legendary can still replace the whole item.")));
    auto* last = new QHBoxLayout;
    last->addWidget(keep);
    last->addStretch();
    v->addLayout(last);
    setRules({});
    restyle();
}

void UpgradeRulesPanel::restyle() {
    const theme::Tokens& t = theme::current();
    setStyleSheet(QString("QFrame#upgradeRules { background: %1; border: 1px solid %2; border-radius: %3px; }")
                      .arg(t.panel.name(), t.border.name())
                      .arg(theme::radius()));
    maxHitNow_->setStyleSheet("color: " + theme::css(t.muted));
}

void UpgradeRulesPanel::setNow(const tob::Defences& now) {
    const auto [type, hit] = UpgradeRules::weakest(now);
    maxHitNow_->setText(tr("Now %L1 (%2)").arg(std::floor(hit), 0, 'f', 0).arg(tr(type)));
}

void UpgradeRulesPanel::showEvent(QShowEvent* e) {
    QFrame::showEvent(e);
    emit shown();
}

void UpgradeRulesPanel::setRules(const UpgradeRules& rules) {
    rules_ = rules;
    const auto pick = [](QComboBox* box, int value) {
        const QSignalBlocker quiet(box);
        box->setCurrentIndex(std::max(0, box->findData(value)));
    };
    pick(elemental_, rules.elemental);
    pick(erosion_, rules.erosion);
    pick(life_, rules.life);
    pick(shield_, rules.shield);
    pick(speed_, rules.speed);
    {
        const QSignalBlocker quiet(maxHit_);
        maxHit_->setValue(rules.maxHit);
    }
    const auto set = [](QCheckBox* box, bool on) {
        const QSignalBlocker quiet(box);
        box->setChecked(on);
    };
    set(affixes_, rules.affixes);
    set(legendaries_, rules.legendaries);
    set(supports_, rules.supports);
    set(memories_, rules.memories);
    set(pacts_, rules.pacts);
    set(talents_, rules.talents);
    set(keepResistances_, rules.keepResistanceAffixes);
    keepResistances_->setEnabled(rules.affixes);
}

void UpgradeRulesPanel::read() {
    rules_.elemental = elemental_->currentData().toInt();
    rules_.erosion = erosion_->currentData().toInt();
    rules_.life = life_->currentData().toInt();
    rules_.shield = shield_->currentData().toInt();
    rules_.speed = speed_->currentData().toInt();
    rules_.maxHit = maxHit_->value();
    rules_.affixes = affixes_->isChecked();
    rules_.legendaries = legendaries_->isChecked();
    rules_.supports = supports_->isChecked();
    rules_.memories = memories_->isChecked();
    rules_.pacts = pacts_->isChecked();
    rules_.talents = talents_->isChecked();
    rules_.keepResistanceAffixes = keepResistances_->isChecked();
    keepResistances_->setEnabled(rules_.affixes);
    rules_.save();
    emit changed();
}
