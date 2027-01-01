#!/usr/bin/env python3
"""Offline unit checks for scripts/check-upstreams.py and config/upstreams.json."""

import importlib.util
import json
import sys
from pathlib import Path

sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location(
    "check_upstreams", ROOT / "scripts" / "check-upstreams.py"
)
cu = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cu)

checks = 0
failures = 0


def check(cond, msg):
    global checks, failures
    checks += 1
    if not cond:
        failures += 1
        print(f"FAIL: {msg}")


def main():
    data = json.loads((ROOT / "config" / "upstreams.json").read_text(encoding="utf-8"))
    components = cu.validate_config(data)
    by_id = {c["id"]: c for c in components}
    check(len(components) == 9, "nine configured components")
    pocket = by_id.get("pocketnt-advisory")
    check(pocket is not None, "PocketNT advisory entry present")
    if pocket:
        check(pocket["advisory"] is True, "PocketNT advisory flag")
        check(pocket["watch_releases"] is True, "PocketNT release watch enabled")
        check(pocket["repo"] == "everettjf/PocketNT", "PocketNT repo")
        check(pocket["license"] == "GPL-3.0", "PocketNT license GPL-3.0")
        check(
            pocket["note"] == "feature-parity reference only — do not copy code",
            "PocketNT advisory note exact text",
        )
        check(pocket["pinned_tag"] == "v0.6.2", "PocketNT pinned tag")
        check(
            pocket["pinned_sha"] == "bca8a4948c8decd27fad4ef3e7fe2a94b69e658d",
            "PocketNT exact v0.6.2 reference SHA",
        )
    for cid in ("box64", "fex", "proton-wine", "dxvk", "vkd3d-proton", "sdl3"):
        check(cid in by_id and by_id[cid]["advisory"] is False, f"{cid} non-advisory")
        check(cid in by_id and by_id[cid]["pinned_sha"] is None or cid in (
            "box64", "fex", "proton-wine"), f"{cid} SHA state honest")

    notes = "\n".join(
        [
            "- Dynarec boost for Box64 and FEX CPU translation",
            "- Fixed 16 KB page size and 16k alignment",
            "- Vulkan DXVK VKD3D-Proton crash fix, shader cache and pipeline cache",
            "- NTSync support",
            "- Improved frame pacing and vsync latency",
            "- UDP socket stability, DNS IPv6 TLS CA certs, Wi-Fi 5G reconnect",
            "- Controller gamepad xinput, USB and Bluetooth fixes",
        ]
    )
    flags, highlights = cu.classify_release_notes(notes)
    for label in (
        "CPU translation / dynarec",
        "16 KB page size",
        "Vulkan / DXVK / VKD3D-Proton",
        "NTSync",
        "Frame pacing",
        "Shader cache",
        "Networking / online multiplayer",
        "Controller / USB / Bluetooth",
    ):
        check(label in flags, f"priority flag detected: {label}")
    check(len(highlights) >= 5, "priority highlight lines extracted")
    check(cu.classify_release_notes("") == ([], []), "empty notes give no flags")

    calls = []

    def fake_request(path, token, timeout):
        calls.append(path)
        if "/doitsujin/dxvk/" in path:
            return {
                "tag_name": "v3.3.0",
                "name": "DXVK 3.3",
                "body": "Improved 16 KB page size support and Vulkan frame pacing.",
                "html_url": "https://example.invalid/dxvk-3.3",
            }, None
        if "/everettjf/PocketNT/" in path:
            return {
                "tag_name": "v0.6.3",
                "name": "PocketNT 0.6.3",
                "body": "UDP socket stability fix and controller Bluetooth fixes.",
                "html_url": "https://example.invalid/pocketnt-0.5.8",
            }, None
        if "/libsdl-org/SDL/" in path:
            return None, "HTTP 500 server error"
        if "/ptitSeb/box64/" in path:
            return {"tag_name": "v0.4.6", "name": "Stability release", "body": ""}, None
        return None, "unexpected request " + path

    original = cu.github_request
    cu.github_request = fake_request
    try:
        dxvk = cu.check_component(by_id["dxvk"], "", 1.0)
        check(dxvk["status"] == "UPDATE_AVAILABLE", "dxvk update detected")
        check("16 KB page size" in dxvk["priority_flags"], "dxvk 16 KB highlight")
        check("Frame pacing" in dxvk["priority_flags"], "dxvk frame pacing highlight")
        check(len(dxvk["priority_highlights"]) >= 1, "dxvk highlight lines")

        pnt = cu.check_component(by_id["pocketnt-advisory"], "", 1.0)
        check(pnt["status"] == "ADVISORY_UPDATE", "PocketNT advisory update detected")
        check(pnt["advisory"] is True, "PocketNT result stays advisory")
        check(
            "Networking / online multiplayer" in pnt["priority_flags"],
            "PocketNT networking highlight",
        )
        check(
            "Controller / USB / Bluetooth" in pnt["priority_flags"],
            "PocketNT controller highlight",
        )
        check(len(pnt["priority_highlights"]) >= 1, "PocketNT highlight lines")

        sdl = cu.check_component(by_id["sdl3"], "", 1.0)
        check(sdl["status"] == "CHECK_FAILED" and "HTTP 500" in sdl["error"],
              "network error reported as CHECK_FAILED")

        box = cu.check_component(by_id["box64"], "", 1.0)
        check(box["status"] == "UP_TO_DATE", "up-to-date release reported")
        check(box["priority_flags"] == [], "empty notes give empty flags")

        before = len(calls)
        mesa = cu.check_component(by_id["mesa-turnip-panvk"], "", 1.0)
        check(mesa["status"] == "ADVISORY", "manual advisory entry")
        check(len(calls) == before, "manual advisory entry makes no API call")
        ntsync = cu.check_component(by_id["ntsync-android"], "", 1.0)
        check(ntsync["status"] == "ADVISORY", "ntsync manual advisory entry")

        summary = cu.markdown_summary([dxvk, pnt, sdl, box, mesa, ntsync])
        check("Priority release notes" in summary, "summary has priority section")
        check("feature-parity reference only - do not copy code" in summary,
              "summary marks PocketNT advisory")
        check("CHECK_FAILED" in summary, "summary reports failure")
    finally:
        cu.github_request = original

    bad = json.loads((ROOT / "config" / "upstreams.json").read_text(encoding="utf-8"))
    bad["components"][-1]["watch_releases"] = "yes"
    try:
        cu.validate_config(bad)
        check(False, "invalid watch_releases rejected")
    except cu.ConfigError:
        check(True, "invalid watch_releases rejected")

    if failures:
        print(f"check-upstreams-test: {failures} failures out of {checks} checks")
        return 1
    print(f"check-upstreams-test: {checks} checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
