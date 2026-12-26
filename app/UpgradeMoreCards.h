#pragma once

#include "GearView.h"
#include "UpgradeOptions.h"

// The picture and the hover card of a change to a memory, a Pactspirit, a Fate or a talent page (the Upgrades tab), in the item
// card's style. `which`: the whole set, `k` the change in it. A memory's card shows all the set does to it; a talent page's its
// tree, with the new points ringed green and the ones taken away red.
QPixmap upgradePicture(const UpgradeOptions& options, const UpgradeChange& change);
ItemCard upgradeCard(const UpgradeOptions& options, const std::vector<int>& which, std::size_t k, const nlohmann::json& boards);

// A page's talents with their points; `was`: the page before, null for another panel.
QPixmap talentTree(const nlohmann::json& panel, const nlohmann::json* was, const nlohmann::json& board, qreal ratio);
