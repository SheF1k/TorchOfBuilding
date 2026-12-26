#include "Wording.h"

#include "tob/GameData.h"

#include <QRegularExpression>
#include <QStringList>

#include <nlohmann/json.hpp>

QString wording::capital(const QString& text) {
    qsizetype i = 0;
    while (i < text.size()) {
        if (text[i] == '<') {
            const qsizetype end = text.indexOf('>', i);
            if (end < 0) return text;
            i = end + 1;
        } else if (text[i] == '(' || text[i].isSpace()) ++i;
        else break;
    }
    if (i >= text.size() || !text[i].isLower()) return text;
    if (text[i] == 'x' && i + 1 < text.size() && text[i + 1].isDigit()) return text;
    QString out = text;
    out[i] = out[i].toUpper();
    return out;
}

QString wording::name(const QString& text) {
    static const QStringList kSmall = {"a", "an", "and", "at", "by", "for", "from", "in", "of", "on", "or", "the", "to", "with"};
    QStringList words = text.split(' ');
    for (qsizetype i = 0; i < words.size(); ++i)
        if (i == 0 || !kSmall.contains(words[i])) words[i] = capital(words[i]);
    return words.join(' ');
}

QString wording::source(const tob::GameData& data, const QString& text) {
    if (text == "Extra modifiers") return "Custom modifiers";   // the box's name in the Config tab
    static const QRegularExpression kParts(R"(^((?:Granted|Aura|Focus|Triggered): )?([a-z].*?)( Buff| Origin)?( \(.*\))?$)");
    const QRegularExpressionMatch m = kParts.match(text);
    if (!m.hasMatch()) return capital(text);
    const nlohmann::json* card = data.skill(m.captured(2).toStdString());
    if (!card) return m.captured(1) + capital(text.mid(m.capturedLength(1)));
    const QString named = QString::fromStdString(card->value("name", m.captured(2).toStdString()));
    return m.captured(1) + named + m.captured(3) + m.captured(4);
}
