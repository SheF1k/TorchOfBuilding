#include "Lang.h"

#include <nlohmann/json.hpp>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QHash>
#include <QRegularExpression>
#include <QSettings>
#include <QStringList>
#include <QTranslator>

#include <algorithm>

namespace lang {

namespace {

constexpr const char* kSetting = "language";

struct Text {
    QHash<QString, QString> lines;   // "+# Max Life" -> "+{0} 最大生命"
    // Lines that hold only for some of their numbers ("" for any): the other language says one in words, or two alike
    // could not be told apart (languages.py's template()).
    struct Fixed {
        QStringList numbers;
        QString text;
    };
    QHash<QString, std::vector<Fixed>> fixed;
    QHash<QString, QString> names;
    QHash<QString, QString> skills;   // skill names, tags and stats that differ from `names`
};
Text& words() {
    static Text t;
    return t;
}
QString g_running = kEnglish;

bool offered(const QString& code) {
    return std::any_of(all().begin(), all().end(), [&](const Language& l) { return l.code == code; });
}

// The line for these numbers, before they are put in; empty when the language has none.
QString lineFor(const QString& plain, const QStringList& numbers) {
    if (const auto fixed = words().fixed.constFind(plain); fixed != words().fixed.constEnd())
        for (const Text::Fixed& f : *fixed) {
            bool holds = f.numbers.size() == numbers.size();
            for (qsizetype i = 0; holds && i < numbers.size(); ++i) holds = f.numbers[i].isEmpty() || f.numbers[i] == numbers[i];
            if (holds) return f.text;
        }
    return words().lines.value(plain);
}

// Empty when the language has no such line.
QString translated(const QString& english) {
    QStringList numbers;
    const QString plain = key(english, &numbers);
    QString found = lineFor(plain, numbers);
    // A total the app writes without the sign its affix has ("2310 Armor" for "+2310 Armor").
    if (found.isEmpty() && plain.startsWith('#')) {
        found = lineFor('+' + plain, numbers);
        if (!found.startsWith('+')) return {};
        found.remove(0, 1);
    }
    // "-30% additional damage taken", rolled from "(-30--25)% ...": there the sign is the number's.
    if (found.isEmpty() && plain.contains("-#")) {
        QString unsignedPlain;
        qsizetype at = 0;
        for (qsizetype i = 0; i < plain.size(); ++i) {
            if (plain[i] == '-' && i + 1 < plain.size() && plain[i + 1] == '#') {
                numbers[at].prepend('-');
                continue;
            }
            if (plain[i] == '#') ++at;
            unsignedPlain += plain[i];
        }
        found = lineFor(unsignedPlain, numbers);
    }
    for (qsizetype i = 0; i < numbers.size(); ++i) found.replace(QString("{%1}").arg(i), numbers[i]);
    return found;
}

}  // namespace

const std::vector<Language>& all() {
    static const std::vector<Language> languages = {{kEnglish, "English", {}}, {"zh_CN", QString::fromUtf8("简体中文"), QString::fromUtf8("草稿")},
                                                 {"ru", QString::fromUtf8("Русский"), QString::fromUtf8("черновик")}};
    return languages;
}

QString saved() {
    const QString code = QSettings().value(kSetting, kEnglish).toString();
    return offered(code) ? code : QString(kEnglish);
}
void save(const QString& code) { QSettings().setValue(kSetting, code); }
QString running() { return g_running; }
bool english() { return g_running == kEnglish; }

void start() {
    const QString dev = qEnvironmentVariable("TOB_LANG");
    g_running = offered(dev) ? dev : saved();
    if (english()) return;
    // Qt's own first ("Close", "Yes"), so the app's words win where both have one.
    for (const char* file : {":/lang/qtbase_%1.qm", ":/lang/%1.qm"}) {
        auto* words = new QTranslator(qApp);
        if (words->load(QString(file).arg(g_running))) qApp->installTranslator(words);
        else delete words;
    }
    if (!g_running.startsWith("zh")) return;   // the app's font has the other scripts
    // Named, or a Windows in another language may pick a Japanese font for Chinese characters.
    QFont font = QApplication::font();
    font.setFamilies(font.families() << "Microsoft YaHei UI" << "Microsoft YaHei");
    QApplication::setFont(font);
}

void loadGameText(const QString& dataDir) {
    words() = {};
    if (english()) return;
    QFile file(QDir(dataDir).filePath("json/lang/" + g_running + ".json"));
    if (!file.open(QIODevice::ReadOnly)) return;
    const auto json = nlohmann::json::parse(file.readAll().toStdString(), nullptr, false);
    if (!json.is_object()) return;
    const auto read = [&json](const char* part, QHash<QString, QString>& into) {
        const auto found = json.find(part);
        if (found == json.end()) return;
        for (const auto& [english, other] : found->items())
            into.insert(QString::fromStdString(english), QString::fromStdString(other.get<std::string>()));
    };
    read("lines", words().lines);
    read("names", words().names);
    read("skills", words().skills);
    if (const auto fixed = json.find("fixed"); fixed != json.end())
        for (const auto& [english, lines] : fixed->items())
            for (const auto& entry : lines) {
                Text::Fixed f{{}, QString::fromStdString(entry[1].get<std::string>())};
                for (const auto& n : entry[0]) f.numbers << (n.is_null() ? QString() : QString::fromStdString(n.get<std::string>()));
                words().fixed[QString::fromStdString(english)].push_back(std::move(f));
            }
}

QStringList knownLines() { return words().lines.keys() + words().fixed.keys(); }

QString key(const QString& line, QStringList* numbers) {
    static const QRegularExpression token(
        QStringLiteral(R"(\d+(?:\.\d+)?\(\s*-?\d+(?:\.\d+)?\s*[–-]\s*-?\d+(?:\.\d+)?\s*\)|\(\s*-?\d+(?:\.\d+)?\s*[–-]\s*-?\d+(?:\.\d+)?\s*\)|\d+(?:\.\d+)?)"));
    const QString whole = line.simplified();
    QString out;
    qsizetype end = 0;
    for (auto it = token.globalMatch(whole); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        out += whole.mid(end, m.capturedStart() - end) + '#';
        end = m.capturedEnd();
        if (numbers) *numbers << m.captured();
    }
    return out + whole.mid(end);
}

QString line(const QString& english) {
    if (words().lines.isEmpty()) return english;
    QStringList out;
    for (const QString& one : english.split('\n')) {
        const QString other = translated(one);
        out << (other.isEmpty() ? one : other);
    }
    return out.join('\n');
}

QString text(const QString& english) {
    if (lang::english()) return english;
    QStringList lines = english.split('\n');
    for (QString& one : lines) {
        const QStringList parts = one.split(" | ");
        QStringList out;
        for (qsizetype i = 0; i < parts.size(); ++i) {
            // One line can hold a " | " itself ("Hero Trait Exclusive: Berserker Rehan | Anger").
            if (i + 1 < parts.size())
                if (const QString both = parts[i] + " | " + parts[i + 1], other = line(both); other != both) {
                    out << other;
                    ++i;
                    continue;
                }
            const QString other = line(parts[i]);
            out << (other == parts[i] ? name(parts[i]) : other);
        }
        one = out.join(" | ");
    }
    return lines.join('\n');
}

QString name(const QString& english) { return words().names.value(english, english); }

QString skillPart(const QString& english) {
    static const QHash<QString, QString> parts = [] {
        QHash<QString, QString> found;
        static const QRegularExpression ofSkill(QString::fromUtf8(R"(^.+?(?:: |：\s*)(.+?)(?:\s*[(（][^()（）]*[)）])?$)"));
        const auto& names = words().names;
        QStringList keys = names.keys();
        keys.sort();   // the same one every time where two skills' parts share a name
        for (const QString& key : keys) {
            // The engine's own name for it: "precise: spell amplification", "precise spell amplification".
            for (const QString& own : {key.toLower(), key.toLower().replace(": ", " ")})
                if (!found.contains(own)) found.insert(own, names.value(key));
            const auto from = ofSkill.match(key), to = ofSkill.match(names.value(key));
            if (key.contains(": ") && from.hasMatch() && to.hasMatch() && !found.contains(from.captured(1))) found.insert(from.captured(1), to.captured(1));
        }
        return found;
    }();
    return parts.value(english, english);
}

QString skill(const QString& english) { return words().skills.value(english, name(english)); }

}  // namespace lang
