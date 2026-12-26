#pragma once
// What the engine writes for the Sheet and Calcs tabs, in the app's language: rows, sources, the lines of a calculation;
// what the Upgrades tab's changes are called (UpgradeOptions.h) the Dummy's timeline rows and
// the notes beside a Netherrealm map's affixes.
//
// The engine writes them in English with the numbers and names already in ("Berserk: up 80% of the time"), and tests, sorting
// and colours read them that way, so they are translated only where a row is filled in. EngineWordsSheet.cpp,
// EngineWordsCalcs.cpp and the others beside them list the texts with %1, %2 ... for those parts, as tr() has them; a part that is a skill, talent,
// slate or game line gets the game's own text. A text with no translation stays in English, which the window check's language
// run lists.
#include <QString>

namespace enginewords {

QString shown(const QString& english);

} // namespace enginewords
