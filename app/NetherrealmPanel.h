#pragma once

#include <QAbstractButton>
#include <QFrame>
#include <QIcon>
#include <QPixmap>

#include <functional>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;

// The theme's loss and gain colours, bright enough for the panel: it is dark on the light themes too.
QColor panelLoss();
QColor panelGain();

// The pieces of the Netherrealm tab's map panel, laid out as the game's (owner's screenshot, 2026-12-25): the Base Affix
// list with a diamond a line, dangerous ones amber or red, and the Probe and Compass slots down its side.

// One affix: its diamond, its text, what it alone does ("-30% damage"), and a cross to take it off while hovered.
class AffixRow : public QWidget {
    Q_OBJECT

public:
    // `danger`: 1 amber, 2 red.
    AffixRow(const QString& text, int danger, QWidget* parent = nullptr);
    // `effect`: rich text at the right; `faded`: it is not in the numbers.
    void setEffect(const QString& effect, bool faded, const QString& tip);

signals:
    void removed();

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QColor colour(const QColor& plain) const;

    int danger_;
    bool faded_ = false;
    QLabel* text_;
    QLabel* effect_;
    QAbstractButton* remove_;
};

// A Probe or Compass slot: a plus while empty, a padlock while locked. A click asks for one, a right click empties it.
class SlotTile : public QAbstractButton {
    Q_OBJECT

public:
    explicit SlotTile(const QString& kind, QWidget* parent = nullptr);
    void setItem(const QString& name, const QPixmap& picture, const QString& effect, const QString& tip);
    void setEmpty();
    void setLocked(const QString& why);   // nothing goes in, and why: a padlock; empty: open again
    QSize sizeHint() const override { return {54, 58}; }

signals:
    void emptied();

protected:
    void paintEvent(QPaintEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    QString kind_, name_, effect_;
    QPixmap picture_;
    bool locked_ = false;
};

// A searchable list that opens under a button and closes once something is picked.
class PickPopup : public QFrame {
    Q_OBJECT

public:
    struct Entry {
        QString name, detail;
        QIcon icon;
        bool blocked = false;   // it cannot be picked now: greyed
        QString key;            // what is taken, when it is shown in another language (empty: the name)
    };
    // `typed`: text that is no entry may be taken too (a map affix not seen yet).
    PickPopup(const QString& hint, const std::vector<Entry>& entries, bool typed, std::function<void(const QString&)> picked,
              QWidget* parent);
    void openAt(QWidget* anchor);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void filter(const QString& text);
    void take();

    QLineEdit* search_;
    QListWidget* list_;
    bool typed_;
    std::function<void(const QString&)> picked_;
};
