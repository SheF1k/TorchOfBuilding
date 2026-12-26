"""Pictures of what crafting takes (Flame Elementium, Flame Sand, the embers), for the Upgrades tab's crafting cost.

From tlidb's picture server, the files its item pages show. They are the game's art (© XD Inc.), so they go to
data/icons/currency/<game item id>.png (gitignored); without them the tab writes the names.

    python currency_icons.py [icon folder ...]     # default: data/icons
"""
import sys
import time
from io import BytesIO
from pathlib import Path

import requests
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
BASE = "https://cdn.tlidb.com/UI/Textures/Common/Icon/"
ICONS = {
    100300: "Item/128/UI_Item_chuhuoyuanzhiV3_Icon_128.webp",       # Flame Elementium
    100200: "Item/128/UI_Item_chuhuolingshaV3_Icon_128.webp",       # Flame Sand
    200028: "Ash/128/UI_Ash_20StonelowYOUZHI_Icon_128.webp",        # Precious Ember
    200029: "Ash/128/UI_Ash_21StonelowZHENGUI_Icon_128.webp",       # Matchless Ember
    200030: "Ash/128/UI_Ash_22StonelowZHIZHEN_Icon_128.webp",       # Ultimate Ember
}


def main() -> None:
    folders = [Path(a) for a in sys.argv[1:]] or [ROOT / "data" / "icons"]
    session = requests.Session()
    session.headers["User-Agent"] = "TorchOfBuilding-scraper/0.1 (offline TLI build planner; polite, cached)"
    for item, path in ICONS.items():
        missing = [f for f in (d / "currency" / f"{item}.png" for d in folders) if not f.exists()]
        if not missing:
            continue
        resp = session.get(BASE + path, timeout=30)
        resp.raise_for_status()
        picture = Image.open(BytesIO(resp.content)).convert("RGBA")
        for file in missing:
            file.parent.mkdir(parents=True, exist_ok=True)
            picture.save(file)
            print(file)
        time.sleep(1.0)


if __name__ == "__main__":
    main()
