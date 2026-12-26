#include "UpgradeMoreCards.h"

#include "EngineWords.h"
#include "GameImages.h"
#include "Lang.h"
#include "Theme.h"
#include "UpgradesPage.h"

#include "tob/Talents.h"

#include <QBuffer>
#include <QGuiApplication>
#include <QPainter>

#include <algorithm>

namespace {

using Kind = UpgradeChange::Kind;

QString qs(const std::string& s) { return QString::fromStdString(s); }

QString line(const QColor& colour, const QString& name, const QString& text) {
    return QString("<span style='color:%1'>%2:</span> %3").arg(colour.name(), name, text.toHtmlEscaped());
}

const nlohmann::json* boardOf(const nlohmann::json& boards, const std::string& slug) {
    for (const auto& b : boards)
        if (b.value("slug", "") == slug) return &b;
    return nullptr;
}

QString inText(const QPixmap& picture) {
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    picture.toImage().save(&buffer, "PNG");
    const QSizeF size = picture.deviceIndependentSize();
    return QString("<img src='data:image/png;base64,%1' width='%2' height='%3'>").arg(QString::fromLatin1(png.toBase64())).arg(qRound(size.width())).arg(qRound(size.height()));
}

std::map<std::pair<int, int>, int> pointsOf(const nlohmann::json& panel) {
    std::map<std::pair<int, int>, int> out;
    for (const auto& n : panel.value("nodes", nlohmann::json::array())) out[{n[0].get<int>(), n[1].get<int>()}] += n[2].get<int>();
    return out;
}

void add(ItemCard& card, const std::vector<std::string>& lines, int section) {
    for (const std::string& l : lines) {
        ItemCard::Row row;
        row.text = lang::line(qs(l));
        row.section = section;
        card.rows.push_back(std::move(row));
    }
}

// Owner, 2026-12-25: one total for each mod, not a line for every node that gives it.
std::vector<std::string> summed(const std::vector<std::string>& lines) {
    QStringList texts;
    for (const std::string& l : lines) texts << qs(l);
    std::vector<std::string> out;
    for (const QString& l : PactEditor::summed(texts)) out.push_back(l.toStdString());
    return out;
}

void talentCard(ItemCard& card, const UpgradeOptions& options, const UpgradeChange& c, const nlohmann::json& boards) {
    const nlohmann::json now = options.build()["talents"][static_cast<std::size_t>(c.at)];
    const nlohmann::json* board = boardOf(boards, c.entry.value("board", ""));
    if (!board) return;
    card.name = lang::name(qs(board->value("name", "")));
    card.typeLine = UpgradesPage::tr("Talent page %1").arg(c.at + 1);
    const bool same = now.value("board", "") == c.entry.value("board", "");
    for (const auto& core : c.entry.value("core", nlohmann::json::array()))
        for (const auto& option : (*board)["core_talents"])
            if (option.value("name", "") == core.get<std::string>()) {
                ItemCard::Row name;
                name.text = lang::name(qs(core.get<std::string>()));
                name.textColor = theme::byId("game").gain;
                name.section = 1;
                card.rows.push_back(name);
                add(card, option.value("mods", std::vector<std::string>()), 1);
            }
    card.notes << inText(talentTree(c.entry, same ? &now : nullptr, *board, qGuiApp->devicePixelRatio()));
    const theme::Tokens& t = theme::byId("game");
    if (same)
        card.notes << QString("<span style='color:%1'>%3</span> &nbsp; <span style='color:%2'>%4</span>")
                          .arg(t.gain.name(), t.loss.name(), UpgradesPage::tr("Green: more points"), UpgradesPage::tr("Red: fewer points"));
    else
        card.notes << line(t.loss, UpgradesPage::tr("Replaces"), enginewords::shown(c.from));
}

}  // namespace

