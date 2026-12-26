#include "EngineWords.h"

#include "EngineWordTables.h"
#include "Lang.h"
#include "SlateEditor.h"
#include "TraitWords.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <vector>

namespace {

// A text of the tables with its places: "%1: up %2 of the time" -> literals "", ": up ", " of the time", places 1, 2.
struct Pattern {
    const char* source;
    QStringList literals;
    std::vector<int> places;
    std::vector<bool> blessing;   // the place is a Blessing's short name ("Focus" in "%1 Blessing lost ...")
    qsizetype weight = 0;         // letters outside the places: the closest pattern is the one with the most
};

const QRegularExpression& placeMark() {
    static const QRegularExpression mark("%(\\d{1,2})");
    return mark;
}

QString lowerFirst(QString text) {
    if (!text.isEmpty()) text[0] = text[0].toLower();
    return text;
}

struct Tables {
    QHash<QString, const char*> whole;   // texts without places, their first letter small
    std::vector<Pattern> patterns;       // the closest first
};

void addTexts(Tables& into, enginewords::Texts texts) {
    for (const char* source : texts) {
        const QString text = QString::fromUtf8(source);
        Pattern p{source, {}, {}, {}, 0};
        qsizetype end = 0;
        for (auto it = placeMark().globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            p.literals << text.mid(end, m.capturedStart() - end);
            p.places.push_back(m.captured(1).toInt());
            end = m.capturedEnd();
            p.blessing.push_back(QStringView(text).mid(end).startsWith(QLatin1String(" Blessing")));
        }
        if (p.places.empty()) {
            into.whole.insert(lowerFirst(text), source);
            continue;
        }
        p.literals << text.mid(end);
        for (const QString& l : p.literals) p.weight += l.size();
        into.patterns.push_back(std::move(p));
    }
}

const Tables& tables() {
    static const Tables built = [] {
        Tables t;
        for (const enginewords::Texts& texts : enginewords::sheetTexts()) addTexts(t, texts);
        std::stable_sort(t.patterns.begin(), t.patterns.end(), [](const Pattern& a, const Pattern& b) { return a.weight > b.weight; });
        return t;
    }();
    return built;
}

// The text's parts at the pattern's places, or empty. Its first letter may be a capital the app gave it (Wording.h).
QStringList partsOf(const Pattern& p, const QString& text) {
    const QString& first = p.literals.front();
    const QString& last = p.literals.back();
    if (text.size() < p.weight + static_cast<qsizetype>(p.places.size()) || !text.endsWith(last)) return {};
    if (!first.isEmpty() && (text[0].toLower() != first[0].toLower() || QStringView(text).mid(1, first.size() - 1) != QStringView(first).mid(1))) return {};
    const qsizetype stop = text.size() - last.size();
    QStringList parts;
    qsizetype at = first.size();
    for (qsizetype i = 1; i + 1 < p.literals.size(); ++i) {
        const qsizetype found = text.indexOf(p.literals[i], at + 1);
        if (found < 0 || found >= stop) return {};
        parts << text.mid(at, found - at);
        at = found + p.literals[i].size();
    }
    if (at >= stop) return {};
    return parts << text.mid(at, stop - at);
}

QString translated(const char* source) { return QCoreApplication::translate("EngineWords", source); }

// A name or line of the game, or empty.
QString gameText(const QString& english) {
    const auto other = [&english](const QString& found) { return found == english ? QString() : found; };
    if (const QString figure = other(traitwords::name(english.toStdString())); !figure.isEmpty()) return figure;
    if (const QString skill = other(lang::skill(english)); !skill.isEmpty()) return skill;
    if (const QString part = other(lang::skillPart(english)); !part.isEmpty()) return part;
    return other(lang::line(english));
}

// Empty when nothing of the text is known.
QString translate(const QString& text);

QString orSame(const QString& text) {
    const QString other = translate(text);
    return other.isEmpty() ? text : other;
}

// A pattern of a few letters ("%1 of %2", "%1 s") would also match in a name ("Wings of Light").
constexpr qsizetype kShort = 6;

QString byPattern(const QString& text, bool shortOnes) {
    for (const Pattern& p : tables().patterns) {
        if ((p.weight < kShort) != shortOnes) continue;
        const QStringList parts = partsOf(p, text);
        if (parts.isEmpty()) continue;
        const QString form = translated(p.source);
        if (form == QString::fromUtf8(p.source)) continue;   // the language has none
        QString out;
        qsizetype end = 0;
        for (auto it = placeMark().globalMatch(form); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            out += form.mid(end, m.capturedStart() - end);
            end = m.capturedEnd();
            const auto place = std::find(p.places.begin(), p.places.end(), m.captured(1).toInt());
            if (place == p.places.end()) continue;
            const auto i = static_cast<std::size_t>(place - p.places.begin());
            out += orSame(p.blessing[i] ? parts[static_cast<qsizetype>(i)] + " Blessing" : parts[static_cast<qsizetype>(i)]);
        }
        return out + form.mid(end);
    }
    return {};
}

// "a (b)", "a: b" and "a, b", each part on its own.
QString bySplitting(const QString& text) {
    const bool wide = lang::running().startsWith("zh");   // Chinese has brackets and marks of its own
    const QString opened = wide ? QString::fromUtf8("（") : QString(" ("), closed = wide ? QString::fromUtf8("）") : QString(")");
    if (text.endsWith(')'))
        if (const qsizetype open = text.lastIndexOf(" ("); open > 0) {
            const QString before = translate(text.left(open)), inside = translate(text.mid(open + 2, text.size() - open - 3));
            if (!before.isEmpty() || !inside.isEmpty())
                return (before.isEmpty() ? text.left(open) : before) + opened + (inside.isEmpty() ? text.mid(open + 2, text.size() - open - 3) : inside) + closed;
        }
    const std::pair<QString, QString> marks[] = {{": ", wide ? QString::fromUtf8("：") : QString(": ")},
                                                 {", ", wide ? QString::fromUtf8("，") : QString(", ")}, {" + ", " + "}};
    for (const auto& [mark, own] : marks)
        if (const qsizetype at = text.indexOf(mark); at > 0) {
            const QString before = translate(text.left(at)), after = translate(text.mid(at + mark.size()));
            if (!before.isEmpty() || !after.isEmpty())
                return (before.isEmpty() ? text.left(at) : before) + own + (after.isEmpty() ? text.mid(at + mark.size()) : after);
        }
    // A value in front: "+50% additional", "+12 Life".
    static const QRegularExpression kValue(R"(^([-+x]?[\d.]+[%KMBT]?(?: - [\d.]+[KMBT]?)?) (.+)$)");
    if (const auto m = kValue.match(text); m.hasMatch())
        if (const QString rest = translate(m.captured(2)); !rest.isEmpty()) return m.captured(1) + " " + rest;
    return {};
}

QString translate(const QString& text) {
    static const QRegularExpression kNumber(R"(^[-+x/ ]*[\d.,]+[%KMBT]?$)");
    if (text.isEmpty() || kNumber.match(text).hasMatch()) return {};
    if (const char* source = tables().whole.value(lowerFirst(text)))
        if (const QString other = translated(source); other != QString::fromUtf8(source)) return other;
    if (const QString game = gameText(text); !game.isEmpty()) return game;
    if (const QString form = byPattern(text, false); !form.isEmpty()) return form;
    if (const QString parts = bySplitting(text); !parts.isEmpty()) return parts;
    if (const QString form = byPattern(text, true); !form.isEmpty()) return form;
    const QString slate = slateShown(text);
    return slate == text ? QString() : slate;
}

} // namespace

QString enginewords::shown(const QString& english) { return lang::english() ? english : orSame(english); }
