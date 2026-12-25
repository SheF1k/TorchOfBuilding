// The Crafter self-check's area "keywords": the glossary, a keyword's card, the cards of the keywords in it, and a hover
// card held with Ctrl (Keywords.h).
#include "craft_selftest.h"

#include "CraftBoard.h"
#include "GearView.h"
#include "KeywordNames.h"
#include "Keywords.h"
#include "SkillCard.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <iostream>

namespace {

bool hits(const QString& text, const QStringList& titles) {
    QStringList got;
    for (const keywords::Hit& h : keywords::find(text)) got << h.word->title;
    if (got != titles) std::cout << "       got: " << got.join(", ").toStdString() << std::endl;
    return got == titles;
}

bool says(const keywords::Word* word, const QStringList& lines) {
    if (word && word->lines != lines) std::cout << "       got: " << word->lines.join(" / ").toStdString() << std::endl;
    return word && word->lines == lines;
}

void checkGlossary() {
    const auto all = keywords::all();
    check(all.size() > 400 && std::all_of(all.begin(), all.end(), [](const keywords::Word* w) { return !w->title.isEmpty(); }),
          "the glossary is read, every keyword with a name");
    // As the owner's in-game screenshots show them (2026-12-25).
    check(says(keywords::named("Defense"), {"The sum of Armor, Evasion, and Energy Shield"}), "Defense says what the game's card says");
    check(says(keywords::named("Elemental"), {"Fire, Cold, and Lightning"}), "Elemental says what the game's card says");
    check(says(keywords::named("Absolve My Sin"), {"+10% Block Ratio and Block Ratio Upper Limit",
                                                   "-1% additional Damage Over Time taken for every +2% Block Ratio owned"}),
          "Absolve My Sin says what the game's card says");
    check(says(keywords::core("Bunch"), {"+1 to Max Focus Blessing Stacks", "+3% additional Spell Damage per stack of Focus Blessing owned"}),
          "the core talent Bunch has its lines, in tlidb's words");
    check(hits("+15% Defense", {"Defense"}) && hits("+4% Elemental Resistance", {"Elemental"}) && hits("+20% Block Ratio", {"Block Ratio"}) &&
              hits("Silent Avowal:Absolve My Sin", {"Absolve My Sin"}),
          "the screenshots' lines show their keywords");
    check(hits("+10% Block Ratio and Block Ratio Upper Limit", {"Block Ratio", "Block Ratio Upper Limit"}), "the longest wording wins");
    check(hits("[Bunch] Max Life +1", {"Bunch"}) && hits("A Bunch of Defenses", {}), "a core talent counts in brackets only, and no part of a word");
    check(hits("+52 Intelligence", {}) && hits("+10% damage against enemies", {}), "ordinary words stay plain");
    const QString rich = keywords::html("<b> Defense");
    check(rich.startsWith("&lt;b&gt; <a href=\"kw:") && rich.endsWith(">Defense</a>"), "rich text escapes the line and links its keyword");
}

void key(QWidget& w, QEvent::Type type, int k) {
    QKeyEvent e(type, k, type == QEvent::KeyPress ? Qt::ControlModifier : Qt::NoModifier);
    QCoreApplication::sendEvent(&w, &e);
}

void mouse(QWidget* w, QEvent::Type type, const QPoint& at, bool ctrl) {
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent e(type, at, w->mapToGlobal(at), button, button, ctrl ? Qt::ControlModifier : Qt::NoModifier);
    QCoreApplication::sendEvent(w, &e);
}

void leave(QWidget* w) {
    QEvent e(QEvent::Leave);
    QCoreApplication::sendEvent(w, &e);
}

keywords::Label* labelWith(const QWidget* card, const QString& title) {
    for (QLabel* l : card->findChildren<QLabel*>())
        if (auto* k = dynamic_cast<keywords::Label*>(l); k && !k->keywordRect(title).isNull()) return k;
    return nullptr;
}

// Points at a keyword on a card; false when the card has none of that title.
bool pointAt(const QWidget* card, const QString& title, bool ctrl) {
    keywords::Label* l = labelWith(card, title);
    if (l) mouse(l, QEvent::MouseMove, l->keywordRect(title).center(), ctrl);
    return l;
}

QStringList openTitles() {
    QStringList out;
    for (const QWidget* w : keywords::openCards())
        if (const auto labels = w->findChildren<QLabel*>(); w->isVisible() && !labels.isEmpty()) out << labels.first()->text();
    return out;
}

bool onScreen(const QWidget* w) { return w->screen()->availableGeometry().contains(w->frameGeometry()); }

void checkPageKeyword() {
    keywords::Label line("+15% Defense");
    line.resize(200, 24);
    line.show();
    check(pointAt(&line, "Defense", false) || !line.keywordRect("Defense").isNull(), "a line of item text marks its keyword");
    mouse(&line, QEvent::MouseMove, line.keywordRect("Defense").center(), false);
    check(openTitles() == QStringList{"Defense"}, "pointing at a keyword opens its card");
    mouse(&line, QEvent::MouseMove, QPoint(2, 12), false);
    check(openTitles().isEmpty(), "pointing beside it closes the card");
    mouse(&line, QEvent::MouseMove, line.keywordRect("Defense").center(), false);
    leave(&line);
    check(openTitles().isEmpty(), "leaving the line closes the card");
    keywords::Label plain("+15% Defense");
    QLabel usual("+15% Defense");
    for (QLabel* l : {static_cast<QLabel*>(&plain), &usual}) l->setWordWrap(true), l->setText("+15% Defense and a line long enough to wrap onto more rows");
    check(plain.heightForWidth(120) == usual.heightForWidth(120), "a keyword line takes the room a plain one does");
}

// The crafting boards' rows paint their text: a keyword there opens its card too, and a click still picks the row.
void checkPaintedRow() {
    PickRow row;
    row.setContent("+(15-20)% Defense", "T1", QColor("#e0a040"), true);
    row.resize(400, row.heightForWidth(400));
    row.show();
    row.grab();
    int clicks = 0;
    QObject::connect(&row, &PickRow::clicked, [&clicks] { ++clicks; });
    QPoint found;
    for (int x = 0; x < row.width() && openTitles().isEmpty(); x += 4) mouse(&row, QEvent::MouseMove, found = QPoint(x, row.height() / 2), false);
    check(openTitles() == QStringList{"Defense"}, "a crafting row's keyword opens its card");
    mouse(&row, QEvent::MouseButtonPress, found, false);
    leave(&row);
    check(clicks == 1 && openTitles().isEmpty(), "a click on the keyword picks the row, and leaving closes the card");
}

// A tile whose card goes as the pointer leaves, as on every board.
class Tile : public QPushButton {
public:
    ItemCardPopup* card = nullptr;

protected:
    void leaveEvent(QEvent* e) override {
        QPushButton::leaveEvent(e);
        card->hide();
    }
};

ItemCard voraxCard() {
    ItemCard card;
    card.name = "Vorax Limb: Chest";
    card.rarity = "vorax";
    card.rows.push_back({"+20% Block Ratio", QColor("#e05050")});
    card.rows.push_back({"Silent Avowal:Absolve My Sin", QColor("#f0902c")});
    ItemCard::Row ritual;
    ritual.text = "Bunch";
    ritual.ritual = true;
    card.rows.push_back(ritual);
    return card;
}

void checkHeldCard() {
    QWidget window;
    Tile tile;
    tile.setParent(&window);
    tile.setGeometry(10, 10, 90, 120);
    int clicks = 0;
    QObject::connect(&tile, &QPushButton::clicked, [&clicks] { ++clicks; });
    window.resize(300, 300);
    window.show();
    ItemCardPopup popup(&window);
    tile.card = &popup;
    auto show = [&] { popup.showCard(voraxCard(), QRect(tile.mapToGlobal(QPoint(0, 0)), tile.size())); };
    show();
    leave(&tile);
    check(!popup.isVisible(), "without Ctrl a hover card goes as the pointer leaves");
    show();
    const QPoint before = popup.pos();
    key(window, QEvent::KeyPress, Qt::Key_Control);
    leave(&tile);
    check(popup.isVisible() && keywords::held(&popup), "Ctrl keeps the card up as the pointer leaves");
    show();   // its DPS came
    check(popup.isVisible() && popup.pos() == before, "a held card stays in place when it is filled again");
    check(pointAt(&popup, "Bunch", true) && openTitles() == QStringList{"Bunch"}, "a Blending Ritual's name opens its core talent's card");
    check(pointAt(&popup, "Absolve My Sin", true) && openTitles() == QStringList{"Absolve My Sin"}, "another keyword of the card takes its place");
    const auto open = keywords::openCards();
    check(!open.empty() && pointAt(open.front(), "Block Ratio Upper Limit", true) &&
              openTitles() == QStringList{"Absolve My Sin", "Block Ratio Upper Limit"},
          "a keyword in a keyword's card opens a card of its own");
    bool clear = true;
    for (const QWidget* w : keywords::openCards()) clear = clear && onScreen(w);
    check(clear && onScreen(&popup), "every open card is on the screen");
    key(window, QEvent::KeyRelease, Qt::Key_Control);
    check(openTitles().isEmpty() && !popup.isVisible() && !keywords::held(&popup), "letting go closes the card and its keywords' cards");

    // What the click does under a held card.
    show();
    key(window, QEvent::KeyPress, Qt::Key_Control);
    mouse(&tile, QEvent::MouseButtonPress, QPoint(20, 20), true);
    mouse(&tile, QEvent::MouseButtonRelease, QPoint(20, 20), true);
    check(clicks == 1 && !keywords::held(&popup), "a click on the board ends the hold and clicks as ever");
    QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Control, Qt::ControlModifier, QString(), true);
    QCoreApplication::sendEvent(&window, &repeat);
    check(!keywords::held(&popup), "Ctrl kept down after a click holds nothing: the next Ctrl-click finds its tile");
    key(window, QEvent::KeyRelease, Qt::Key_Control);
    key(window, QEvent::KeyPress, Qt::Key_Control);
    leave(&tile);
    mouse(popup.findChildren<QLabel*>().first(), QEvent::MouseButtonPress, QPoint(2, 2), true);
    check(!popup.isVisible() && !keywords::held(&popup), "a click on the card's plain part puts it away");
    key(window, QEvent::KeyRelease, Qt::Key_Control);
    show();
    key(window, QEvent::KeyPress, Qt::Key_Control);
    key(window, QEvent::KeyPress, Qt::Key_Z);
    check(!keywords::held(&popup), "a Ctrl shortcut ends the hold");
    key(window, QEvent::KeyRelease, Qt::Key_Control);
    ItemCard bare;
    bare.name = "Plain";
    bare.rows.push_back({"+52 Intelligence", QColor("#e05050")});
    popup.showCard(bare, QRect(tile.mapToGlobal(QPoint(0, 0)), tile.size()));
    key(window, QEvent::KeyPress, Qt::Key_Control);
    check(!keywords::held(&popup), "a card without keywords is not held");
    key(window, QEvent::KeyRelease, Qt::Key_Control);
}