QPixmap talentTree(const nlohmann::json& panel, const nlohmann::json* was, const nlohmann::json& board, qreal ratio) {
    constexpr int kCell = 40, kNode = 30;   // seven fill the card's width
    QPixmap out(QSizeF(tob::kTalentCols * kCell * ratio, tob::kTalentRows * kCell * ratio).toSize());
    out.setDevicePixelRatio(ratio);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const theme::Tokens& t = theme::byId("game");
    const auto centre = [](int col, int row) { return QPointF(col * kCell + kCell / 2.0, row * kCell + kNode / 2.0 + 1); };
    p.setPen(QPen(t.border, 2));
    for (const auto& l : board.value("links", nlohmann::json::array()))
        p.drawLine(centre(l["from"][0], l["from"][1]), centre(l["to"][0], l["to"][1]));
    const auto now = pointsOf(panel), before = was ? pointsOf(*was) : std::map<std::pair<int, int>, int>{};
    const auto at = [](const auto& points, std::pair<int, int> cell) {
        const auto it = points.find(cell);
        return it == points.end() ? 0 : it->second;
    };
    QFont small = p.font();
    small.setPixelSize(10);
    p.setFont(small);
    for (int c = 0; c < tob::kTalentCols; ++c)
        for (int r = 0; r < tob::kTalentRows; ++r) {
            const auto source = tob::inverseSource(panel, {c, r}).value_or(tob::Cell{c, r});
            const auto node = std::ranges::find_if(board["nodes"], [&](const auto& n) { return n["col"] == source.first && n["row"] == source.second; });
            const bool prism = tob::prismSlot(panel) == tob::Cell{c, r}, inverse = tob::inverseSlot(panel) == tob::Cell{c, r};
            if (node == board["nodes"].end() && !prism && !inverse) continue;
            const int points = at(now, {c, r}), had = at(before, {c, r});
            const QRectF box(centre(c, r) - QPointF(kNode / 2.0, kNode / 2.0), QSizeF(kNode, kNode));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(20, 18, 24));
            p.drawEllipse(box);
            p.setOpacity(points > 0 || prism || inverse ? 1.0 : 0.35);
            const QPixmap picture = prism ? prismImage(panel["prism"].value("name", "")) : inverse ? prismImage("Inverse Image")
                                          : talentImage(board.value("slug", ""), source.first, source.second);
            p.drawPixmap(box.adjusted(2, 2, -2, -2), picture, picture.rect());
            if (picture.isNull()) {
                p.setPen(QColor("#d8d2c8"));
                p.drawText(box, Qt::AlignCenter, prism ? "Prism" : inverse ? "Image" : "");
            }
            p.setOpacity(1.0);
            p.setBrush(Qt::NoBrush);
            const bool more = was && points > had, fewer = was && points < had;
            p.setPen(QPen(more ? t.gain : fewer ? t.loss : points > 0 ? QColor(214, 176, 98) : t.border, more || fewer ? 3 : 1.5));
            p.drawEllipse(box);
            if (prism || inverse || (points == 0 && had == 0)) continue;
            p.setPen(more ? t.gain : fewer ? t.loss : QColor("#d8d2c8"));
            p.drawText(QRectF(box.left() - 6, box.bottom(), box.width() + 12, 11), Qt::AlignCenter, more || fewer ? QString("%1 → %2").arg(had).arg(points) : QString::number(points));
        }
    return out;
}

QPixmap upgradePicture(const UpgradeOptions& options, const UpgradeChange& c) {
    switch (c.kind) {
    case Kind::Memory: return memoryImage(options.build()["hero_memories"][static_cast<std::size_t>(c.skill)].value("name", ""));
    case Kind::Pact: return pactspiritImage(c.entry.get<std::string>());
    case Kind::Fate: return fateImage(c.entry.value("name", ""));
    case Kind::Talents: return boardImage(c.entry.value("board", ""));
    case Kind::Core: return coreTalentImage(options.build()["talents"][static_cast<std::size_t>(c.at)].value("board", ""), c.entry.get<std::string>());
    default: return {};
    }
}

ItemCard upgradeCard(const UpgradeOptions& options, const std::vector<int>& which, std::size_t k, const nlohmann::json& boards) {
    const auto change = [&](int o) -> const UpgradeChange& { return options.changes()[static_cast<std::size_t>(o)]; };
    const UpgradeChange& c = change(which[k]);
    const theme::Tokens& t = theme::byId("game");
    ItemCard card;
    card.rarity = "crafted";
    card.name = enginewords::shown(c.title);
    card.typeLine = enginewords::shown(c.place);
    card.translated = true;
    card.picture = upgradePicture(options, c);
    if (c.kind == Kind::Talents) {
        talentCard(card, options, c, boards);
        return card;
    }
    if (c.kind == Kind::Memory) {
        const auto build = options.with(which);
        const std::size_t slot = static_cast<std::size_t>(c.skill);
        if (!build) return card;
        const nlohmann::json& memory = (*build)["hero_memories"][slot];
        card.name = lang::name(qs(memory.value("name", "")));
        card.typeLine = c.skill == 3 ? UpgradesPage::tr("Base Trait slot") : QString();
        add(card, memory.value("lines", std::vector<std::string>()), 1);
        for (int o : which)
            if (const UpgradeChange& other = change(o); other.kind == Kind::Memory && other.skill == c.skill) {
                card.notes << line(t.gain, UpgradesPage::tr("New"), enginewords::shown(other.title));
                if (!other.from.isEmpty()) card.notes << line(t.loss, UpgradesPage::tr("Gone"), enginewords::shown(other.from));
            }
        return card;
    }
    if (const auto build = c.kind == Kind::Pact ? options.with(which) : std::nullopt)   // with the Fates that stay on it
        add(card, summed((*build)["pactspirits"][static_cast<std::size_t>(c.at)].value("lines", std::vector<std::string>())), 1);
    else
        add(card, c.lines, 1);
    if (!c.from.isEmpty()) card.notes << line(t.loss, UpgradesPage::tr("Replaces"), enginewords::shown(c.from));
    return card;
}
