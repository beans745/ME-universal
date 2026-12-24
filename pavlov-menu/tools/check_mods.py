#!/usr/bin/env python3
"""Static checks for the Pavlov menu mod registry (no compiler required)."""
from __future__ import annotations
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "native" / "menu_mods.cpp"
SDK_SRC = ROOT / "native" / "ue_sdk.cpp"
UI_SRC = ROOT / "native" / "menu_ui.cpp"

TOGGLE_RE = re.compile(r'toggle\(\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*"([^"]*)"')
CYCLE_RE = re.compile(r'cycle\(\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*"([^"]*)"\s*,\s*\{([^}]*)\}', re.S)
SLIDER_RE = re.compile(r'slider\(\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*"([^"]*)"')
ACTION_RE = re.compile(r'action\(\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*"([^"]*)"')


def main() -> int:
    text = SRC.read_text(encoding="utf-8")
    # Strip // comments so commented-out rows are not counted.
    text = re.sub(r"//[^\n]*", "", text)
    cats = re.findall(r'CategoryDef c\{"([^"]+)",\s*"([^"]+)",\s*"([^"]*)"', text)
    rows = []
    for regex, kind in ((TOGGLE_RE, "toggle"), (CYCLE_RE, "cycle"), (SLIDER_RE, "slider"), (ACTION_RE, "action")):
        for m in regex.finditer(text):
            rows.append((m.start(), kind, m.group(1), m.group(2), m.group(3)))
    rows.sort()
    ids = [r[2] for r in rows]
    dup = sorted({i for i in ids if ids.count(i) > 1})
    bad_ids = [i for i in ids if not re.fullmatch(r"[a-z0-9_]+", i)]
    empty_desc = [r[2] for r in rows if len(r[4].strip()) < 12]
    print(f"categories: {len(cats)} (including Main)")
    for cid, name, tag in cats:
        print(f"  {cid:12s} {name:12s} {tag}")
    print(f"mods: {len(rows)}")
    print(f"duplicate ids: {dup or 'none'}")
    print(f"bad ids: {bad_ids or 'none'}")
    print(f"short/empty descriptions: {empty_desc or 'none'}")

    # Every UI row must be consumed by menu_ui.cpp and every gameplay row must
    # appear as a quoted ID in the SDK. Catches rows that ship in the registry
    # but have no implementation behind them.
    sdk_text = SDK_SRC.read_text(encoding="utf-8")
    ui_text = UI_SRC.read_text(encoding="utf-8")
    ui_ids = [i for i in ids if i.startswith("ui_")]
    play_ids = [i for i in ids if not i.startswith("ui_")]
    missing_sdk = [i for i in play_ids if f'"{i}"' not in sdk_text]
    missing_ui = [i for i in ui_ids if f'"{i}"' not in ui_text]
    print(f"gameplay mods: {len(play_ids)}, missing from ue_sdk.cpp: {missing_sdk or 'none'}")
    print(f"ui mods: {len(ui_ids)}, missing from menu_ui.cpp: {missing_ui or 'none'}")
    ok = not dup and not bad_ids and not empty_desc and not missing_sdk and not missing_ui
    if not ok:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
