#pragma once
// The tables behind EngineWords.h: English texts of the engine with %1, %2 ... where a number or a name stands.
#include <span>

namespace enginewords {

using Texts = std::span<const char* const>;
std::span<const Texts> sheetTexts();   // EngineWordsSheet.cpp
std::span<const Texts> calcsTexts();   // EngineWordsCalcs.cpp
std::span<const Texts> upgradesTexts();   // EngineWordsUpgrades.cpp
std::span<const Texts> dummyTexts();   // EngineWordsDummy.cpp
std::span<const Texts> netherrealmTexts();   // EngineWordsNetherrealm.cpp

} // namespace enginewords
