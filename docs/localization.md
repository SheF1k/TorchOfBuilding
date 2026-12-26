# The app in other languages

So far (2026-12-26): the menus and the windows they open, the names of all tabs, the Settings window, the Main panel, the Build Loadouts bar, the Hero, Talents, Slates, Pactspirits, Follower, Skills, Gear and Config tabs, the Crafter and the New item window in Simplified
Chinese (`zh_CN`) and Russian (`ru`), chosen under Settings > General and applied when the app starts. Everything else is in English, but for a few shared pieces
other tabs use too (the inventory picker, the skill picker, Undo and Redo, the DPS strip, "Tier:", a roll's range, the search boxes' hint).

**English stays the working language.** Builds, the engine, the parser, share codes and every key hold the game's English
text. A text is translated where it is drawn and nowhere else, so a build and its DPS are the same in every language.

Two kinds of text (`app/Lang.h`):

| | The app's own words | The game's text |
|---|---|---|
| In the code | `tr("...")` | `lang::line(...)`, `lang::name(...)`, `lang::skill(...)` for skills, their tags and stats |
| Kept in | `app/lang/<code>.ts` (Qt Linguist) | `data/json/lang/<code>.json` |
| Comes from | translators | tlidb's pages in that language, matched by the game's modifier ids, skills by their page and level (`tools/scraper/languages.py`) |
| If missing | English | English |

A skill's hover card is translated only where its tab is (`SkillCard::showFor(..., translated)`).

Never write a translation of a game line by hand or by guess: a line tlidb does not have stays in English.

## Changing or adding a text of the app
1. Write it as `tr("...")`, whole sentences with `%1` for what is put in; never glue parts together, word order differs.
2. `cmake --build --preset msvc-release --target tob_lupdate` puts it in every `.ts`.
3. Translate it there. A text marked `unfinished` is a draft no native speaker has confirmed: it is shown, and Qt Linguist
   lists it. Marking it done in Linguist is the review. A game term in it (a corrosion, a tab of the crafting screen) is the
   game's own word: look at tlidb's live page in both languages (tlidb.com/en/Corrosion, /cn/Corrosion), not only at the
   pages kept in `data/raw`.

## Corrections from players
No native speaker has gone through either language yet, so each is marked as a draft (`Language::draft` in `app/Lang.cpp`;
empty it once one has). In a language other than English, Settings > General has "Suggest a better translation..."
(`app/TranslationReport.cpp`): each suggestion becomes a public GitHub issue, titled `zh_CN wording: ...` or `ru wording: ...`. Take a good one into
the `.ts` and mark that text done. The feedback Worker labels them `translation` and allows 30 a day per install once this
version of it is deployed (`worker/README.md`); the one before files them as bugs, 5 a day.

## Translating another tab
Add its source files to `tob_lupdate` in `app/CMakeLists.txt`, mark its words, show its game lines through `lang::line` and
names through `lang::name`, and add its pages to `pages()` in `languages.py`. The editing tabs are found by their English key (`tabData`: "hero", "gear"), never by the text shown; what the engine names on the Main panel is
translated by `engineWord` (`app/MainWindow.cpp`), a hero trait's figures ("Berserk uptime") by `app/TraitWords.cpp`: a new `traitStat` name goes in its list.
A Memory Revival's first line is in the game's text with its "[Name]" before it (`revivalShown` in `app/HeroEditor.cpp`). So is the first line of the core talents only prisms bring: `languages.py` keeps the part after the "[Name]" as a line of its own (`named_tail`), and reads Effortless Command's from its own page, as every prism page has a bare id there (`core_pairs`; the app puts that affix together in `prismLine`). The notes the board leaves on a slate are saved in English: `noteShown` in `app/SlateEditor.cpp` finds the one it is in `kNotes`, so a new note goes in that list. The Config tab's options keep English labels (`ConfigCatalog.cpp`), shown through `configLabelShown`; an option named by a game line alone has its words in `app/ConfigWords.cpp`, and the language check lists the ones still in English. Texts that are compared or saved (slots, combo entries read with `currentText`) need a key of their own first: the Crafter's lists show the translation and hold
the English text as their data, and its rows keep `text()` in English beside what they paint (`setShown`). Then add it to the `language` runs (`language` and `language_tabs`: Chinese, `language_ru` and `language_ru_tabs`: Russian) of
`tools\window_check.ps1` (`app/window_check_language.cpp`), which fails on English left on a translated page.

## Adding a language
tlidb has `cn`, `tw`, `ko`, `ja` and `ru`. Add the code to `CODES` in `languages.py`, `TOB_LANGUAGES` in
`app/CMakeLists.txt` and `lang::all()`; run `python tools/scraper/languages.py <code>` (about 50 minutes the first time, the
pages are then kept in `data/raw/`), and `tob_lupdate`. Give it a run in
`tools\window_check.ps1` and its words in `app/window_check_language.cpp` ("Belt", "Damage"). Look at the pictures for texts
that do not fit: Russian is a third longer than English. `lang::start` names the font for Chinese; another script may need its own.

`TOB_LANG=<code>` starts the app in a language without changing the setting; `TOB_LANGUAGE_SHOT=<folder>` makes the
`language` runs save pictures (one language and one folder at a time).
