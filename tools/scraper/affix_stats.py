"""The game stat ids each gear affix gives, from TLI Companion's data API (https://tlicompanion.com/data).

The game's price check (Auction House search, `XchgSearchPrice` in UE_game.log) names each line it searches for by
the line's stat id ("101010111_d1_mt3": stat 101010111, one value, a prefix), not by the affix id the character dump
uses. TLI Companion's affix tables (CC0 values, tli-dps-calc's data/derived) give every affix id its family ("group")
and the stat ids it gives ("effects"). Checked 2026-12-06 on the owner's price checks: a Dark Gaze Scepter's six
lines and a Coldness Tracer's Tear's four all match.

    python affix_stats.py

writes data/json/affix_stats.json:
  "families":  crafted and Vorax affix family (gear_types.json / vorax.json / affix_tiers.json) -> [stat ids]
  "legendary": legendary line id with its tier digit (51527711: item_ids.json legendaries' "lines", legendaries.json
               "lines" and "pair_ids" ids * 10 + 0..3) -> [stat ids]
  "memory":    Hero Memory affix id (item_ids.json "memories") -> [stat ids]; a memory search names its affixes by stat
               (mt32) and its base stat by stat (mt31)
  "memory_base": base stat number NN (the base affix ids 4031NN5xx; the Hero tab's base is (NN - 1) % 5) -> [stat ids]
  "talents":   talent id (item_ids.json "talents", the slate boards' nodes, and "slate_talents", the Nether King's
               Divinity's) -> [stat ids], from TLI Companion's talents
               table; a slate search names each talent by its stats with the value ("7037997_GetEffectScale[]*18")
  "base":      base affix, Corrosion Base and TOWER Sequence affix id (item_ids.json "affixes" whose text is in a gear
               type's "base_affixes" or "corrosion_base", or crafting.json "tower_sequence") -> [stat ids]; a search
               sends them as "_mt1", "_mt2" (a Mutation) and "_mt41"
  "follower":  follower mod id (follower_mods.json drop and temper pools) -> [stat ids]; a Tartarus skill search names
               its mods by stat ("916010024_d1_d2_d3_mt30")
  "revival":   Memory Revival affix id (item_ids.json "affixes" 5002xxxxx) -> [stat ids]; a memory search can name its
               Revived Affix by stat ("5081773_mt50_...": +1 Max Youga Count in the Universe, the owner's, 2026-12-06)
  "blending":  a belt's medium (3401xxx) and aromatic (3704xxx) Blending Ritual id (item_ids.json "affixes") -> [stat
               ids]; a search names it by stat ("871791744_mt37": Divine Grace, the owner's Eternal Sun, 2026-12-26). The
               core ones share one stat and are named by the talent's id instead ("376079584_31001100_mt35")
Only the ids our data has are kept. Rerun when TLI Companion's tables move (/api/data/v1/changes).
"""
import json
from pathlib import Path

import requests

ROOT = Path(__file__).resolve().parents[2]
JSON_DIR = ROOT / "data" / "json"
API = "https://tlicompanion.com/api/data/v1"
USER_AGENT = "TorchOfBuilding-scraper/0.1 (offline TLI build planner; polite, cached)"


def rows(session: requests.Session, table: str) -> list[dict]:
    resp = session.get(f"{API}/download/{table}.json", timeout=120)
    resp.raise_for_status()
    return resp.json()["rows"]


def families_we_have() -> set[int]:
    out: set[int] = set()
    for name in ("gear_types.json", "vorax.json", "affix_tiers.json"):
        path = JSON_DIR / name
        if not path.exists():
            continue
        for gear_type in json.loads(path.read_text(encoding="utf-8")).values():
            for key in ("prefixes", "suffixes"):
                for row in gear_type.get(key, []) if isinstance(gear_type, dict) else []:
                    if isinstance(row, dict) and row.get("family"):
                        out.add(int(row["family"]))
    return out


def legendary_ids_we_have() -> tuple[set[int], set[int]]:
    """(affix ids, line ids): exact ids from item_ids.json, and line ids whose tiers 0-3 count."""
    exact: set[int] = set()
    lines: set[int] = set()
    ids = json.loads((JSON_DIR / "item_ids.json").read_text(encoding="utf-8"))
    for leg in ids.get("legendaries", {}).values():
        exact.update(int(k) for k in leg.get("lines", {}) if k.isdigit())
    for leg in json.loads((JSON_DIR / "legendaries.json").read_text(encoding="utf-8")).values():
        for line in leg.get("lines", []):
            if isinstance(line, dict) and line.get("id"):
                lines.add(int(line["id"]))
        for options in leg.get("pair_ids", {}).values():
            for option in options:
                lines.update(int(i) for i in option)
    return exact, lines


def ids_we_have(key: str) -> set[int]:
    ids = json.loads((JSON_DIR / "item_ids.json").read_text(encoding="utf-8"))
    return {int(k) for k in ids.get(key, {}) if k.isdigit()}


