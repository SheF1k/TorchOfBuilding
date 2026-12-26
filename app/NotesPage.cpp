#include "NotesPage.h"

#include "CheckColour.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QShortcut>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextList>
#include <QToolButton>
#include <QVBoxLayout>

#include <nlohmann/json.hpp>

#include <algorithm>

namespace {

// A document that loads nothing a note names (pictures, style sheets): a note comes from a file or a share code.
class SafeDocument : public QTextDocument {
public:
    using QTextDocument::QTextDocument;

protected:
    QVariant loadResource(int, const QUrl&) override { return {}; }
};

// Paragraphs and list items without the gaps Qt's HTML puts around them, so a note reads back as it was typed.
// `stored`: a stored note keeps its spaces and line breaks as typed (toStored writes nothing between its tags).
void readHtml(QTextDocument& doc, const QString& html, bool stored) {
    doc.setDefaultStyleSheet(QString("p, li, ul { margin-top: 0px; margin-bottom: 0px; }") +
                             (stored ? " p, li { white-space: pre-wrap; }" : ""));
    doc.setHtml(html);
}

QString colourOf(const QTextCharFormat& f) {
    if (!f.hasProperty(QTextFormat::ForegroundBrush) || f.foreground().style() == Qt::NoBrush) return {};
    const QString name = f.foreground().color().name();
    for (const auto& [label, hex] : NotesPage::colours())
        if (hex.compare(name, Qt::CaseInsensitive) == 0) return hex;
    return {};   // a colour the tab does not offer (a paste's): dropped
}

QString fragmentHtml(const QTextFragment& fragment) {
    QString text = fragment.text();
    text.remove(QChar::ObjectReplacementCharacter);   // a picture's place
    if (text.isEmpty()) return {};
    text = text.toHtmlEscaped().replace(QChar::LineSeparator, "<br>").replace(QChar::Nbsp, "&nbsp;");
    const QTextCharFormat f = fragment.charFormat();
    if (const QString colour = colourOf(f); !colour.isEmpty()) text = "<span style=\"color:" + colour + "\">" + text + "</span>";
    if (f.fontUnderline() && !f.isAnchor()) text = "<u>" + text + "</u>";   // a link's own underline goes with it
    if (f.fontItalic()) text = "<i>" + text + "</i>";
    if (f.fontWeight() > QFont::Medium) text = "<b>" + text + "</b>";
    return text;
}

// Every character of the selection (or the format typing takes next, with none) changed by `change`.
void changeFormat(QTextEdit* edit, const std::function<void(QTextCharFormat&)>& change) {
    QTextCursor cursor = edit->textCursor();
    if (!cursor.hasSelection()) {
        QTextCharFormat f = edit->currentCharFormat();
        change(f);
        edit->setCurrentCharFormat(f);
        return;
    }
    const int start = cursor.selectionStart(), end = cursor.selectionEnd();
    QTextDocument* doc = edit->document();
    cursor.beginEditBlock();
    for (QTextBlock block = doc->findBlock(start); block.isValid() && block.position() < end; block = block.next())
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const int from = std::max(start, fragment.position());
            const int to = std::min(end, fragment.position() + fragment.length());
            if (from >= to) continue;
            QTextCursor part(doc);
            part.setPosition(from);
            part.setPosition(to, QTextCursor::KeepAnchor);
            QTextCharFormat f = fragment.charFormat();
            change(f);
            part.setCharFormat(f);
        }
    cursor.endEditBlock();
    edit->setCurrentCharFormat([&] {
        QTextCharFormat f = edit->currentCharFormat();
        change(f);
        return f;
    }());
}

// The paragraphs the selection touches (the cursor's one, with none) out of any list.
void removeLists(QTextEdit* edit) {
    const QTextCursor cursor = edit->textCursor();
    QTextDocument* doc = edit->document();
    const int start = cursor.selectionStart(), end = cursor.selectionEnd();
    QTextCursor change(doc);
    change.beginEditBlock();
    for (QTextBlock block = doc->findBlock(start); block.isValid() && block.position() <= end; block = block.next()) {
        if (!block.textList()) continue;
        QTextBlockFormat f = block.blockFormat();
        f.setObjectIndex(-1);
        f.setIndent(0);
        QTextCursor(block).setBlockFormat(f);
    }
    change.endEditBlock();
}

} // namespace

