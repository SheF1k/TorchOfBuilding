#pragma once
// What the parts of the window check's language run share (window_check_language.cpp, window_check_language_results.cpp).
#include "window_check.h"

#include <nlohmann/json_fwd.hpp>

namespace langcheck {

using windowcheck::Check;

// Whether a text has English words left, but for those that stay (names of programs, units).
bool english(const QString& text);
// What a widget and all in it show or say on hover, but for text the player typed or the build holds.
QStringList textsIn(const QWidget& page, bool shownOnly);
// A page has at least `least` texts and none of them in English.
void checkPage(const QWidget& page, const QString& what, const Check& check, bool shownOnly = false, int least = 5);
nlohmann::json openedBuild();
bool translatedText(const nlohmann::json& json);   // it holds Chinese or Russian
void showTab(MainWindow& w, const QString& name);   // an editing tab by its key ("hero")
void useRealFonts(MainWindow& w);

} // namespace langcheck
