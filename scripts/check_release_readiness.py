#!/usr/bin/env python3
"""Fail closed on v1.2.2 candidate release/documentation inconsistencies.

Safe to run before merge; never creates a tag, GitHub Release or artifact.
"""
import json
import runpy
from pathlib import Path

root = Path(__file__).resolve().parents[1]
version = runpy.run_path(str(root / "scripts/package.py"))["VERSION"]
if version != "1.2.2":
    raise SystemExit(f"Unexpected candidate version: {version}")

main = (root / "README.md").read_text(encoding="utf-8")
installer = (root / "packaging/README-combined.md").read_text(encoding="utf-8")
notes = (root / "docs/releases" / f"v{version}.md").read_text(encoding="utf-8")
release_workflow = (root / ".github/workflows/release.yml").read_text(encoding="utf-8")
logger = (root / "src/plugin_log.hpp").read_text(encoding="utf-8")
config = json.loads((root / "config.example.json").read_text(encoding="utf-8"))

def expect(what, conditions):
    missing = [name for name, ok in conditions if not ok]
    if missing:
        raise SystemExit(f"{what} pre-release check failed: " + ", ".join(missing))

expect("README.md", [
    ("candidate version", "v1.2.2" in main),
    ("four-stage route", "真实遮挡世界歌词" in main and "普通世界歌词" in main),
    ("font settings", "lyricFont" in main and "歌词字体" in main),
    ("custom TTF", ".ttf" in main),
    ("custom OTF", ".otf" in main),
    ("custom TTC", ".ttc" in main),
    ("config backup", "config.json" in main),
    ("install path", "bin/neko/plugins/L4D2DangoMusic.dll" in main),
    ("v1.2.2 stable title", "> 当前稳定版：[v1.2.2]" in main),
    ("v1.2.2 published release URL", "releases/tag/v1.2.2" in main),
    ("v1.2.2 installer URL", "releases/download/v1.2.2/L4D2DangoMusic-1.2.2-l4n.zip" in main),
    ("not still pending", "v1.2.2 尚未创建" not in main and "v1.2.2 目前仅提供候选" not in main),
    ("VAC disclosure", "VAC" in main),
])
expect("installer README", [
    ("template version marker", "@VERSION@" in installer),
    ("world-follow section", "四级世界跟随歌词" in installer),
    ("font selection", "歌词字体" in installer and "TTF/OTF/TTC" in installer),
    ("config migration", "config.json" in installer),
    ("source link marker", "@SOURCE_URL@" in installer),
    ("disclaimer marker", "@DISCLAIMER@" in installer),
    ("no v1.2.1 release heading", "## v1.2.1 更新重点" not in installer),
])
expect("release notes", [
    ("heading", "v1.2.2" in notes),
    ("WorldFollow", "四级兼容链" in notes),
    ("fonts", "TTF/OTF/TTC" in notes),
    ("honest failure scope", "真实深度异常" in notes),
])
expect("release workflow", [
    ("manual trigger", "  workflow_dispatch:" in release_workflow),
    ("no automatic push trigger", "\n  push:" not in release_workflow),
    ("explicit publish approval", "RELEASE_CONFIRMATION" in release_workflow),
    ("preexisting tag verified", "refs/tags/" in release_workflow),
    ("tag must point to main", "refs/remotes/origin/main" in release_workflow),
    ("release package checks", "sha256sum -c" in release_workflow),
])
expect("runtime log prefix", [
    ("current version", f'L4D2DangoMusic {version} [' in logger),
    ("no stale v1.2.1 runtime prefix", 'L4D2DangoMusic 1.2.1 [' not in logger),
])
expect("default config", [
    ("world follow disabled", config["worldFollow"] is False),
    ("no-depth fallback enabled", config["worldFollowNoDepthFallback"] is True),
    ("font default", config["lyricFont"]["face"] == "Microsoft YaHei"),
    ("no private default font", config["lyricFont"]["file"] == ""),
    ("network discovery default off", config["steamSync"]["discover"] is False),
])
print("Passed: v1.2.2 source README, installer README, release notes, production log version, config defaults and manual publication gate")