NotesEdit::NotesEdit(QWidget* parent) : QTextEdit(parent) {
    setDocument(new SafeDocument(this));
    readHtml(*document(), {}, true);
    // Ctrl+Z / Ctrl+Y are the window's Undo and Redo, whose steps group the typing (MainWindow's UndoKeyFilter passes them
    // on when the box has nothing of its own to undo).
    setUndoRedoEnabled(false);
    setAcceptRichText(true);
    // The theme's paper: the note colours are fixed, so Light's box is a lighter grey than its other boxes.
    theme::onChange(this, [this] {
        setStyleSheet(QString("QTextEdit { background: %1; color: %2; }").arg(theme::current().paper.name(), theme::current().text.name()));
    });
}

// Pasted rich text comes in as the stored subset: a web page's fonts, sizes, links and pictures are dropped.
void NotesEdit::insertFromMimeData(const QMimeData* source) {
    if (!source) return;
    if (source->hasHtml()) {
        textCursor().insertHtml(NotesPage::sanitise(source->html()));
        ensureCursorVisible();
        return;
    }
    if (source->hasText()) {
        textCursor().insertText(source->text());
        ensureCursorVisible();
    }
}

const std::vector<std::pair<QString, QString>>& NotesPage::colours() {
    // Contrast on the light window (#efefef) and the dark one (#252526): amber 3.1 / 4.3, red 3.8 / 3.5, green 3.1 / 4.3,
    // blue 3.7 / 3.6, purple 3.8 / 3.5 (the window check measures them).
    static const std::vector<std::pair<QString, QString>> list = {{QT_TR_NOOP("Amber"), checkcolour::kName},
                                                                  {QT_TR_NOOP("Red"), "#d64541"},
                                                                  {QT_TR_NOOP("Green"), "#2f9a55"},
                                                                  {QT_TR_NOOP("Blue"), "#3a7bd5"},
                                                                  {QT_TR_NOOP("Purple"), "#a05cc8"}};
    return list;
}

QString NotesPage::toStored(const QTextDocument& doc) {
    if (doc.toPlainText().trimmed().isEmpty()) return {};
    QString out;
    bool inList = false;
    for (QTextBlock block = doc.begin(); block.isValid(); block = block.next()) {
        const bool item = block.textList() != nullptr;
        if (item != inList) out += item ? "<ul>" : "</ul>";
        inList = item;
        QString text;
        for (auto it = block.begin(); !it.atEnd(); ++it)
            if (it.fragment().isValid()) text += fragmentHtml(it.fragment());
        const char* tag = item ? "li" : "p";
        // An empty paragraph is kept as one (Qt's HTML would drop it).
        out += text.isEmpty() ? QString("<%1 style=\"-qt-paragraph-type:empty\"></%1>").arg(tag)
                              : QString("<%1>%2</%1>").arg(tag, text);
    }
    if (inList) out += "</ul>";
    return out;
}

QString NotesPage::sanitise(const QString& html) {
    SafeDocument doc;
    readHtml(doc, html, false);
    QString out = toStored(doc);
    // The empty paragraph Qt leaves after a pasted table or list.
    static const QString kEmpty = "<p style=\"-qt-paragraph-type:empty\"></p>";
    while (out.endsWith(kEmpty)) out.chop(kEmpty.size());
    return out;
}

namespace {
// A note as stored, read again into the subset (a file or a share code may hold anything).
QString readStored(const QString& html) {
    SafeDocument doc;
    readHtml(doc, html, true);
    return NotesPage::toStored(doc);
}
} // namespace

