#include "KeywordNames.h"

#include "CraftDialog.h"

#include <tob/GameData.h>

#include <QDir>
#include <QFile>
#include <QSet>

namespace {

using nlohmann::json;

class Names {
public:
    QStringList list;

    void add(const std::string& name) {
        const QString n = QString::fromStdString(name);
        if (!n.contains(' ') || seen_.contains(n)) return;   // one word is no longer than a keyword in it
        seen_.insert(n);
        list << n;
    }
    // The keys of an object.
    void keys(const json& o) {
        if (o.is_object())
            for (const auto& [key, value] : o.items()) add(key);
    }
    // Every "name" (or another field) in it, however deep.
    void named(const json& j, const char* field = "name") {
        if (j.is_object())
            if (const auto it = j.find(field); it != j.end() && it->is_string()) add(it->get_ref<const std::string&>());
        if (j.is_structured())
            for (const auto& v : j) named(v, field);
    }

private:
    QSet<QString> seen_;
};

const json& part(const json& j, const char* key) {
    static const json none;
    if (!j.is_object()) return none;
    const auto it = j.find(key);
    return it == j.end() ? none : *it;
}

}  // namespace

QStringList gameNames(const tob::GameData& game, const CraftData& craft, const QString& dataDir) {
    Names n;
    if (craft.gearTypes.is_object())
        for (const auto& type : craft.gearTypes) n.named(part(type, "bases"));
    n.keys(craft.legendaries);
    n.keys(game.skills);
    n.keys(craft.pactspirits);
    if (craft.pactspirits.is_object())
        for (const auto& p : craft.pactspirits) n.named(part(p, "nodes"));
    n.named(craft.fates);
    if (game.traits.is_array())
        for (const auto& t : game.traits) n.named(part(t, "nodes"));
    n.named(part(craft.slates, "pools"));
    if (game.boards.is_array())
        for (const auto& b : game.boards) n.named(part(b, "core_talents"));
    n.named(part(craft.followers, "letters"), "title");
    n.keys(part(craft.followers, "mods"));
    n.keys(part(game.minions, "skills"));
    n.keys(part(game.minions, "troops"));
    n.keys(game.moduleAffixes);
    QFile f(QDir(dataDir).filePath("json/netherrealm.json"));
    if (f.open(QIODevice::ReadOnly)) {
        const json maps = json::parse(f.readAll().toStdString(), nullptr, false);
        n.named(part(maps, "items"));
        n.named(part(maps, "planes"));
    }
    return n.list;
}
