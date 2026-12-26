#pragma once

#include <QColor>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

class QObject;

// The app's one style source (owner, 2026-12-06: one consistent, rounded look, and themes to pick from). A theme is a
// set of tokens; theme::apply turns the chosen one into the app's palette and its style sheet, and the pages, panels,
// dialogs and hover cards read their colours here instead of writing their own. The game-art boards (the Hero page,
// Talents, Slates, Pactspirits and Follower boards, which copy the game) keep their own colours in every theme (owner,
// 2026-12-06); their hover cards follow the theme.
//
// Shapes are the App style (Settings > Theme, owner 2026-12-06), apart from the colour theme: Soft (the default) has
// corners of radius() on cards, panels, hover cards and boxes, radiusSmall() on buttons, inputs, drop-downs, tabs and
// list rows, and pills (height / 2) on chips; Square has sharp corners everywhere. Both: 1 px borders (2 px only for a
// chosen or rarity frame). Round orbs and portraits stay round in both.
namespace theme {

enum class Shape { Soft, Square };

inline constexpr int kBorder = 1;
inline constexpr int kSpace = 8;   // the spacing step: 4, 8, 12

Shape shape();
int radius();                // cards, panels, hover cards, tooltips, group boxes: 6 Soft, 0 Square
int radiusSmall();           // buttons, inputs, drop-downs, tabs, list rows, scroll handles: 4 Soft, 0 Square
int pill(int height);        // chips and tags: height / 2 Soft, 0 Square
QString shapeId(Shape s);    // "soft", "square": saved in the settings ("appStyle")
QString shapeName(Shape s);  // the Settings window's text

struct Tokens {
    QString id;     // saved in the settings ("theme")
    QString name;   // the Settings window's text
    bool dark = true;

    // The app around the boards.
    QColor window;      // the window and pages
    QColor panel;       // a raised box on the window: group boxes, the DPS strip, Config's boxes, the Summary's sections
    QColor panelTop;    // the top of a panel's gradient
    QColor base;        // inputs, lists, tables, text boxes
    QColor paper;       // the Notes box: its five text colours are fixed, so on Light it stays a lighter grey
    QColor alternate;   // alternate rows, buttons
    QColor buttonHover;
    QColor border;
    QColor borderStrong;   // hovered inputs and buttons
    QColor text;
    QColor textStrong;     // values, numbers that matter
    QColor muted;          // notes, hints, labels of values
    QColor highlight;      // selection, focus, hover outline
    QColor highlightText;
    // Buttons, what is chosen, the selected tab and the toolbar's hover; left unset, a theme takes its plain colours
    // (alternate, text, a highlight tint, the window) for them. Game sets them: silver buttons, gold for what is chosen.
    QColor buttonTop, buttonBottom, buttonText;
    QColor chosen, chosenText;
    QColor tabSelected, tabSelectedText;
    QColor barHover;
    QColor link;
    QColor gold;           // chosen segments and the Config tab's headings (the game's gold)
    QColor heading;        // section titles (unset = gold; Game: white, as in game)
    QColor tick;           // a ticked box's fill and its chip's label (unset = gold; Game: white)
    QColor goldText;       // text on a gold fill

    // Colours that carry meaning: each reads on this theme's window and its cards (contrast 3 or more; the window
    // check measures them).
    QColor error;
    QColor check;   // "check this again" (CheckColour.h): the amber, darker on Light's grey window
    QColor gain;
    QColor loss;

    // Hover cards and tooltips: game-tooltip dark in every theme (rarity and tag colours are made for a dark card).
    QColor cardTop;
    QColor cardBottom;
    QColor cardBorder;
    QColor cardText;
    QColor cardMuted;
    QColor cardHeading;
    QColor cardRule;
};

const std::vector<Tokens>& all();
const Tokens& current();
const Tokens& byId(const QString& id);

// The saved choices: the theme ("theme"; an older "darkMode" setting means Dark or Light), on a fresh install Game; the App style
// ("appStyle"), the default Soft.
QString saved();
void save(const QString& id);
Shape savedShape();
void saveShape(Shape s);

// Makes the theme and App style the app's: palette, style sheet, and current() / radius() for the pages, then runs
// every onChange.
void apply(const QString& id, Shape shape);

// Runs restyle now and again after each apply while owner lives: for a page or card that builds its own style sheet
// from the tokens.
void onChange(QObject* owner, std::function<void()> restyle);

// The app-wide style sheet built from the tokens and the shape.
QString styleSheet(const Tokens& t, Shape shape);

// "#rrggbb", or "rgba(r, g, b, a)" for a colour with alpha: for style sheets and rich text.
QString css(const QColor& c);
// The colour with alpha a (0-255), as css().
QString css(const QColor& c, int alpha);

// A hover card's frame: the rounded box with the theme's card gradient, an accent border (a rarity or a skill colour;
// the card border when invalid) and the accent's tint at the top. selector is the card's "#objectName".
QString cardFrame(const QString& selector, const QColor& accent = QColor(), int border = kBorder);

// c, darkened or lightened just enough to read (contrast 3) on bg: rarity and tag colours shown on a light window.
QColor readable(const QColor& c, const QColor& bg, double contrast = 3.0);
// A button whose name is in its own colour (talent classes, gods, a remove button): the dark base fill, a border of
// that colour and its tint when ticked, since silver buttons (Game) leave coloured names unreadable (owner, 2026-12-07).
// selector: the rule's selector, e.g. "QPushButton" or "QPushButton#danger".
QString colouredButton(const QColor& c, const QString& selector = "QPushButton");
// WCAG contrast of two colours (1 to 21).
double contrast(const QColor& a, const QColor& b);

// DPS change colours: gain, loss, or the muted grey for none.
inline QString changeColour(double change) {
    const Tokens& t = current();
    if (!(change > 1e-9) && !(change < -1e-9)) return t.muted.name();
    return change > 0 ? t.gain.name() : t.loss.name();
}

}  // namespace theme
