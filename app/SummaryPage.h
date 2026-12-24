#pragma once

#include <QPixmap>
#include <QRect>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <nlohmann/json_fwd.hpp>

#include <functional>
#include <memory>
#include <vector>

class DpsAsker;
class QCheckBox;
struct DpsAsk;
struct ItemCard;
class FollowerEditor;
class GearEditor;
class ItemTile;
class HeroEditor;
class ItemCardPopup;
class PactEditor;
class QGridLayout;
class QHBoxLayout;
class QScrollArea;
class QTimer;
class QVBoxLayout;
class SkillsEditor;
class SlateEditor;
class TalentEditor;

// The Summary tab (owner, 2026-12-06): the build at a glance, the first editing tab and the one a build opens on.
// Each other tab's content in short, in two columns: Hero (trait tree with its shorthand, traits, memories), Skills
// and their supports, Follower and the Config settings the build sets on the left; the worn Gear, Talents with their
// core talents, Slates and Pactspirits with their Fates on the right. Nothing on it edits the build: its pictures
// only show the source tabs' own hover cards (the same card code, asked of each editor), with the DPS lines where
// those tabs show them (worked out off the window's thread). A section's title is a link to its tab.
// It is drawn from the build and the editors after a recalculation that changed what it shows, while it is shown (else when
// it is next shown).
class SummaryPage : public QWidget {
    Q_OBJECT

public:
    struct Sources {
        HeroEditor* hero = nullptr;
        SkillsEditor* skills = nullptr;
        GearEditor* gear = nullptr;
        TalentEditor* talents = nullptr;
        SlateEditor* slates = nullptr;
        PactEditor* pacts = nullptr;
        FollowerEditor* follower = nullptr;
        const nlohmann::json* skillData = nullptr;   // skills.json, by name
        const nlohmann::json* boards = nullptr;      // the talent boards
    };
    explicit SummaryPage(const Sources& sources, QWidget* parent = nullptr);
    ~SummaryPage() override;

    // The build shown; when a part the page shows changed, drawn again now if the page is shown, else when it is next shown.
    void setBuild(const nlohmann::json* build);
    void setDpsFunction(std::function<double(const nlohmann::json&)> dps);
    void waitForDps();   // for a hover's DPS job, if one runs (the window calls it on closing)
    void refreshNow();   // draws it now, shown or not (the window check)
    // The player's layout, kept in the app's settings: sections folded to their title bar, sections left out. A click on
    // a title bar folds it, its x hides it, the bar of boxes above shows and hides them; a right-click folds or unfolds all.
    bool sectionCollapsed(const QString& tab) const;
    bool sectionHidden(const QString& tab) const;
    void setSectionCollapsed(const QString& tab, bool on);
    void setSectionHidden(const QString& tab, bool on);
    void resetSections();   // folded and hidden as in a fresh install
    void showAllSections();

signals:
    void jump(const QString& tab);   // a section's title was clicked: the editing tab of that name

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;   // 1-4 columns by the page's width
    void contextMenuEvent(QContextMenuEvent* e) override;

private:
    void rebuild();
    nlohmann::json partsShown() const;   // the build without the parts no section shows
    void saveLayout();
    QWidget* buildBar();   // the row of section boxes above the page   // keeps collapsed_ and hidden_ and draws the page again
    QWidget* buildContent();   // the sections at scale_, in columns_ columns
    int px(double v) const { return static_cast<int>(v * scale_ + 0.5); }   // a size at scale_
    void hideCards();
    // A section: its title (a link to `tab`) over its content.
    QVBoxLayout* section(QVBoxLayout* column, const QString& title, const QString& tab, const QString& linkColour = {});
    void addHero(QVBoxLayout* column);
    void addSkills(QVBoxLayout* column);
    void addFollower(QVBoxLayout* column);
    void addConfig(QVBoxLayout* column);
    void addGear(QVBoxLayout* column);
    void growGear(QVBoxLayout* gearColumn, const std::vector<QVBoxLayout*>& others);
    void evenTalents(QHBoxLayout* columns, const std::vector<QVBoxLayout*>& cols, QVBoxLayout* talents, QVBoxLayout* gear);
    void addTalents(QVBoxLayout* column);
    void addTalentPage(QVBoxLayout* box, int page, const nlohmann::json& panel);
    void addSlates(QVBoxLayout* column);
    void addPacts(QVBoxLayout* column);
    // An item card (gear, slates) beside `hovered`, with the DPS lines of `ask` once worked out (shown again then).
    void showItemCard(QWidget* hovered, const QString& key, std::function<ItemCard()> make, std::function<DpsAsk()> ask,
                      QRect anchor = {});   // anchor (global): beside it, else beside `hovered`
    QWidget* placeholder(int size, const QString& text);   // an empty slot (a circle with a +), with a grey caption
    // A picture with an optional caption, showing a card while hovered; `hide` hides it again.
    QWidget* chip(const QPixmap& picture, int size, const QString& text, std::function<void(QWidget*)> show,
                  std::function<void()> hide, const QString& badge = {});

    Sources src_;
    const nlohmann::json* build_ = nullptr;
    bool stale_ = true;
    std::unique_ptr<nlohmann::json> drawnFrom_;   // partsShown() when last drawn
    QScrollArea* scroll_ = nullptr;
    double scale_ = 1.0;   // the page's pictures and text, scaled up to fill a big window
    QTimer* resizeTimer_ = nullptr;
    std::vector<ItemTile*> gearTiles_;   // the Gear section's tiles in the content being built (growGear)
    std::vector<QCheckBox*> showBoxes_;   // the bar's boxes, one per section
    QStringList collapsed_, hidden_;   // the sections folded and left out, by tab name
    QSize room_;                 // the page's room when last drawn
    double talentExtra_ = 0;     // the mini trees' talents this much bigger than 28 (at scale 1), to even the columns
    double talentGrow_ = 0;      // what evenTalents found they could grow by
    int talentRows_ = 0, talentAcross_ = 0;   // the talent pages' rows and columns in the content being built
    int columns_ = 0;   // the columns shown (1-4, by the page's width)
    ItemCardPopup* itemCard_ = nullptr;
    DpsAsker* dpsAsker_ = nullptr;
    QPointer<QWidget> itemHover_;                 // the gear or slate picture whose card shows
    std::function<void()> itemShow_;              // shows that card again (its DPS lines came)
};
