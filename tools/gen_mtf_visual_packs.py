#!/usr/bin/env python3
"""Write Magic Tattoos Framework visual packs for the overlay mods our mutations use.

Lets Magic Tattoos UI browse and live-preview SFO / WP / TC textures when picking
overlays for mutations.json. Dev tool: the packs go into the game's Data folder and
are not shipped. Each entry's "style" tag says whether a mutation already uses it, so
rerun after editing mutations.json, then rescan visual packs in game.

Usage: python tools/gen_mtf_visual_packs.py [--data <Skyrim Data dir>]
"""
from __future__ import annotations

import argparse
import json
import os
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MUTATIONS = ROOT / "data/SKSE/Plugins/NFFAdventures/mutations.json"
GAME = os.environ.get("SKYRIM_DIR", "C:/Program Files (x86)/Steam/steamapps/common/Skyrim Special Edition")
OVERLAYS = "Actors/Character/overlays"
VISUALS = "SKSE/Plugins/StorageUtilData/MagicTattoosFramework/visuals"

# pack id, label, area, texture folder, filename pattern (group 1 = name), mutations.json kind.
# The " M" / "_m" head files are opaque warpaint masks that render as a black face, so skip them.
PACKS = [
    ("mtf.sfo-body", "Skin Feature Overlays (Body)", "Body", "SFO", r"(.+)\.dds", "sfo-body"),
    ("mtf.sfo-face", "Skin Feature Overlays (Face)", "Face", "SFO/Face", r"(.+)(?<! M)\.dds", "sfo-face"),
    ("mtf.sfo-hands", "Skin Feature Overlays (Hands)", "Hands", "SFO/Hands", r"(.+)\.dds", "sfo-hands"),
    ("mtf.wp-body", "Warrior Paints (Body)", "Body", "WP", r"(.+)(?<!_UNP)_femalebody\.dds", "wp-body"),
    ("mtf.wp-face", "Warrior Paints (Face)", "Face", "WP", r"(.+)_femalehead\.dds", "wp-head"),
    ("mtf.tc-body", "TC Paints (Body)", "Body", "TC/NA", r"(.+)(?<!_UNP)_femalebody\.dds", "tc-body"),
    ("mtf.tc-face", "TC Paints (Face)", "Face", "TC/NA", r"(.+)_femalehead\.dds", "tc-head"),
]


def used_overlays(node, owner="", out=None) -> dict[tuple[str, str], set[str]]:
    """(kind, name) -> ids of the mutations that list it."""
    out = {} if out is None else out
    if isinstance(node, dict):
        owner = node.get("id", owner)
        if "kind" in node and "name" in node:
            if node["name"].startswith("overlays/SFO/Hands/"):
                node = {"kind": "sfo-hands", "name": node["name"].rsplit("/", 1)[1]}
            out.setdefault((node["kind"], node["name"].removesuffix(".dds")), set()).add(str(owner))
        for value in node.values():
            used_overlays(value, owner, out)
    elif isinstance(node, list):
        for value in node:
            used_overlays(value, owner, out)
    return out


def subject(name: str) -> str:
    for word, tag in (("Burn", "burn scar"), ("Scar", "scar"), ("Birthmark", "birthmark"),
                      ("Freckles", "freckles"), ("Mole", "mole"), ("Stretch", "stretch marks")):
        if word in name:
            return tag
    return "paint"


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", type=Path, default=Path(GAME) / "Data")
    data = ap.parse_args().data
    out_dir = data / VISUALS
    if not out_dir.is_dir():
        raise SystemExit(f"Magic Tattoos Framework visuals folder not found: {out_dir}")

    used = used_overlays(json.loads(MUTATIONS.read_text(encoding="utf-8")))
    for pack_id, label, area, folder, pattern, kind in PACKS:
        src = data / "textures" / OVERLAYS / folder
        entries = []
        files = sorted(src.glob("*.dds"), key=lambda p: [
            int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", p.name)])
        for f in files:
            m = re.fullmatch(pattern, f.name, re.IGNORECASE)
            if not m:
                continue
            name = m[1]
            pretty = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", name.replace("_", " "))
            muts = sorted(used.get((kind, name), ()))
            entries.append({
                "id": re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-"),
                "label": pretty,
                "layers": [{"texture": f"{OVERLAYS}/{folder}/{f.name}".replace("/", "\\")}],
                "tags": {
                    "subject": subject(name),
                    "style": "used by NFF Adventures" if muts else "unused by NFF Adventures",
                    "placement": area.lower(),
                },
                "description": f"{pretty}." + (f" NFF Adventures: {', '.join(muts)}." if muts else ""),
            })
        if not entries:
            print(f"skip {pack_id}: no textures in {src}")
            continue
        doc = {"schemaVersion": 3, "packId": pack_id, "label": label, "area": area, "entries": entries}
        # Temp + rename: never write through a Vortex hardlink.
        target = out_dir / f"{pack_id}.json"
        tmp = target.with_suffix(".tmp")
        tmp.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        os.replace(tmp, target)
        in_use = sum(e["tags"]["style"].startswith("used") for e in entries)
        print(f"{target.name}: {len(entries)} entries, {in_use} used")


if __name__ == "__main__":
    main()
