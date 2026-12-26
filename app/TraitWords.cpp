#include "TraitWords.h"

#include "Lang.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace traitwords {

namespace {

const char* const kNames[] = {
    QT_TRANSLATE_NOOP("TraitWords", "Berserk duration"),
    QT_TRANSLATE_NOOP("TraitWords", "Berserk uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Blank Firing uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Bombs a second"),
    QT_TRANSLATE_NOOP("TraitWords", "Breeze stacks (average)"),
    QT_TRANSLATE_NOOP("TraitWords", "Burning Red uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Burst cooldown"),
    QT_TRANSLATE_NOOP("TraitWords", "Bursts a second while Berserk"),
    QT_TRANSLATE_NOOP("TraitWords", "Centralization stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Chains of Enslavement damage"),
    QT_TRANSLATE_NOOP("TraitWords", "Cold Pulse DPS"),
    QT_TRANSLATE_NOOP("TraitWords", "Cold Pulses a second"),
    QT_TRANSLATE_NOOP("TraitWords", "Contingency Machines uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Crimson Shades"),
    QT_TRANSLATE_NOOP("TraitWords", "Desecration stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Electrify stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Feline Figure's Numbed stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Firing (not reloading)"),
    QT_TRANSLATE_NOOP("TraitWords", "Frostfire Rampage cooldown"),
    QT_TRANSLATE_NOOP("TraitWords", "Frostfire Rampage duration"),
    QT_TRANSLATE_NOOP("TraitWords", "Frostfire Rampage uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "God's Boon buffs uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "God's Boon cast every"),
    QT_TRANSLATE_NOOP("TraitWords", "Governance stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Heat Up stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Holy Domain"),
    QT_TRANSLATE_NOOP("TraitWords", "Hunting Instinct uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Hyper-Resonance uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Illusion casts a second"),
    QT_TRANSLATE_NOOP("TraitWords", "Incarnation uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Incisive uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Ingenuity Overload every"),
    QT_TRANSLATE_NOOP("TraitWords", "Magazine size"),
    QT_TRANSLATE_NOOP("TraitWords", "Magic Shot uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Main skill casts per Vendetta"),
    QT_TRANSLATE_NOOP("TraitWords", "Max Heat Up stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Max Rage"),
    QT_TRANSLATE_NOOP("TraitWords", "Mechanical Parts picked up recently"),
    QT_TRANSLATE_NOOP("TraitWords", "Mercury Pts (average)"),
    QT_TRANSLATE_NOOP("TraitWords", "Murderous Intent"),
    QT_TRANSLATE_NOOP("TraitWords", "Nourished uses"),
    QT_TRANSLATE_NOOP("TraitWords", "Overload uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Overload's additional damage"),
    QT_TRANSLATE_NOOP("TraitWords", "Purgatory cooldown"),
    QT_TRANSLATE_NOOP("TraitWords", "Purgatory duration"),
    QT_TRANSLATE_NOOP("TraitWords", "Purgatory uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Realm of Mercury uptime"),
    QT_TRANSLATE_NOOP("TraitWords", "Reconjuring"),
    QT_TRANSLATE_NOOP("TraitWords", "Reload time"),
    QT_TRANSLATE_NOOP("TraitWords", "Seething Spirit casts a second"),
    QT_TRANSLATE_NOOP("TraitWords", "Self-Destructs a second"),
    QT_TRANSLATE_NOOP("TraitWords", "Spacetime Illusions"),
    QT_TRANSLATE_NOOP("TraitWords", "Spacetime Turbulence DPS"),
    QT_TRANSLATE_NOOP("TraitWords", "Special Ammo chance"),
    QT_TRANSLATE_NOOP("TraitWords", "Stalker stacks"),
    QT_TRANSLATE_NOOP("TraitWords", "Tide Effect"),
    QT_TRANSLATE_NOOP("TraitWords", "Twisted Spacetime records"),
    QT_TRANSLATE_NOOP("TraitWords", "Vendetta cast every"),
    QT_TRANSLATE_NOOP("TraitWords", "Whimsy Explosion every"),
};
const char* const kValues[] = {
    QT_TRANSLATE_NOOP("TraitWords", "Always Up"),
    QT_TRANSLATE_NOOP("TraitWords", "Up"),
    QT_TRANSLATE_NOOP("TraitWords", "Off"),
};

QString tr(const char* text) { return QCoreApplication::translate("TraitWords", text); }

}  // namespace

QString name(const std::string& english) {
    if (lang::english()) return QString::fromStdString(english);
    for (const char* known : kNames)
        if (english == known) return tr(known);
    // Sage's Elixirs, by the skill's name.
    const QString text = QString::fromStdString(english), uptime = " uptime";
    if (text.endsWith(uptime)) return QCoreApplication::translate("TraitWords", "%1 uptime").arg(lang::skill(text.chopped(uptime.size())));
    const QString levels = " Skill Levels";   // The Three Saints'
    if (text.endsWith(levels)) return QCoreApplication::translate("TraitWords", "%1 Skill Levels").arg(lang::skill(text.chopped(levels.size())));
    return lang::text(text);
}

QString value(const std::string& english) {
    const QString text = QString::fromStdString(english);
    if (lang::english()) return text;
    for (const char* known : kValues)
        if (english == known) return tr(known);
    static const QRegularExpression of("^(\\S+) of (\\S+)$"), ammo("^(\\S+) ammo$"), seconds("^(\\S+) s$"), saints("^(\\S+ / \\S+), picked (\\S+)$");
    if (const auto m = of.match(text); m.hasMatch()) return QCoreApplication::translate("TraitWords", "%1 of %2").arg(m.captured(1), m.captured(2));
    if (const auto m = ammo.match(text); m.hasMatch()) return QCoreApplication::translate("TraitWords", "%1 ammo").arg(m.captured(1));
    if (const auto m = seconds.match(text); m.hasMatch()) return QCoreApplication::translate("TraitWords", "%1 s").arg(m.captured(1));
    if (const auto m = saints.match(text); m.hasMatch()) return QCoreApplication::translate("TraitWords", "%1, picked %2").arg(m.captured(1), m.captured(2));
    return text;
}

}  // namespace traitwords
