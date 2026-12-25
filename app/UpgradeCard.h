#pragma once

#include <QFrame>
#include <QPixmap>
#include <QString>

#include <vector>

class QLabel;
class QVBoxLayout;

// One line of text, cut with "..." when there is no room; then the tooltip has all of it.
QLabel* elidedLabel(const QString& text);

// One set of the Upgrades tab. Closed, it is two lines: the gain, the cost and what changes; open, each change has a row
// with its picture (owner, 2026-12-25: less text, easier to read). A click on it opens and closes it.
class UpgradeCard : public QFrame {
    Q_OBJECT

public:
    struct Change {
        bool forRules = false;    // it is there for a rule, not for DPS
        QPixmap picture;
        QString title;        // what comes in
        QString detail;       // a legendary's random lines
        QString under;        // "Ring 1 suffix · Replaces ..."
        QString gain;         // on its own: "+15.1%", empty in a set of one
        double alone = 0.0;
        QString gainTip;
        bool needsRest = false;   // it adds nothing on its own
        QString craft;        // rich text: what its tries take
        QString cost;         // "~160 FE", "No price", empty without crafting cost
    };
    struct Content {
        QString gain, dps;    // "+32.9%", "5.253T DPS"
        QString cost, costTip;       // rich text for the head, empty without crafting cost
        QString materials;           // rich text, all tries together
        QString losses;              // "Max Life -10%"
        std::vector<Change> changes;
        bool stale = false;
    };
    UpgradeCard(const Content& content, QWidget* parent = nullptr);
    void setOpen(bool open);
    bool isOpen() const { return open_; }

signals:
    void applied();
    void toggled(bool open);
    void hovered(int change, const QRect& anchor);   // its picture or text, `anchor` this card at its height (global)
    void left();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QWidget* head(const Content& content);
    QWidget* summary(const Content& content);   // the closed card's second line
    QWidget* rows(const Content& content);
    QWidget* row(const Change& change, int index);
    QWidget* hoverArea(QWidget* area, int index);   // `area`, telling hovered and left
    QLabel* picture(const Change& change, int size) const;

    QLabel* arrow_;
    QWidget* summary_;
    QWidget* rows_;
    bool open_ = false;
};