// A keyword that is only part of a thing's name is none there (owner, 2026-12-25: the base "Eternal Sleep Ice Ring").
void checkNames(const Selftest& self) {
    const QString folder = QString::fromStdString(self.dataDir.string());
    const QStringList names = gameNames(self.game, self.data, folder);
    keywords::load(folder);   // without the names: which of them hold a keyword
    QStringList holding;
    for (const QString& n : names)
        if (const auto& found = keywords::find(n); !found.empty() && found.front().length < n.size()) holding << n;
    keywords::load(folder, names);
    QStringList wrong;
    for (const QString& n : holding)
        if (n != "Elemental Resistance" && !keywords::find(n).empty()) wrong << n;
    if (!wrong.isEmpty()) std::cout << "       with a keyword: " << wrong.join(", ").toStdString() << std::endl;
    check(holding.size() > 250 && holding.contains("Eternal Sleep Ice Ring") && wrong.isEmpty(),
          "the " + std::to_string(holding.size()) + " names that contain a keyword stay plain");
    check(hits("they enter Eternal Sleep for 2s", {"Eternal Sleep"}) && hits("Eternal Sleep", {"Eternal Sleep"}),
          "Eternal Sleep is a keyword where it is meant");
    check(hits("Dance Step: Eternal Sleep", {"Dance Step: Eternal Sleep"}), "a keyword that contains another stays one");
    check(hits("+4% Elemental Resistance", {"Elemental"}) && hits("Supports Shadow Shot. +10% Defense", {"Defense"}),
          "a name in a line is passed over, the line's own keywords are not");

    ItemCard ring;
    ring.name = "Eternal Sleep Ice Ring";
    ring.rows.push_back({"Enemies enter Eternal Sleep for 2s", QColor("#e05050")});
    ItemCardPopup popup(nullptr);
    popup.showCard(ring, QRect(300, 300, 90, 120));
    const auto* line = labelWith(&popup, "Eternal Sleep");
    check(line && line->text() == ring.rows[0].text, "on the ring's card the affix line has the keyword and the name has not");
    popup.hide();
    // A name that is a keyword whole is still the card's title.
    SkillCard::showFor(self.game.skill("Blind"), "Blind", 20, {}, QRect(300, 300, 40, 40));
    bool title = false, linked = false;
    for (QLabel* l : SkillCard::instance()->findChildren<QLabel*>())
        if (const auto* k = dynamic_cast<const keywords::Label*>(l); k && k->text() == "Blind") title = true, linked = linked || k->hasKeywords();
    check(!keywords::find("Blind").empty() && title && !linked, "a skill card's title is no keyword");
    SkillCard::hideNow();
}

