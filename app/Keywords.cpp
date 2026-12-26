#include "Keywords.h"

#include "HoverStyle.h"
#include "Preferences.h"
#include "Theme.h"

#include <nlohmann/json.hpp>

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QTextOption>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <cmath>

namespace keywords {

// --- The glossary ------------------------------------------------------------------------------------

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

struct Glossary {
    std::vector<std::unique_ptr<Word>> words;
    QHash<QString, const Word*> titles;
    QHash<QString, const Word*> cores;
    // By first word, the longest wording first; without a word: a name that only contains a keyword, passed over whole.
    QHash<QString, std::vector<std::pair<QString, const Word*>>> forms;
    QHash<QString, std::vector<Hit>> found;                               // find()'s answers

    const Word* add(const QString& title, const QStringList& lines) {
        words.push_back(std::make_unique<Word>(Word{title, lines}));
        return words.back().get();
    }
};

Glossary& glossary() {
    static Glossary g;
    return g;
}

bool inWord(QChar c) { return c.isLetterOrNumber() || c == '_'; }

qsizetype wordEnd(const QString& text, qsizetype from) {
    while (from < text.size() && inWord(text[from])) ++from;
    return from;
}

nlohmann::json readJson(const QDir& dir, const char* name) {
    QFile f(dir.filePath(name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return nlohmann::json::parse(f.readAll().toStdString(), nullptr, false);
}

QStringList strings(const nlohmann::json& list) {
    QStringList out;
    if (list.is_array())
        for (const auto& s : list)
            if (s.is_string()) out << qs(s.get<std::string>());
    return out;
}

void addForm(Glossary& g, const QString& form, const Word* word) {
    const qsizetype end = wordEnd(form, 0);
    if (end == 0) return;
    auto& list = g.forms[form.left(end)];
    if (std::none_of(list.begin(), list.end(), [&](const auto& f) { return f.first == form; })) list.push_back({form, word});
}

// The core talents of the talent pages, then the Blending Rituals named after one ("[Thrice Lucky] line | line").
void addCores(Glossary& g, const nlohmann::json& boards, const nlohmann::json& crafting) {
    if (boards.is_array())
        for (const auto& board : boards)
            for (const auto& c : board.value("core_talents", nlohmann::json::array()))
                if (const QString name = qs(c.value("name", "")); !name.isEmpty() && !g.cores.contains(name))
                    g.cores[name] = g.add(name, strings(c.value("mods", nlohmann::json::array())));
    if (!crafting.is_object()) return;
    for (const auto& b : crafting.value("blending", nlohmann::json::array())) {
        const QString text = qs(b.is_string() ? b.get<std::string>() : b.is_object() ? b.value("text", "") : std::string());
        const qsizetype end = text.indexOf(']');
        if (!text.startsWith('[') || end < 2) continue;
        const QString name = text.mid(1, end - 1);
        QStringList lines;
        for (const QString& l : text.mid(end + 1).split(" | "))
            if (!l.trimmed().isEmpty()) lines << l.trimmed();
        if (!lines.isEmpty() && !g.cores.contains(name)) g.cores[name] = g.add(name, lines);
    }
}

void sortForms(Glossary& g) {
    for (auto& list : g.forms)
        std::stable_sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
}

// Names that contain a keyword become forms of no keyword. Not a name that is also how a stat is written: the aura
// Elemental Resistance, whose word is a keyword in "+4% Elemental Resistance" (the owner's in-game screenshot).
void addNames(Glossary& g, const QStringList& names) {
    QStringList holding;
    for (const QString& n : names)
        if (n != "Elemental Resistance" && !find(n).empty()) holding << n;
    for (const QString& n : holding) addForm(g, n, nullptr);
    g.found.clear();
    sortForms(g);
}

}  // namespace

void load(const QString& dataDir, const QStringList& names) {
    Glossary& g = glossary();
    g = Glossary{};
    const QDir json(QDir(dataDir).filePath("json"));
    const nlohmann::json file = readJson(json, "keywords.json");
    if (file.is_object())
        for (const auto& k : file.value("keywords", nlohmann::json::array())) {
            const Word* word = g.add(qs(k.value("name", "")), strings(k.value("lines", nlohmann::json::array())));
            if (!g.titles.contains(word->title)) g.titles[word->title] = word;
            for (const QString& form : strings(k.value("forms", nlohmann::json::array()))) addForm(g, form, word);
        }
    // Named effects items refer to by name only; tlidb's own card wins.
    const nlohmann::json keystones = readJson(json, "keystones.json");
    if (keystones.is_object())
        for (const auto& [name, lines] : keystones.items()) {
            if (name.empty() || name[0] == '_' || !lines.is_array()) continue;
            const QString title = qs(name);
            const Word* word = g.titles.contains(title) ? g.titles[title] : (g.titles[title] = g.add(title, strings(lines)));
            addForm(g, title, word);
        }
    addCores(g, readJson(json, "talent_boards.json"), readJson(json, "crafting.json"));
    sortForms(g);
    addNames(g, names);
}

std::vector<const Word*> all() {
    std::vector<const Word*> out;
    for (const auto& w : glossary().words) out.push_back(w.get());
    return out;
}

const Word* named(const QString& title) { return glossary().titles.value(title); }
const Word* core(const QString& name) { return glossary().cores.value(name); }

const std::vector<Hit>& find(const QString& text) {
    Glossary& g = glossary();
    if (const auto it = g.found.constFind(text); it != g.found.constEnd()) return *it;
    if (g.found.size() > 4000) g.found.clear();
    std::vector<Hit> hits;
    for (qsizetype i = 0; i < text.size();) {
        if (text[i] == '[')
            if (const qsizetype end = text.indexOf(']', i); end > i)
                if (const Word* c = core(text.mid(i + 1, end - i - 1))) {
                    hits.push_back({int(i + 1), int(end - i - 1), c});
                    i = end + 1;
                    continue;
                }
        if (!inWord(text[i])) {
            ++i;
            continue;
        }
        const qsizetype end = wordEnd(text, i);
        qsizetype next = end;
        if (const auto list = g.forms.constFind(text.mid(i, end - i)); list != g.forms.constEnd())
            for (const auto& [form, word] : *list) {
                const qsizetype after = i + form.size();
                if (after > text.size() || QStringView(text).mid(i, form.size()) != form) continue;
                if (after < text.size() && inWord(form.back()) && inWord(text[after])) continue;
                if (word) hits.push_back({int(i), int(form.size()), word});
                next = after;
                break;
            }
        i = next;
    }
    return *g.found.insert(text, std::move(hits));
}

namespace {

// The game's cyan; darker where the text beside it is dark (a light theme's page).
QColor linkColour(const QColor& text) {
    const QColor cyan("#4fc8e0");
    return text.lightnessF() > 0.5 ? cyan : theme::readable(cyan, theme::current().window, 4.0);
}

constexpr const char* kLink = "kw:";

const Word* fromLink(const QString& link) {
    if (!link.startsWith(kLink)) return nullptr;
    const auto& words = glossary().words;
    const std::size_t i = link.mid(3).toULongLong();
    return i < words.size() ? words[i].get() : nullptr;
}

}  // namespace

QString html(const QString& text, const QColor& textColour) {
    QString out;
    int from = 0;
    for (const Hit& h : find(text)) {
        const auto& words = glossary().words;
        const auto at = std::find_if(words.begin(), words.end(), [&](const auto& w) { return w.get() == h.word; }) - words.begin();
        out += text.mid(from, h.start - from).toHtmlEscaped() +
               QString("<a href=\"%1%2\" style=\"color:%3;\">%4</a>")
                   .arg(kLink).arg(at).arg(linkColour(textColour).name(), text.mid(h.start, h.length).toHtmlEscaped());
        from = h.start + h.length;
    }
    return out + text.mid(from).toHtmlEscaped();
}

// --- Text and Label ----------------------------------------------------------------------------------

void Text::set(const QString& text, const QFont& font, double width, const QColor& colour, Qt::Alignment align, const Word* whole,
               const std::vector<const Word*>& except) {
    QString key = QString("%1|%2|%3|%4|%5|").arg(font.key()).arg(width).arg(colour.rgba()).arg(int(align)).arg(quintptr(whole));
    for (const Word* w : except) key += QString("%1|").arg(quintptr(w));
    key += text;
    if (layout_ && key == key_) return;
    key_ = key;
    hits_ = whole ? std::vector<Hit>{{0, int(text.size()), whole}} : find(text);
    std::erase_if(hits_, [&](const Hit& h) { return std::find(except.begin(), except.end(), h.word) != except.end(); });
    QString shown = text;
    shown.replace('\n', QChar::LineSeparator);
    layout_ = std::make_unique<QTextLayout>(shown, font);
    QTextOption option(align & Qt::AlignHorizontal_Mask);
    option.setWrapMode(QTextOption::WordWrap);
    layout_->setTextOption(option);
    QList<QTextLayout::FormatRange> formats;
    for (const Hit& h : hits_) {
        QTextLayout::FormatRange f;
        f.start = h.start;
        f.length = h.length;
        f.format.setForeground(linkColour(colour));
        f.format.setFontUnderline(true);
        formats << f;
    }
    layout_->setFormats(formats);
    const double leading = QFontMetricsF(font).leading();
    height_ = -leading;
    layout_->beginLayout();
    for (QTextLine line = layout_->createLine(); line.isValid(); line = layout_->createLine()) {
        line.setLineWidth(width);
        height_ += leading;
        line.setPosition(QPointF(0, height_));
        height_ += line.height();
    }
    layout_->endLayout();
}

void Text::draw(QPainter& p, const QRectF& rect, Qt::Alignment align) {
    if (!layout_) return;
    const double spare = rect.height() - height_;
    origin_ = rect.topLeft() + QPointF(0, align & Qt::AlignBottom ? spare : align & Qt::AlignVCenter ? spare / 2 : 0.0);
    layout_->draw(&p, origin_);
}

const Word* Text::at(const QPointF& pos, QRect* where) const {
    if (!layout_) return nullptr;
    for (const Hit& h : hits_)
        for (int l = 0; l < layout_->lineCount(); ++l) {
            const QTextLine line = layout_->lineAt(l);
            const int from = std::max(h.start, line.textStart());
            const int to = std::min(h.start + h.length, line.textStart() + line.textLength());
            if (from >= to) continue;
            const double x0 = line.cursorToX(from), x1 = line.cursorToX(to);
            const QRectF r = QRectF(x0, line.y(), x1 - x0, line.height()).translated(origin_);
            if (!r.contains(pos)) continue;
            if (where) *where = r.toAlignedRect();
            return h.word;
        }
    return nullptr;
}

Label::Label(const QString& text, QWidget* parent) : QLabel(text, parent) {
    setMouseTracking(true);
    connect(this, &QLabel::linkHovered, this, [this](const QString& link) {
        over_ = fromLink(link);
        point(this, fromLink(link), QRect(QCursor::pos() - QPoint(6, 10), QSize(12, 20)));
    });
}

void Label::setWhole(const Word* word) {
    whole_ = word;
    update();
}

void Label::setExcept(std::vector<const Word*> words) {
    except_ = std::move(words);
    update();
}

void Label::setName() {
    name_ = true;
    update();
}

bool Label::plain() const {
    return pixmap().isNull() && (textFormat() == Qt::PlainText || (textFormat() == Qt::AutoText && !Qt::mightBeRichText(text())));
}

bool Label::hasKeywords() const {
    if (name_) return false;
    if (!plain()) return text().contains(QString("href=\"") + kLink);
    if (whole_) return true;
    const auto& hits = keywords::find(text());
    return std::any_of(hits.begin(), hits.end(), [this](const Hit& h) { return std::find(except_.begin(), except_.end(), h.word) == except_.end(); });
}

// The text's box, as QLabel works it out.
QRectF Label::textRect() const {
    QRect r = contentsRect().adjusted(margin(), margin(), -margin(), -margin());
    int m = indent();
    if (m < 0 && frameWidth() > 0) m = fontMetrics().horizontalAdvance('x') / 2 - margin();
    if (m > 0) {
        if (alignment() & Qt::AlignLeft) r.setLeft(r.left() + m);
        if (alignment() & Qt::AlignRight) r.setRight(r.right() - m);
        if (alignment() & Qt::AlignTop) r.setTop(r.top() + m);
        if (alignment() & Qt::AlignBottom) r.setBottom(r.bottom() - m);
    }
    return r;
}

void Label::layOut() const {
    text_.set(text(), font(), wordWrap() ? textRect().width() : 100000.0, palette().color(foregroundRole()),
              wordWrap() ? alignment() : Qt::AlignLeft, whole_, except_);
}

void Label::paintEvent(QPaintEvent* e) {
    if (!plain() || !hasKeywords()) return QLabel::paintEvent(e);
    layOut();
    QPainter p(this);
    drawFrame(&p);
    p.setPen(palette().color(foregroundRole()));
    text_.draw(p, textRect(), alignment());
}

QRect Label::keywordRect(const QString& title) const {
    if (!plain() || !hasKeywords()) return {};
    layOut();
    for (int y = 0; y < height(); y += 3)
        for (int x = 0; x < width(); x += 3) {
            QRect r;
            if (const Word* w = text_.at(QPointF(x, y), &r); w && w->title == title) return r;
        }
    return {};
}

void Label::mouseMoveEvent(QMouseEvent* e) {
    QLabel::mouseMoveEvent(e);
    if (!plain()) return;   // linkHovered says
    QRect where;
    const Word* word = hasKeywords() ? text_.at(e->position(), &where) : nullptr;
    over_ = word;
    if (held(window())) setCursor(word ? Qt::PointingHandCursor : Qt::ArrowCursor);
    point(this, word, QRect(mapToGlobal(where.topLeft()), where.size()));
}

void Label::mousePressEvent(QMouseEvent* e) {
    QLabel::mousePressEvent(e);
    if (held(window()) && plain()) mouseMoveEvent(e);   // a click opens it too
    e->ignore();
}

// --- The cards ---------------------------------------------------------------------------------------

namespace {

constexpr Qt::WindowFlags kCardWindow =
    Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput;

// The thin rule under the title, with the game's small square at its left end.
class Rule : public QWidget {
public:
    Rule() { setFixedHeight(7); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(QColor(86, 88, 94));
        p.drawRect(0, 1, 3, 3);
        p.drawLine(6, 3, width(), 3);
    }
};

// A keyword's card as the game's: its name in grey, a rule, its text in white; the same in every theme.
class WordCard : public QFrame {
public:
    WordCard() : QFrame(nullptr, kCardWindow) {
        setObjectName("keywordCard");
        setAttribute(Qt::WA_ShowWithoutActivating);
        roundHoverCard(this);
        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
    }

    const Word* word() const { return word_; }

    // above: the keywords of the cards it was opened from, the first opened first.
    void fill(const Word* word, std::vector<const Word*> above) {
        word_ = word;
        above.push_back(word);
        setStyleSheet(QString("#keywordCard { border-radius: %1px; border: 1px solid #3c3e44; background: #17181b; }").arg(theme::radius()));
        auto* fresh = new QWidget;
        fresh->setAttribute(Qt::WA_TranslucentBackground);
        auto* v = new QVBoxLayout(fresh);
        v->setContentsMargins(16, 10, 16, 12);
        v->setSpacing(4);
        auto label = [&](const QString& text, const char* colour) {
            auto* l = new Label(text);
            l->setTextFormat(Qt::PlainText);
            l->setWordWrap(true);
            l->setExcept(above);
            l->setStyleSheet(QString("color: %1; font-size: 14px; background: transparent;").arg(colour));
            v->addWidget(l);
            return l;
        };
        QFont body = font();
        body.setPixelSize(14);
        int want = QFontMetrics(body).horizontalAdvance(word->title);
        auto* title = new QLabel(word->title);
        title->setStyleSheet("color: #8c8e94; font-size: 14px; background: transparent;");
        v->addWidget(title);
        v->addWidget(new Rule);
        for (const QString& line : word->lines) {
            label(line, "#f2f3f5");
            want = std::max(want, QFontMetrics(body).horizontalAdvance(line));
        }
        setFixedWidth(std::clamp(want + 4, 150, 310) + 34);
        delete content_;
        content_ = fresh;
        layout()->addWidget(content_);
        fitHoverCard(this);
    }

    void drop() {
        hide();
        word_ = nullptr;
        if (windowHandle()) windowHandle()->setTransientParent(nullptr);
    }

private:
    QWidget* content_ = nullptr;
    const Word* word_ = nullptr;
};

// The small note under a card that says how to reach its keywords, until it was done once (Settings > General).
class Hint : public QLabel {
public:
    Hint() : QLabel(QCoreApplication::translate("Keywords", "Hold Ctrl to point at the underlined words"), nullptr, kCardWindow) {
        setObjectName("keywordHint");
        setAttribute(Qt::WA_ShowWithoutActivating);
        roundHoverCard(this);
    }
    void showUnder(const QWidget* card) {
        setStyleSheet(QString("#keywordHint { color: #b4b6bc; background: #17181b; border: 1px solid #3c3e44; border-radius: %1px; "
                              "padding: 3px 9px; font-size: 11px; }").arg(theme::radiusSmall()));
        adjustSize();
        const QRect box = card->frameGeometry();
        QPoint at(box.left(), box.bottom() + 5);
        if (const QScreen* screen = card->screen(); screen && at.y() + height() > screen->availableGeometry().bottom())
            at.setY(std::max(box.top() - height() - 4, screen->availableGeometry().top()));
        move(at);
        show();
        raise();
    }
};

class Cards : public QObject {
public:
    static Cards& instance() {
        static Cards* cards = new Cards;
        return *cards;
    }

    void add(QWidget* card) {
        card->setWindowFlag(Qt::WindowDoesNotAcceptFocus);   // a click on a held card leaves the keyboard where it was
        cards_.push_back(card);
        card->installEventFilter(this);
    }

    bool holds(const QWidget* window) const {
        return holding_ && window && (window == held_ || std::find(open_.begin(), open_.end(), window) != open_.end());
    }

    void point(QWidget* source, const Word* word, const QRect& where) {
        if (!holding_) {
            if (!word) {
                if (source == source_) closeFrom(0);
                return;
            }
            if (source == source_ && !open_.empty() && open_[0]->word() == word) return;
            source_ = source;
            openAt(0, word, where, source);
            return;
        }
        if (!word || !holds(source->window())) return;   // the open cards stay, to be reached
        const auto at = std::find(open_.begin(), open_.end(), source->window());
        const std::size_t depth = at == open_.end() ? 0 : at - open_.begin() + 1;
        if (depth < open_.size() && open_[depth]->word() == word) return;
        openAt(depth, word, where, source);
        solid(open_[depth], true);
        if (prefs::keywordHint()) prefs::setKeywordHint(false);   // done once: no more need to say how
    }

    QPoint place(const QWidget* card, const QPoint& at, const QSize& size) const {
        if (!holding_ || card != held_) return at;
        QPoint stay = card->pos();
        if (const QScreen* screen = card->screen()) {
            const QRect area = screen->availableGeometry();
            stay.setY(std::max(area.top(), std::min(stay.y(), area.bottom() + 1 - size.height())));
        }
        return stay;
    }

    std::vector<QWidget*> open() const { return {open_.begin(), open_.end()}; }

protected:
    bool eventFilter(QObject* o, QEvent* e) override {
        const QEvent::Type type = e->type();
        if (type == QEvent::Show || type == QEvent::Hide || type == QEvent::Move || type == QEvent::Resize) {
            cardChanged(o, type);
            return false;
        }
        if (type == QEvent::KeyPress || type == QEvent::KeyRelease) {
            onKey(static_cast<QKeyEvent*>(e));
            return false;
        }
        if (!o->isWidgetType()) return false;
        auto* w = static_cast<QWidget*>(o);
        if (!holding_) {
            if (type == QEvent::Leave && w == source_) closeFrom(0);
            return type == QEvent::ToolTip && w == source_;   // one of the two
        }
        if (!holds(w->window())) return outside(w, e);
        if (type != QEvent::MouseButtonPress || w->window() != held_) return false;
        if (const auto* label = dynamic_cast<const Label*>(w); label && label->overKeyword()) return false;
        end();   // a click on the card's plain part puts it away: it may lie on what the player wants next
        return true;
    }

private:
    Cards() {
        qApp->installEventFilter(this);
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
            if (s != Qt::ApplicationActive) release();
        });
        hintTimer_.setSingleShot(true);
        hintTimer_.setInterval(700);   // once the pointer rests: none while it sweeps over a board
        connect(&hintTimer_, &QTimer::timeout, this, [this] {
            if (!holding_ && last_ && last_->isVisible() && prefs::keywordHint() && hasKeywords(last_)) hint_.showUnder(last_);
        });
    }

    static bool hasKeywords(const QWidget* card) {
        const auto labels = card->findChildren<QLabel*>();
        return std::any_of(labels.begin(), labels.end(), [](const QLabel* l) {
            const auto* k = dynamic_cast<const Label*>(l);
            return k && !k->isHidden() && k->hasKeywords();
        });
    }

    void cardChanged(QObject* o, QEvent::Type type) {
        if (type == QEvent::Hide && o == source_ && !holding_) closeFrom(0);
        if (std::find(cards_.begin(), cards_.end(), o) == cards_.end()) return;
        if (type == QEvent::Hide) {
            if (o == held_) release();
            if (o != last_) return;
            hintTimer_.stop();
            hint_.hide();
            return;
        }
        last_ = static_cast<QWidget*>(o);
        if (holding_) return;
        hint_.hide();
        hintTimer_.start();
    }

    void onKey(const QKeyEvent* e) {
        if (e->key() == Qt::Key_Control) {
            if (e->type() == QEvent::KeyPress) {
                if (!e->isAutoRepeat()) spent_ = false;
                if (!spent_) hold();   // on the keyboard's repeats too: a card that opened with Ctrl down
            } else if (!e->isAutoRepeat()) release();
        } else if (holding_ && e->type() == QEvent::KeyPress && e->key() != Qt::Key_Shift && e->key() != Qt::Key_Alt) {
            end();   // a shortcut (Ctrl+Z, Ctrl+Tab): it finds everything as without a held card
        }
    }

    // While a card is held, what lies under and beside it does not see the pointer move, leave or come: its card stays
    // up and no other opens. A press or the wheel there ends the hold first, then does what it always does.
    bool outside(QWidget* w, QEvent* e) {
        switch (e->type()) {
        case QEvent::Enter:
        case QEvent::Leave: {
            auto it = std::find_if(kept_.begin(), kept_.end(), [&](const Kept& k) { return k.widget == w; });
            if (it == kept_.end()) it = kept_.insert(kept_.end(), Kept{w, e->type(), nullptr});
            it->last.reset(e->clone());
            return true;
        }
        case QEvent::MouseMove:
            if (static_cast<QMouseEvent*>(e)->buttons() != Qt::NoButton) return false;
            if (!(static_cast<QMouseEvent*>(e)->modifiers() & Qt::ControlModifier)) {   // let go while another app had the keyboard
                release();
                return false;
            }
            return true;
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::HoverLeave:
        case QEvent::ToolTip:
            return true;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
        case QEvent::ContextMenu:
            end();
            return false;
        default:
            return false;
        }
    }

    void hold() {
        if (holding_ || QGuiApplication::mouseButtons() != Qt::NoButton) return;
        if (!open_.empty()) held_ = nullptr;   // a keyword pointed at on a page: its own card is held
        else if (last_ && last_->isVisible() && hasKeywords(last_)) held_ = last_;
        else return;
        holding_ = true;
        hintTimer_.stop();
        hint_.hide();
        if (held_) solid(held_, true);
        for (WordCard* c : open_) solid(c, true);
    }

    // Ends the hold by a click or another key: Ctrl holds nothing more until it is pressed anew.
    void end() {
        spent_ = true;
        release();
    }

    void release() {
        if (!holding_) return;
        holding_ = false;
        if (held_) solid(held_, false);
        held_ = nullptr;
        closeFrom(0);
        // What the pointer left and came to meanwhile, now that it counts; nothing for a widget it left and came back to.
        std::vector<Kept> kept = std::move(kept_);
        kept_.clear();
        for (const Kept& k : kept)
            if (k.widget && k.last->type() == k.first) {
                QCoreApplication::sendEvent(k.widget, k.last.get());
                if (k.widget) k.widget->update();
            }
    }

    // A card that lets the mouse through takes it while held. In a modal dialog only the dialog's own windows get the
    // mouse, so the card counts as one meanwhile.
    void solid(QWidget* card, bool on) {
        card->setAttribute(Qt::WA_TransparentForMouseEvents, !on && card->windowFlags().testFlag(Qt::WindowTransparentForInput));
        QWindow* window = card->windowHandle();
        if (!window) return;
        window->setFlag(Qt::WindowTransparentForInput, !on && card->windowFlags().testFlag(Qt::WindowTransparentForInput));
        if (!card->parentWidget()) {
            QWidget* modal = on ? QApplication::activeModalWidget() : nullptr;
            window->setTransientParent(modal ? modal->windowHandle() : nullptr);
        }
    }

    void closeFrom(std::size_t depth) {
        while (open_.size() > depth) {
            WordCard* c = open_.back();
            open_.pop_back();
            c->drop();
            solid(c, false);
            spare_.push_back(c);
        }
        if (depth == 0) source_ = nullptr;
    }

    void openAt(std::size_t depth, const Word* word, const QRect& where, const QWidget* source) {
        const QPointer<QWidget> from = source_;
        closeFrom(depth);
        source_ = from;
        if (spare_.empty()) spare_.push_back(new WordCard);
        WordCard* c = spare_.back();
        spare_.pop_back();
        std::vector<const Word*> above;
        for (const WordCard* o : open_) above.push_back(o->word());
        c->fill(word, std::move(above));
        c->move(spot(c->size(), where, source));
        open_.push_back(c);
        disconnect(gone_);   // a page rebuilt under the pointer: its label goes without a word
        if (!holding_) gone_ = connect(source, &QObject::destroyed, this, [this] { if (!holding_) closeFrom(0); });
        c->show();
        c->raise();
    }

    // Under the word on a page. For a keyword on a held card, beside, under or over that card, so its other keywords stay
    // in reach; where none has room, under or over the word.
    QPoint spot(const QSize& size, const QRect& where, const QWidget* source) const {
        const QScreen* screen = QGuiApplication::screenAt(where.center());
        if (!screen) screen = source->screen();
        const QRect area = screen->availableGeometry();
        const QRect box = source->window()->frameGeometry();
        std::vector<QPoint> spots;
        if (holding_) spots = {{box.right() + 6, where.top() - 12}, {box.left() - 6 - size.width(), where.top() - 12},
                                {box.left(), box.bottom() + 6}, {box.left(), box.top() - 6 - size.height()}};
        spots.push_back({where.left() - 8, where.bottom() + 5});
        spots.push_back({where.left() - 8, where.top() - 5 - size.height()});
        auto fit = [&](QPoint p) {
            return QPoint(std::max(area.left(), std::min(p.x(), area.right() + 1 - size.width())),
                          std::max(area.top(), std::min(p.y(), area.bottom() + 1 - size.height())));
        };
        for (QPoint p : spots) {
            const QRect at(fit(p), size);
            bool clear = !at.intersects(where);
            if (holding_) {
                if (held_) clear = clear && !at.intersects(held_->frameGeometry());
                for (const WordCard* c : open_) clear = clear && !at.intersects(c->frameGeometry());
            }
            if (clear) return at.topLeft();
        }
        for (std::size_t i = holding_ ? 4 : 0; i < spots.size(); ++i)
            if (!QRect(fit(spots[i]), size).intersects(where)) return fit(spots[i]);
        return fit(spots.back());
    }

    struct Kept {
        QPointer<QWidget> widget;
        QEvent::Type first;   // Leave: the pointer was on it when the hold began
        std::unique_ptr<QEvent> last;
    };

    std::vector<QObject*> cards_;       // compared only, so one that is gone does no harm
    QPointer<QWidget> last_;            // the card shown last
    QPointer<QWidget> held_;
    QPointer<QWidget> source_;          // the page widget whose keyword is open
    std::vector<WordCard*> open_, spare_;
    std::vector<Kept> kept_;
    QMetaObject::Connection gone_;
    bool holding_ = false;
    bool spent_ = false;
    Hint hint_;
    QTimer hintTimer_;
};

}  // namespace

void point(QWidget* source, const Word* word, const QRect& where) { Cards::instance().point(source, word, where); }
void holdable(QWidget* card) { Cards::instance().add(card); }
bool held(const QWidget* card) { return Cards::instance().holds(card); }
QPoint place(const QWidget* card, const QPoint& at, const QSize& size) { return Cards::instance().place(card, at, size); }
std::vector<QWidget*> openCards() { return Cards::instance().open(); }

}  // namespace keywords
