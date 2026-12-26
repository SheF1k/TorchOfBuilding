#pragma once
// The hero traits' own figures as the engine names them ("Berserk uptime", mechanics/HeroTraits.cpp and beside), in the
// app's language (Lang.h). One it does not know goes through the game's words, and stays in English without any.
#include <QString>

#include <string>

namespace traitwords {

QString name(const std::string& english);    // "Berserk uptime"
QString value(const std::string& english);   // "Always Up", "2 of 4", "6 ammo"; a number stays as it is

}  // namespace traitwords