// Cards opened from cards: none shows a keyword whose card is open above it, so they cannot go in circles (owner,
// 2026-12-25: Ailment, Trauma, Ailment, Ignite ...).
void checkNoCircles() {
    QWidget window;
    window.show();
    ItemCard gloves;
    gloves.name = "Thunder Manipulator";
    gloves.rows.push_back({"Inflicts 4 additional stack(s) of Numbed", QColor("#e05050")});
    ItemCardPopup popup(&window);
    popup.showCard(gloves, QRect(300, 300, 90, 120));
    key(window, QEvent::KeyPress, Qt::Key_Control);
    const QStringList path{"Numbed", "Elemental Ailment", "Frostbite", "Ailment", "Trauma"};
    const QWidget* card = &popup;
    bool opened = true, plain = true;
    for (const QString& title : path) {
        opened = opened && pointAt(card, title, true);
        if (!opened) break;
        card = keywords::openCards().back();
        for (const QString& above : openTitles())
            if (above != "Frostbite") plain = plain && !labelWith(card, above);   // Frostbite Rating has another card of that title
    }
    check(opened && openTitles() == path, "the owner's chain of cards opens");
    check(plain, "no card marks a keyword that is open above it");
    check(!pointAt(card, "Ailment", true) && openTitles() == path, "Trauma's card does not open Ailment again");
    check(pointAt(keywords::openCards()[1], "Ignite", true) && openTitles() == QStringList{"Numbed", "Elemental Ailment", "Ignite"},
          "another keyword of a card above takes the place of what it had opened");
    key(window, QEvent::KeyRelease, Qt::Key_Control);
    check(openTitles().isEmpty(), "and all go with Ctrl");
}

void checkSkillCard(const Selftest& self) {
    // Rich text: the skill cards' lines.
    const nlohmann::json* card = self.game.skill("Berserking Blade");
    SkillCard::showFor(card, "Berserking Blade", 20, {}, QRect(300, 300, 40, 40));
    bool link = false;
    for (QLabel* l : SkillCard::instance()->findChildren<QLabel*>()) link = link || l->text().contains("href=\"kw:");
    check(card && link, "a skill card's lines link their keywords");
    SkillCard::hideNow();
}

}  // namespace

void selftestKeywords(const Selftest& self) {
    checkGlossary();
    checkPageKeyword();
    checkPaintedRow();
    checkHeldCard();
    checkNames(self);
    checkNoCircles();
    checkSkillCard(self);
}