NotesPage::NotesPage(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 6, 4, 4);
    heading_ = new QLabel;
    heading_->setObjectName("notesHeading");
    QFont bold = heading_->font();
    bold.setBold(true);
    heading_->setFont(bold);
    layout->addWidget(heading_);

    auto* bar = new QHBoxLayout;
    bar->setSpacing(2);
    bold_ = button("B", tr("Bold (Ctrl+B)"), "notesBold", true);
    italic_ = button("I", tr("Italic (Ctrl+I)"), "notesItalic", true);
    underline_ = button("U", tr("Underline (Ctrl+U)"), "notesUnderline", true);
    QFont f = bold_->font();
    f.setBold(true);
    bold_->setFont(f);
    f = italic_->font();
    f.setItalic(true);
    italic_->setFont(f);
    f = underline_->font();
    f.setUnderline(true);
    underline_->setFont(f);
    for (QToolButton* b : {bold_, italic_, underline_}) bar->addWidget(b);
    bar->addSpacing(8);
    QToolButton* plain = button("A", tr("Default colour"), "notesColourDefault", false);
    bar->addWidget(plain);
    connect(plain, &QToolButton::clicked, this, [this] { format([this] { changeFormat(edit_, [](QTextCharFormat& c) { c.clearForeground(); }); }); });
    for (const auto& [name, hex] : colours()) {
        QToolButton* b = button("A", tr("%1 text").arg(tr(name.toUtf8())), "notesColour" + name, false);
        // Each colour on the paper it is written on.
        theme::onChange(b, [b, hex] {
            b->setStyleSheet(QString("QToolButton { color: %1; background: %2; font-weight: bold; }").arg(hex, theme::current().paper.name()));
        });
        bar->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, hex] {
            format([this, hex] { changeFormat(edit_, [hex](QTextCharFormat& c) { c.setForeground(QColor(hex)); }); });
        });
    }
    bar->addSpacing(8);
    bullets_ = button(QString::fromUtf8("• ") + tr("List"), tr("Bullet list"), "notesBullets", true);
    bar->addWidget(bullets_);
    QToolButton* clear = button(tr("Clear"), tr("Clear formatting: plain text, no list"), "notesClear", false);
    bar->addWidget(clear);
    bar->addStretch(1);
    layout->addLayout(bar);

    edit_ = new NotesEdit;
    edit_->setObjectName("notesEdit");
    layout->addWidget(edit_, 1);
    others_ = new QLabel;
    others_->setObjectName("notesOthers");
    others_->setWordWrap(true);
    others_->setEnabled(false);   // the theme's dimmed text
    layout->addWidget(others_);

    connect(bold_, &QToolButton::clicked, this, [this](bool on) {
        format([this, on] { changeFormat(edit_, [on](QTextCharFormat& c) { c.setFontWeight(on ? QFont::Bold : QFont::Normal); }); });
    });
    connect(italic_, &QToolButton::clicked, this, [this](bool on) {
        format([this, on] { changeFormat(edit_, [on](QTextCharFormat& c) { c.setFontItalic(on); }); });
    });
    connect(underline_, &QToolButton::clicked, this, [this](bool on) {
        format([this, on] { changeFormat(edit_, [on](QTextCharFormat& c) { c.setFontUnderline(on); }); });
    });
    connect(bullets_, &QToolButton::clicked, this, [this](bool on) {
        format([this, on] {
            if (on) edit_->textCursor().createList(QTextListFormat::ListDisc);
            else removeLists(edit_);
        });
    });
    connect(clear, &QToolButton::clicked, this, [this] {
        format([this] {
            changeFormat(edit_, [](QTextCharFormat& c) { c = QTextCharFormat(); });
            removeLists(edit_);
        });
    });
    for (auto [keys, target] : {std::pair{QKeySequence::Bold, bold_}, std::pair{QKeySequence::Italic, italic_},
                                std::pair{QKeySequence::Underline, underline_}}) {
        auto* shortcut = new QShortcut(QKeySequence(keys), edit_);
        shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut, &QShortcut::activated, target, &QToolButton::click);
    }
    connect(edit_->document(), &QTextDocument::contentsChanged, this, [this] {
        if (loading_ || formatting_) return;
        store();
        emit edited();
    });
    connect(edit_, &QTextEdit::currentCharFormatChanged, this, &NotesPage::showFormat);
    connect(edit_, &QTextEdit::cursorPositionChanged, this, &NotesPage::showFormat);
    setTab({}, {});
}

QToolButton* NotesPage::button(const QString& text, const QString& tip, const QString& name, bool checkable) {
    auto* b = new QToolButton;
    b->setText(text);
    b->setToolTip(tip);
    b->setObjectName(name);
    b->setCheckable(checkable);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);   // the text keeps the focus and its selection
    return b;
}

