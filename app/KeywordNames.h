#pragma once
// The names of the game's things, from the data the app has loaded: for keywords::load, which keeps them plain.
#include <QStringList>

struct CraftData;
namespace tob {
struct GameData;
}

// Gear bases, legendaries, skills, Pactspirits and their nodes, Fates, hero traits, slate and core talents, followers and
// their skills, Synthetic Troops and Modules, Netherrealm maps, Compasses and Probes; each once.
QStringList gameNames(const tob::GameData& game, const CraftData& craft, const QString& dataDir);
