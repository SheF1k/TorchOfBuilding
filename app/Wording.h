#pragma once
// How the app's text is written (owner, 2026-12-24): every label, row, heading, button, list entry, tooltip and message
// starts with a capital letter, the rest is sentence case, and game terms keep the game's capitals. Text that goes on from
// something before it stays lowercase: units, "/ 60% max", a note in brackets after a name, what follows "Not allowed:".
//
// Names the engine works with ("combo starter 1", "ignite", a reason) are also keys of builds and the Config, so they stay
// as they are and get their capitals here, where they are shown. The window check's "wording" area finds what was missed.
#include <QString>

namespace tob { struct GameData; }

namespace wording {

// The text with its first letter a capital, past HTML tags and an opening bracket. Affix text ("#% ..."), numbers and
// factors ("x1.5") stay as they are.
QString capital(const QString& text);
// A name with each word a capital, as the game writes skills and their parts: "Steep Strike", "Rain of Arrows".
QString name(const QString& text);
// A source the engine wrote: a skill it names in lowercase, alone or after "Granted: ", gets the name on its card
// ("precise cruelty" -> "Precise: Cruelty"); anything else is capital().
QString source(const tob::GameData& data, const QString& text);

}  // namespace wording