void NotesPage::setBuild(nlohmann::json* build, bool keepView) {
    build_ = build;
    // Every note read again into the subset as the build loads (a file or a share code may hold anything), so a build
    // shared on carries only that; a note that is not text, or holds none, goes.
    if (build_ && build_->contains("notes")) {
        nlohmann::json& notes = (*build_)["notes"];
        if (notes.is_object())
            for (auto it = notes.begin(); it != notes.end();) {
                const QString clean = it->is_string() ? readStored(QString::fromStdString(it->get<std::string>())) : QString();
                if (clean.isEmpty()) {
                    it = notes.erase(it);
                    continue;
                }
                *it = clean.toStdString();
                ++it;
            }
        if (!notes.is_object() || notes.empty()) build_->erase("notes");
    }
    if (!keepView) cursors_.clear();
    load(keepView);
}

void NotesPage::setTab(const QString& key, const QString& title) {
    if (!key_.isEmpty()) cursors_[key_] = edit_->textCursor().position();
    key_ = key;
    title_ = title;
    heading_->setText(title.isEmpty() ? tr("Notes") : tr("Notes for the %1 tab").arg(title));
    edit_->setPlaceholderText(title.isEmpty() ? QString()
                                              : tr("Notes for the %1 tab: what to pick here and why. They are saved with the build, "
                                                   "go with it when it is shared, and are the same in every loadout.").arg(title));
    edit_->setReadOnly(key.isEmpty());
    load(false);
}

void NotesPage::setTabTitles(std::vector<std::pair<QString, QString>> titles) {
    titles_ = std::move(titles);
    showOthers();
}

int NotesPage::notedTabs() const {
    if (!build_ || !build_->contains("notes") || !(*build_)["notes"].is_object()) return 0;
    int n = 0;
    for (const auto& [key, note] : (*build_)["notes"].items()) n += note.is_string() && !note.get<std::string>().empty();
    return n;
}

void NotesPage::load(bool keepView) {
    const int at = keepView ? edit_->textCursor().position() : (cursors_.contains(key_) ? cursors_[key_] : -1);
    QString html;
    if (build_ && !key_.isEmpty() && build_->contains("notes") && (*build_)["notes"].is_object()) {
        const nlohmann::json& notes = (*build_)["notes"];
        if (const auto it = notes.find(key_.toStdString()); it != notes.end() && it->is_string())
            html = readStored(QString::fromStdString(it->get<std::string>()));
    }
    loading_ = true;
    if (html.isEmpty()) edit_->document()->clear();
    else readHtml(*edit_->document(), html, true);
    edit_->setCurrentCharFormat(QTextCharFormat());
    QTextCursor cursor(edit_->document());
    cursor.movePosition(QTextCursor::End);
    if (at >= 0) cursor.setPosition(std::min(at, cursor.position()));
    edit_->setTextCursor(cursor);
    loading_ = false;
    showFormat();
    showOthers();
    emit notedChanged();
}

void NotesPage::store() {
    if (!build_ || key_.isEmpty()) return;
    const int before = notedTabs();
    const QString stored = toStored(*edit_->document());
    nlohmann::json& build = *build_;
    if (!build.contains("notes") || !build["notes"].is_object()) {
        if (stored.isEmpty()) return;
        build["notes"] = nlohmann::json::object();
    }
    if (stored.isEmpty()) build["notes"].erase(key_.toStdString());
    else build["notes"][key_.toStdString()] = stored.toStdString();
    if (build["notes"].empty()) build.erase("notes");   // a build without notes stays as it was
    if (notedTabs() != before) {
        showOthers();
        emit notedChanged();
    }
}

void NotesPage::format(const std::function<void()>& change) {
    if (key_.isEmpty()) return;
    emit formatting();
    formatting_ = true;
    change();
    formatting_ = false;
    store();
    showFormat();
    edit_->setFocus();
    emit formatted();
}

void NotesPage::showFormat() {
    const QTextCharFormat f = edit_->currentCharFormat();
    bold_->setChecked(f.fontWeight() > QFont::Medium);
    italic_->setChecked(f.fontItalic());
    underline_->setChecked(f.fontUnderline());
    bullets_->setChecked(edit_->textCursor().currentList() != nullptr);
}

void NotesPage::showOthers() {
    QStringList others;
    if (build_ && build_->contains("notes") && (*build_)["notes"].is_object())
        for (const auto& [key, title] : titles_)
            if (const auto it = (*build_)["notes"].find(key.toStdString());
                key != key_ && it != (*build_)["notes"].end() && it->is_string() && !it->get<std::string>().empty())
                others << title;
    others_->setText(others.isEmpty() ? QString() : tr("Notes on other tabs too: %1").arg(others.join(", ")));
    others_->setVisible(!others.isEmpty());
}
