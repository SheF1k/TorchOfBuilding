"""Translation check: every text the app shows has its Chinese and Russian, as far as the sources can tell.

    python tools/translations.py            check (tools\\check.ps1 -Full runs this, before a merge); never writes
    python tools/translations.py --accept   takes the engine texts listed now as ones that need no translation
                                            (tools/translations_known.txt), after a look at each

Fails on:
  - a text in tr() or QT_TRANSLATE_NOOP with no translation in an app/lang/*.ts, or with other %1 places in it (found by
    Qt's lupdate on copies, so it reads the sources as the build does);
  - a source with tr() that the tob_lupdate target (app/CMakeLists.txt) does not list: its texts reach no translator;
  - an English literal put straight on a label, button, tooltip ... without tr() (a line with a "never shown" comment
    is let through: a hidden list).
Lists, without failing, the engine's texts (engine/src: Calcs lines, buff names, notes on map affixes) that no
app/EngineWords*.cpp table has: some are never shown, or are game text. How to add a text: docs/localization.md.

It cannot tell whether a translation is any good, nor find a game line tlidb has no translation of.
"""

from __future__ import annotations

import functools
import json
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
APP = ROOT / "app"
CHECKS = ("FeedbackCheck.cpp", "UpdaterCheck.cpp")
KNOWN = ROOT / "tools" / "translations_known.txt"
ENGINE_DIRS = ["engine/src"]

COMMENT = r"//[^\n]*|/\*.*?\*/"
RAW = r'(?<!\w)R"([^()\\\s]{0,16})\(.*?\)\1"'
STRING = r'"(?:\\.|[^"\\\n])*"'
CHAR = r"(?<![\w'])'(?:\\.|[^'\\\n])+'"
JOINED = rf"{STRING}(?:\s*{STRING})*"
# What puts a text on the screen when a literal is its first argument.
SHOWN = re.compile(
    r"\b(setText|setToolTip|setStatusTip|setPlaceholderText|setWindowTitle|setTitle|setPrefix|setSuffix|setSpecialValueText|setAccessibleName"
    r"|addAction|addMenu|addItem|QLabel|QPushButton|QToolButton|QCheckBox|QRadioButton|QGroupBox|QAction|QTableWidgetItem|QListWidgetItem|keywords::Label"
    rf"|(?:QMessageBox::\w+)\(\w+,)\s*\(?\s*(?:QString\()?({JOINED})")
# Names no language changes, and pieces of rich text.
NOT_WORDS = re.compile(r"<[^>]*(?:>|$)|&\w+;|%\d|\\[nt]|\b(?:DPS|TorchOfBuilding|Discord|GitHub|TOB1|tlidb|Lv)\b")


def source(path: Path) -> str:
    """The file with its comments and raw strings blanked, its line breaks kept."""
    text = path.read_text(encoding="utf-8")
    blank = lambda m: m[0] if m[0].startswith(('"', "'")) else re.sub(r"[^\n]", " ", m[0])
    return re.sub(rf"{COMMENT}|{RAW}|{STRING}|{CHAR}", blank, text, flags=re.S)


def literal(joined: str) -> str:
    text = "".join(s[1:-1] for s in re.findall(STRING, joined))
    return text.replace("\\n", "\n").replace('\\"', '"').replace("\\\\", "\\")


def listed() -> list[str]:
    """The sources of the tob_lupdate target."""
    block = re.search(r"add_custom_target\(tob_lupdate(.*?)-ts ", (APP / "CMakeLists.txt").read_text(encoding="utf-8"), re.S)
    return re.findall(r"\b[\w/]+\.cpp\b", block[1]) if block else []


def lupdate() -> str | None:
    """The Qt the build uses, else one on the PATH."""
    for cache in (ROOT / "build/msvc/CMakeCache.txt", ROOT / "build/CMakeCache.txt"):
        if cache.exists():
            found = re.search(r"^Qt6_DIR:\w+=(.+)$", cache.read_text(encoding="utf-8", errors="replace"), re.M)
            exe = Path(found[1]).parents[2] / "bin/lupdate.exe" if found else None
            if exe and exe.exists():
                return str(exe)
    return shutil.which("lupdate")


