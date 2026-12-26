#pragma once

#include <QScrollArea>
#include <QString>
#include <QStringList>

#include <utility>
#include <vector>

// What the chosen Pactspirit gives, on the Pactspirits tab's panel: the major node's effect, then everything its other
// nodes and Fates give added up, each stat once ("+48%  Attack Damage"), so it reads at a glance.
// Where a total comes from (Medium nodes, Micro nodes, the Undetermined slot) is its tooltip. As tall as its text; in a window too short for that it scrolls
// rather than make the window taller.
class PactGives : public QScrollArea {
public:
    using Groups = std::vector<std::pair<QString, QStringList>>;   // as PactEditor::writeLines gives them

    struct Total {
        QString line;    // the summed line, as the game words it, in the running language
        QString value;   // "+48%" and "Attack Damage"; both empty when the line is a sentence and not a plain stat
        QString name;
        QString from;    // "Medium nodes: +24%\nMicro nodes: +24%"
    };
    // The groups' lines added up over all of them ("additional" ones apart), plain stats first.
    static std::vector<Total> totals(const Groups& groups);

    explicit PactGives(QWidget* parent = nullptr);
    // major: the major node's lines at the Pactspirit's level, dimmed while it is off. title: the totals' heading, with a
    // muted note beside it ("7 of 10 nodes active").
    void show(const QStringList& major, bool majorOff, const QString& title, const QString& note, const Groups& groups);

    QSize sizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* e) override;

private:
    void rebuild();
    void fit();   // its height for its width
    bool twoColumns() const { return width() >= 430; }

    QStringList major_;
    bool majorOff_ = false;
    QString title_, note_;
    Groups groups_;
    bool columns_ = false;
};
