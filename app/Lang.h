#pragma once
// The app in other languages (owner, 2026-12-25; a pilot: Settings, the Gear tab, the Crafter and the New item window in Simplified Chinese).
//
// English stays the language builds, the engine, share codes and every key are written in: a text is translated where it is
// shown and nowhere else, so a build and its DPS are the same in every language. Two kinds of text:
//  - the app's own words: Qt's tr(), translated in app/lang/<code>.ts (tools: lupdate, Qt Linguist);
//  - the game's: line() and name(), from data/json/lang/<code>.json (tools/scraper/languages.py: the game's own text, by
//    its ids). A text it does not have is shown in English, never translated by guess.
// A language is taken at the start, so a new one waits for a restart.
#include <QString>

#include <vector>

namespace lang {

inline constexpr const char* kEnglish = "en";
struct Language {
    QString code;   // "zh_CN"
    QString name;   // as its speakers write it
    QString draft;  // "draft" in it, while no native speaker has gone through the app's words; empty once one has
};
const std::vector<Language>& all();   // English first

QString saved();   // the setting (English at first)
void save(const QString& code);
QString running();   // this run's; the environment variable TOB_LANG names another one for dev runs
bool english();

// Before the first window: the running language's words, and a font for its writing.
void start();
// The game's text, from the data folder's json. Without it (or in English) line() and name() give back what they get.
void loadGameText(const QString& dataDir);

// A game line as it stands in a build or on a card, rolled ("+52 Max Life"), with its range ("+52(43-60) Max Life") or
// several of them under each other.
QString line(const QString& english);
QString name(const QString& english);   // an item, gear type, talent or body part

// A line without its numbers ("+# Max Life"), and those numbers; languages.py's key() makes the same.
QString key(const QString& line, QStringList* numbers = nullptr);

}  // namespace lang