def translations(files: list[str]) -> list[str]:
    exe = lupdate()
    if not exe:
        print("note  no Qt lupdate here: the texts in tr() were not compared with their translations")
        return []
    problems = []
    with tempfile.TemporaryDirectory() as folder:
        copies = [Path(shutil.copy(ts, folder)) for ts in sorted((APP / "lang").glob("*.ts"))]
        run = subprocess.run([exe, "-silent", "-no-obsolete", "-locations", "relative", "-disable-heuristic", "sametext",
                              "-disable-heuristic", "similartext", *files, "-ts", *map(str, copies)],
                             cwd=APP, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if run.returncode:
            return ["lupdate failed: " + (run.stderr or run.stdout).strip()]
        missing: dict[tuple[str, str], list[str]] = {}
        for ts in copies:
            for context in ET.parse(ts).iterfind("context"):
                for message in context.iterfind("message"):
                    text, other = message.findtext("source") or "", message.findtext("translation") or ""
                    if not other:
                        missing.setdefault((context.findtext("name") or "", text), []).append(ts.stem)
                    elif sorted(set(re.findall(r"%\d", text))) != sorted(set(re.findall(r"%\d", other))):
                        problems.append(f"{ts.stem}: the %1 places differ from the English: {short(text)}")
        problems += [f"no translation ({', '.join(codes)}): {name}: {short(text)}" for (name, text), codes in missing.items()]
    return problems


def short(text: str) -> str:
    text = text.replace("\n", "\\n")
    return f'"{text}"' if len(text) <= 110 else f'"{text[:107]}..."'


def sources() -> list[Path]:
    """The app's sources but its checks."""
    return [p for p in sorted(APP.glob("*.cpp")) if not p.name.startswith(("window_check", "craft_selftest")) and p.name not in CHECKS]


def unlisted(files: list[str]) -> list[str]:
    out = []
    for path in sources():
        if path.name not in files and re.search(r"(?<![\w.])(?:(?:tr|QT_TR_NOOP|QT_TRANSLATE_NOOP)\s*\(\s*|translate\(\"\w+\",\s*)\"", source(path)):
            out.append(f"app/{path.name} has tr() but is not in the tob_lupdate list of app/CMakeLists.txt")
    return out


def bare() -> list[str]:
    out = []
    for path in sources():
        text, lines = source(path), path.read_text(encoding="utf-8").splitlines()
        for m in SHOWN.finditer(text):
            shown, at = literal(m[2]), text.count("\n", 0, m.start(2))
            if re.search(r"[A-Za-z]{3}", NOT_WORDS.sub(" ", shown)) and "never shown" not in lines[at]:
                out.append(f"app/{path.name}:{at + 1}: shown without tr(): {short(shown)}")
    return out


def patterns(tables: list[str]) -> list[re.Pattern]:
    """The table texts with a %1, most letters first: anything may stand at a %1."""
    letters = lambda t: len(re.sub(r"%\d|\W", "", t))
    return [re.compile(re.sub(r"%\d", "(.+?)", re.escape(t)), re.I | re.S)
            for t in sorted(tables, key=letters, reverse=True) if "%" in t and letters(t)]


def arguments(text: str, start: int) -> str:
    """The text between the bracket at `start` and its match."""
    depth = 0
    for m in re.compile(rf"{STRING}|{CHAR}|[()]").finditer(text, start):
        depth += {"(": 1, ")": -1}.get(m[0], 0)
        if depth == 0:
            return text[start:m.end()]
    return text[start:]


def engine_texts() -> dict[str, str]:
    """English texts of the engine that a tab may show -> where."""
    out: dict[str, str] = {}
    for folder in ENGINE_DIRS:
        for path in sorted((ROOT / folder).rglob("*.cpp")):
            if path.name.startswith("ModParser"):   # the parser's own names, never shown
                continue
            text = source(path)
            for m in re.finditer(r"\b(?:breakdown\.add|debuffRow|builtin|notCounted|asMod)(?=\()|\bnote \+?=|\breason = ", text):
                args = arguments(text, m.end()) if text[m.end()] == "(" else text[m.end():text.find(";", m.end())]
                for at in re.finditer(JOINED, args):
                    one = literal(at[0])
                    if " " in one.strip() and re.search(r"[A-Za-z]{3}", one):
                        out.setdefault(one, f"{path.relative_to(ROOT).as_posix()}:{text.count(chr(10), 0, m.start()) + 1}")
    return out


def unknown() -> list[tuple[str, str]]:
    tables = [literal(m[1]) for path in APP.glob("EngineWords*.cpp") for m in re.finditer(rf'NOOP\("EngineWords", ({JOINED})\)', path.read_text(encoding="utf-8"))]
    words = json.loads((ROOT / "data/json/lang/ru.json").read_text(encoding="utf-8"))
    names = {n.lower() for part in ("names", "skills", "lines", "fixed") for n in words[part]}
    whole = {t.lower() for t in tables}
    forms = patterns(tables)

    @functools.cache
    def has(text: str) -> bool:
        """As enginewords::shown looks for it: the whole text, game text, a pattern whose parts are known too, its pieces."""
        text = text.strip(" .;:,()+").lower()
        if not re.search(r"[a-z]{3}", text) or text in whole or text in names or re.sub(r"\d+", "#", text) in names:
            return True
        if any((m := form.fullmatch(text)) and all(has(part) for part in m.groups()) for form in forms):
            return True
        return any(has(text[:at]) and has(text[at + 2:]) for mark in (": ", ", ", "; ", " (", ") ", " +") if (at := text.find(mark)) > 0)

    known = {line for line in KNOWN.read_text(encoding="utf-8").splitlines() if line and not line.startswith("#")} if KNOWN.exists() else set()
    out = []
    for text, where in engine_texts().items():
        sample = re.sub(r"\{[^{}]*\}", "7", text)
        if text.replace("\n", "\\n") not in known and not has(sample):
            out.append((text, where))
    return out


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    files = listed()
    if not files:
        print("FAILED: no tob_lupdate list in app/CMakeLists.txt")
        return 1
    new = unknown()
    if "--accept" in sys.argv:
        with KNOWN.open("a", encoding="utf-8", newline="\n") as out:
            out.writelines(text.replace("\n", "\\n") + "\n" for text, _ in new)
        print(f"{len(new)} engine texts added to {KNOWN.name}")
        return 0
    problems = unlisted(files) + bare() + translations(files)
    for p in problems:
        print("FAILED:", p)
    for text, where in new:
        print(f"WARN  {where}: not in an EngineWords table: {short(text)}")
    if not problems and not new:
        print(f"every text of {len(files)} sources is translated")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