def base_affix_ids() -> set[int]:
    texts: set[str] = set()
    for name in ("gear_types.json", "vorax.json"):
        path = JSON_DIR / name
        if not path.exists():
            continue
        for gear_type in json.loads(path.read_text(encoding="utf-8")).values():
            if isinstance(gear_type, dict):
                for key in ("base_affixes", "corrosion_base"):
                    texts.update(t for t in gear_type.get(key, []) if isinstance(t, str))
    crafting = JSON_DIR / "crafting.json"
    if crafting.exists():
        for row in json.loads(crafting.read_text(encoding="utf-8")).get("tower_sequence", []):
            texts.add(row.get("text", "") if isinstance(row, dict) else row)
    ids = json.loads((JSON_DIR / "item_ids.json").read_text(encoding="utf-8")).get("affixes", {})
    return {int(k) for k, t in ids.items() if k.isdigit() and t in texts}


def follower_mod_ids() -> set[int]:
    out: set[int] = set()
    path = JSON_DIR / "follower_mods.json"
    if path.exists():
        for pools in json.loads(path.read_text(encoding="utf-8")).values():
            for key in ("drop", "temper"):
                out.update(int(m["id"]) for m in pools.get(key, []) if isinstance(m, dict) and m.get("id"))
    return out


def main() -> None:
    session = requests.Session()
    session.headers["User-Agent"] = USER_AGENT
    families = families_we_have()
    exact, lines = legendary_ids_we_have()
    memories = ids_we_have("memories")
    talents = ids_we_have("talents") | ids_we_have("slate_talents")
    fam_out: dict[str, list[int]] = {}
    leg_out: dict[str, list[int]] = {}
    follower_ids = follower_mod_ids()
    base_ids = base_affix_ids()
    gear_base_out: dict[str, list[int]] = {}
    follower_out: dict[str, list[int]] = {}
    mem_out: dict[str, list[int]] = {}
    base_out: dict[str, list[int]] = {}
    talent_out: dict[str, list[int]] = {}
    revival_ids = {i for i in ids_we_have("affixes") if 500200000 <= i < 500300000}
    revival_out: dict[str, list[int]] = {}
    blend_ids = {i for i in ids_we_have("affixes") if i // 1000 in (3401, 3704)}
    blend_out: dict[str, list[int]] = {}
    for table in ("affixes", "affixes-2"):
        for row in rows(session, table):
            data = row.get("data", {})
            stats = [e[0] for e in data.get("effects") or [] if e and isinstance(e[0], int)]
            if not stats:
                continue
            affix = int(data.get("id", 0))
            group = data.get("group")
            if group and int(group) in families:
                fam_out.setdefault(str(group), stats)
            if affix in exact or affix // 10 in lines:
                leg_out.setdefault(str(affix), stats)
            if affix in base_ids:
                gear_base_out.setdefault(str(affix), stats)
            if affix in follower_ids:
                follower_out.setdefault(str(affix), stats)
            if affix in memories:
                mem_out.setdefault(str(affix), stats)
            if affix in revival_ids:
                revival_out.setdefault(str(affix), stats)
            if affix in blend_ids:
                blend_out.setdefault(str(affix), stats)
            if 403100000 <= affix < 403200000 and affix // 100 % 10 == 5:
                base_out.setdefault(str(affix // 1000 % 100), stats)
    for row in rows(session, "talents"):
        data = row.get("data", {})
        stats = [a["statId"] for a in data.get("affixes") or [] if isinstance(a.get("statId"), int)]
        if stats and int(data.get("id", 0)) in talents:
            talent_out[str(data["id"])] = stats
    missing = sorted(families - {int(f) for f in fam_out})
    out = {
        "source": API + "/download/affixes.json, affixes-2.json and talents.json (TLI Companion, CC0 values from tli-dps-calc)",
        "families": dict(sorted(fam_out.items(), key=lambda kv: int(kv[0]))),
        "legendary": dict(sorted(leg_out.items(), key=lambda kv: int(kv[0]))),
        "memory": dict(sorted(mem_out.items(), key=lambda kv: int(kv[0]))),
        "memory_base": dict(sorted(base_out.items(), key=lambda kv: int(kv[0]))),
        "talents": dict(sorted(talent_out.items(), key=lambda kv: int(kv[0]))),
        "follower": dict(sorted(follower_out.items(), key=lambda kv: int(kv[0]))),
        "base": dict(sorted(gear_base_out.items(), key=lambda kv: int(kv[0]))),
        "revival": dict(sorted(revival_out.items(), key=lambda kv: int(kv[0]))),
        "blending": dict(sorted(blend_out.items(), key=lambda kv: int(kv[0]))),
    }
    path = JSON_DIR / "affix_stats.json"
    path.write_text(json.dumps(out, separators=(",", ":")) + "\n", encoding="utf-8")
    print(f"{path}: {len(fam_out)} families ({len(missing)} of ours without stats: {missing[:10]}), "
          f"{len(leg_out)} legendary line ids, {len(mem_out)} of {len(memories)} memory affixes, "
          f"{len(base_out)} memory base stats, {len(talent_out)} of {len(talents)} talents, "
          f"{len(follower_out)} of {len(follower_ids)} follower mods, {len(gear_base_out)} of {len(base_ids)} base affixes, "
          f"{len(revival_out)} of {len(revival_ids)} revival affixes, "
          f"{len(blend_out)} of {len(blend_ids)} medium and aromatic blends")


if __name__ == "__main__":
    main()
