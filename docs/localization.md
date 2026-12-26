# The app in other languages

The whole app (2026-12-26) in Simplified Chinese (`zh_CN`) and Russian (`ru`), chosen under Settings > General and applied when the
app starts. Still in English, as no source has them in another language:
- the affixes a Netherrealm map rolls (the game log's; tlidb has no page of them) and a few names tlidb lacks (Wind Wake,
  Clockwork Core);
- the text of an error behind "Calculation failed", and the engine's reasons in the Unsupported affixes window.

**English stays the working language.** Builds, the engine, the parser, share codes and every key hold the game's English
text. A text is translated where it is drawn and nowhere else, so a build and its DPS are the same in every language.

Two kinds of text (`app/Lang.h`):

| | The app's own words | The game's text |
|---|---|---|
| In the code | `tr("...")` | `lang::line(...)`, `lang::name(...)`, `lang::skill(...)` for skills, their tags and stats |
| Kept in | `app/lang/<code>.ts` (Qt Linguist) | `data/json/lang/<code>.json` |
| Comes from | translators | tlidb's pages in that language, matched by the game's modifier ids, skills by their page and level (`tools/scraper/languages.py`) |
| If missing | English | English |

Never write a translation of a game line by hand or by guess: a line tlidb does not have stays in English.

## Changing or adding a text of the app
1. Write it as `tr("...")`, whole sentences with `%1` for what is put in; never glue parts together, word order differs.
2. `cmake --build --preset msvc-release --target tob_lupdate` puts it in every `.ts`.
3. Translate it there. A text marked `unfinished` is a draft no native speaker has confirmed: it is shown, and Qt Linguist
   lists it. Marking it done in Linguist is the review. A game term in it (a corrosion, a tab of the crafting screen) is the
   game's own word: look at tlidb's live page in both languages (tlidb.com/en/Corrosion, /cn/Corrosion), not only at the
   pages kept in `data/raw`.

## The check for missing translations
`tools\check.ps1 -Full` runs `tools/translations.py`: once, when a feature is done and about to go to main, and not in the quick
check, so nothing is translated twice while its wording still changes. It fails on a `tr()` text with no translation in either
language, on `tr()` in a source missing from the `tob_lupdate` list, and on a bare English literal put on a label, button or
tooltip (a hidden list's line says `never shown` in a comment). Texts of the engine that no `EngineWords` table has are listed
as `WARN` lines and do not fail: add each to its table, or, if it is never shown or is only a piece of a text, take the
list as it is with `python tools/translations.py --accept` (kept in `tools/translations_known.txt`). Run the script by itself to see
what is left (about a second; build the app once first, it uses that Qt).

## What the engine writes (Sheet, Calcs, Upgrades, Dummy, Netherrealm)
The engine puts its texts together in English ("Berserk: up 80% of the time"), and tests, sorting and colours read them that
way. `enginewords::shown` (`app/EngineWords.h`) translates such a text where a row is filled in: the whole text from a table,
else a game line or name, else a table's pattern with `%1`, else its parts. The tables are `app/EngineWords<Tab>.cpp`: a new text of
the engine goes in the one of its tab, as English with `%1` for each number or name, and through `tob_lupdate` like any other.
One that is missing is shown in English.

## Corrections from players
No native speaker has gone through either language yet, so each is marked as a draft (`Language::draft` in `app/Lang.cpp`;
empty it once one has). In a language other than English, Settings > General has "Suggest a better translation..."
(`app/TranslationReport.cpp`): each suggestion becomes a public GitHub issue, titled `zh_CN wording: ...` or `ru wording: ...`. Take a good one into
the `.ts` and mark that text done. The feedback Worker labels them `translation` and allows 30 a day per install once this
version of it is deployed (`worker/README.md`); the one before files them as bugs, 5 a day.

## Translating a new tab or window
Add its source files to `tob_lupdate` in `app/CMakeLists.txt`, mark its words, show its game lines through `lang::line` and
names through `lang::name`, and add its pages to `pages()` in `languages.py`. The editing tabs are found by their English key (`tabData`: "hero", "gear"), never by the text shown; what the engine names on the Main panel is
translated by `engineWord` (`app/MainWindow.cpp`), a hero trait's figures ("Berserk uptime") by `app/TraitWords.cpp`: a new `traitStat` name goes in its list.
A Memory Revival's first line is in the game's text with its "[Name]" before it (`revivalShown` in `app/HeroEditor.cpp`). So is the first line of the core talents only prisms bring: `languages.py` keeps the part after the "[Name]" as a line of its own (`named_tail`), and reads Effortless Command's from its own page, as every prism page has a bare id there (`core_pairs`; the app puts that affix together in `prismLine`). The notes the board leaves on a slate are saved in English: `noteShown` in `app/SlateEditor.cpp` finds the one it is in `kNotes`, so a new note goes in that list. The Config tab's options keep English labels (`ConfigCatalog.cpp`), shown through `configLabelShown`; an option named by a game line alone has its words in `app/ConfigWords.cpp`, and the language check lists the ones still in English. Texts that are compared or saved (slots, combo entries read with `currentText`) need a key of their own first: the Crafter's lists show the translation and hold
the English text as their data, and its rows keep `text()` in English beside what they paint (`setShown`). Then add it to the `language` runs of
`tools\window_check.ps1`, which fail on English left on a page: `language` (the menus, Settings, Main, Gear, Skills, the Crafter), `language_tabs`, `language_slates` and `language_follower` (the other
editing tabs) and `language_results` (the Summary and the results, `app/window_check_language_results.cpp`) in Chinese, the same with `language_ru` in Russian.

## Adding a language
tlidb has `cn`, `tw`, `ko`, `ja` and `ru`. Add the code to `CODES` in `languages.py`, `TOB_LANGUAGES` in
`app/CMakeLists.txt` and `lang::all()`; run `python tools/scraper/languages.py <code>` (about 50 minutes the first time, the
pages are then kept in `data/raw/`), and `tob_lupdate`. Give it a run in
`tools\window_check.ps1` and its words in `app/window_check_language.cpp` ("Belt", "Damage"). Look at the pictures for texts
that do not fit: Russian is a third longer than English. `lang::start` names the font for Chinese; another script may need its own.

`TOB_LANG=<code>` starts the app in a language without changing the setting; `TOB_LANGUAGE_SHOT=<folder>` makes the
`language` runs save pictures (one language and one folder at a time).
