#pragma once

#include <QFrame>
#include <QStringList>

#include <functional>
#include <vector>

class QLabel;
class QScrollArea;
class QVBoxLayout;

// The Main tab's figures (the DPS headline, the DPS rows, the defences): one box of rows, each row a name on the left and
// its value on the right in a box of its own, with the App style's corners (owner, 2026-12-06: the left panes follow
// Soft and Square as the rest; a text browser's table cells could only be square). Names, values and notes are rich
// text; the colours are the theme's.
class StatRows : public QFrame {
public:
    explicit StatRows(QWidget* parent = nullptr);

    void clear();
    // Writes the rows again: what is added between the two goes into the rows already there while they are alike (making
    // the labels anew took most of a recalculation's drawing, 2026-12-23), and what is left over is removed.
    void begin();
    void end();
    // The rows in the muted colour: figures of the build before its last edits.
    void setDimmed(bool dimmed);
    // A paragraph of rich text (a caption, the headline figure, a note); setHtml clears first.
    void addNote(const QString& html);
    void setHtml(const QString& html);
    std::function<void(const QString& href)> onLink;   // a link in a note was clicked
    // A row: name and value (shown bold).
    void addRow(const QString& name, const QString& value);
    // A table: a muted header row, then rows in boxes; the first column left, the others right, the second bold.
    void addGrid(const QStringList& header, const std::vector<QStringList>& rows);

    // A scroll area showing rows (for a list that can outgrow its place).
    static QScrollArea* scrolling(QWidget* rows);

private:
    void restyle();
    void put(QWidget* w, const QStringList& texts, const QString& kind);   // the next row, in place of what was there
    // The next row there is of that kind and size: its labels take `texts` and nothing needs making.
    bool reuse(const QStringList& texts, const QString& kind);
    void cut();   // removes the rows from next_ on

    struct Row {
        QWidget* widget;
        QString kind;                  // what it is: only the same kind is written over
        std::vector<QLabel*> labels;   // in the order of the texts
        QStringList texts;
    };
    std::vector<Row> rows_;
    std::size_t next_ = 0;
    bool dimmed_ = false;
    QVBoxLayout* layout_;
};
