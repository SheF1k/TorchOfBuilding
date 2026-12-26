#pragma once
// The game's keywords (owner, 2026-12-25): a word such as "Defense" or a core talent's name is cyan and underlined in item
// text and hover cards, and pointing at it opens a small card with its meaning, whose own keywords open cards in turn.
// The texts are tlidb's hover cards (keywords.json, keystones.json) and the core talents' own lines; a word with no
// sourced text stays plain.
//
// A hover card goes as the pointer leaves what it is for, so its keywords are out of reach: while Ctrl is held the card
// stays where it is and takes the mouse (holdable). Letting go, clicking anywhere else or pressing any other key ends it, and
// that click or key does what it always does; Ctrl then holds nothing until it is pressed anew (Ctrl-clicks that pick items
// in the inventory).
#include <QColor>
#include <QFont>
#include <QLabel>
#include <QString>
#include <QStringList>
#include <QTextLayout>

#include <memory>
#include <vector>

namespace keywords {

struct Word {
    QString title;
    QStringList lines;
};

// Reads the glossary from the data folder's json; until then (or without it) no word is a keyword.
// names: the game's named things (gameNames): a keyword that is only part of one, as in the base "Eternal Sleep Ice Ring",
// stays plain wherever that name stands (owner, 2026-12-25).
void load(const QString& dataDir, const QStringList& names = {});
// All of them, for the checks.
std::vector<const Word*> all();
const Word* named(const QString& title);
// A core talent (or a Blending Ritual named after one) by its name: some share it with a plain keyword ("Affliction").
const Word* core(const QString& name);

struct Hit {
    int start = 0;
    int length = 0;
    const Word* word = nullptr;
};
// The keywords in a plain text, the longest wording first ("Block Ratio Upper Limit", not "Block Ratio" in it); a core
// talent's name counts in brackets, as mods write it ("[Bunch] ...").
const std::vector<Hit>& find(const QString& text);
// The text escaped as rich text with its keywords as links, for a Label that shows rich text.
// textColour: the text's own, for the shade of the links.
QString html(const QString& text, const QColor& textColour = Qt::white);

// Plain text laid out in a width as QLabel lays it out, with its keywords marked: what Label and the painted rows of the
// crafting boards share.
class Text {
public:
    // whole: the text is this one keyword, whatever find() says; except: these stay plain (Label::setExcept).
    void set(const QString& text, const QFont& font, double width, const QColor& colour, Qt::Alignment align = Qt::AlignLeft,
             const Word* whole = nullptr, const std::vector<const Word*>& except = {});
    double height() const { return height_; }
    // Draws it in the painter's pen, in the rect by align's vertical part.
    void draw(QPainter& p, const QRectF& rect, Qt::Alignment align);
    // The keyword at a point of the widget it was drawn on, and where it stands.
    const Word* at(const QPointF& pos, QRect* where = nullptr) const;

private:
    std::unique_ptr<QTextLayout> layout_;
    std::vector<Hit> hits_;
    QPointF origin_;
    double height_ = 0.0;
    QString key_;
};

// A label whose keywords show and open their cards. Its text() is the plain text as given; with rich text, the text from
// html().
class Label : public QLabel {
public:
    explicit Label(const QString& text = {}, QWidget* parent = nullptr);
    void setWhole(const Word* word);   // the whole text is one keyword (a Blending Ritual's name)
    // These are plain here: a keyword card's own, and those of the cards it was opened from, so cards never open in circles.
    void setExcept(std::vector<const Word*> words);
    void setName();                    // the text is a name or title: no word of it is a keyword
    bool hasKeywords() const;
    bool overKeyword() const { return over_; }   // the pointer is on one
    // Where its keyword of this title stands (null rect: none), for the checks.
    QRect keywordRect(const QString& title) const;

protected:
    void paintEvent(QPaintEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;

private:
    bool plain() const;
    QRectF textRect() const;
    void layOut() const;
    const Word* whole_ = nullptr;
    std::vector<const Word*> except_;
    bool name_ = false;
    bool over_ = false;
    mutable Text text_;
};

// The keyword under the pointer on `source` (nullptr: none), at `where` in global coordinates: opens or closes its card.
void point(QWidget* source, const Word* word, const QRect& where = {});

// Makes a hover card window one that Ctrl holds. Call it once, before the card is first shown.
void holdable(QWidget* card);
bool held(const QWidget* card);
// Where a card of `size` goes: `at`, but a held card stays where it is (its DPS lines may come meanwhile).
QPoint place(const QWidget* card, const QPoint& at, const QSize& size);

// The open keyword cards, the first opened first; for the checks.
std::vector<QWidget*> openCards();

}  // namespace keywords
