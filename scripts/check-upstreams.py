#!/usr/bin/env python3
"""Check pinned upstream components against GitHub Releases.

Reads config/upstreams.json (stdlib only: urllib, json, os, sys).
Default output is a Markdown summary table. Use --json for machine-readable
output. GITHUB_TOKEN is used when present to avoid low anonymous rate limits.
API/network errors are reported honestly as CHECK_FAILED, never as UP_TO_DATE.
Exit status is non-zero only for a malformed config.

Advisory entries with watch_releases=true (for example everettjf/PocketNT)
are checked for new releases only so the weekly issue can list feature ideas.
They stay advisory-only (feature-parity reference only - do not copy code) and
never become dependencies or automatic bumps.

When GITHUB_OUTPUT is set, the script appends:
  has_updates=true|false
  has_check_failures=true|false
  update_count=<n>
"""

import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

API_ROOT = "https://api.github.com"
DEFAULT_CONFIG = Path(__file__).resolve().parent.parent / "config" / "upstreams.json"
REQUIRED_FIELDS = (
    "name",
    "repo",
    "pinned_tag",
    "pinned_sha",
    "license",
    "milestone",
    "update_channel",
)
HEX40 = re.compile(r"^[0-9a-f]{40}$")

# Release-note topics the weekly watcher highlights for PocketNT Lab.
PRIORITY_PATTERNS = (
    ("CPU translation / dynarec", re.compile(
        r"dynarec|\bbox64\b|\bfex\b|\bjit\b|translat|arm64ec|wow64|"
        r"instruction|emulat", re.I)),
    ("16 KB page size", re.compile(r"16\s?kb|16k|page[-_ ]?size", re.I)),
    ("Vulkan / DXVK / VKD3D-Proton", re.compile(
        r"vulkan|dxvk|vkd3d|\bd3d1[12]\b|\bdxil\b|spir-?v|shader|"
        r"descriptor", re.I)),
    ("NTSync", re.compile(r"ntsync|nt sync", re.I)),
    ("Frame pacing", re.compile(
        r"frame[-_ ]?pac|frametime|vsync|refresh rate|stutter|latency", re.I)),
    ("Shader cache", re.compile(
        r"shader[-_ ]?cache|pipeline cache|\bpso\b|state cache", re.I)),
    ("Networking / online multiplayer", re.compile(
        r"\budp\b|\btcp\b|socket|network|online|multiplayer|\bdns\b|"
        r"ipv6|\btls\b|ca cert|certificate|wi-?fi|\b5g\b|reconnect|"
        r"latency|\bping\b", re.I)),
    ("Controller / USB / Bluetooth", re.compile(
        r"controller|gamepad|xinput|dinput|\bsdl\b|\busb\b|bluetooth|"
        r"\bhid\b|joystick", re.I)),
)

UPDATE_STATUSES = ("UPDATE_AVAILABLE", "ADVISORY_UPDATE")


class ConfigError(Exception):
    """Raised when config/upstreams.json is malformed."""


def validate_config(data):
    if not isinstance(data, dict):
        raise ConfigError("top-level JSON value must be an object")
    components = data.get("components")
    if not isinstance(components, list) or not components:
        raise ConfigError("'components' must be a non-empty list")
    seen_ids = set()
    validated = []
    for index, entry in enumerate(components, start=1):
        label = f"components[{index}]"
        if not isinstance(entry, dict):
            raise ConfigError(f"{label} must be an object")
        for field in REQUIRED_FIELDS:
            if field not in entry:
                raise ConfigError(f"{label}: missing required field '{field}'")
        name = entry["name"]
        if not isinstance(name, str) or not name.strip():
            raise ConfigError(f"{label}: 'name' must be a non-empty string")
        advisory = entry.get("advisory", False)
        if not isinstance(advisory, bool):
            raise ConfigError(f"{label} ({name}): 'advisory' must be true or false")
        if "watch_releases" in entry and not isinstance(entry["watch_releases"], bool):
            raise ConfigError(f"{label} ({name}): 'watch_releases' must be true or false")
        repo = entry["repo"]
        if repo is not None:
            if not isinstance(repo, str):
                raise ConfigError(f"{label} ({name}): 'repo' must be 'owner/name' or null")
            parts = repo.split("/")
            if len(parts) != 2 or not all(parts) or any(c.isspace() for c in repo):
                raise ConfigError(f"{label} ({name}): 'repo' must be 'owner/name' or null")
        elif not advisory:
            raise ConfigError(f"{label} ({name}): 'repo' is required unless advisory is true")
        pinned_tag = entry["pinned_tag"]
        if not isinstance(pinned_tag, str) or not pinned_tag.strip():
            raise ConfigError(f"{label} ({name}): 'pinned_tag' must be a non-empty string")
        pinned_sha = entry["pinned_sha"]
        if pinned_sha is not None:
            if not isinstance(pinned_sha, str) or not HEX40.match(pinned_sha):
                raise ConfigError(
                    f"{label} ({name}): 'pinned_sha' must be null or a 40-character lowercase hex SHA"
                )
        for field in ("license", "milestone", "update_channel"):
            value = entry[field]
            if not isinstance(value, str) or not value.strip():
                raise ConfigError(f"{label} ({name}): '{field}' must be a non-empty string")
        if entry["update_channel"] not in ("stable", "preview", "nightly"):
            raise ConfigError(
                f"{label} ({name}): 'update_channel' must be stable, preview, or nightly"
            )
        if advisory and not (entry.get("tracking_url") or repo):
            raise ConfigError(
                f"{label} ({name}): advisory entries need 'tracking_url' or 'repo'"
            )
        if entry.get("watch_releases") and not repo:
            raise ConfigError(
                f"{label} ({name}): 'watch_releases' needs a GitHub 'repo'"
            )
        entry_id = entry.get("id") or name.lower().replace(" ", "-")
        if entry_id in seen_ids:
            raise ConfigError(f"{label} ({name}): duplicate id '{entry_id}'")
        seen_ids.add(entry_id)
        validated.append(entry)
    return validated


def github_request(path, token, timeout):
    url = API_ROOT + path
    headers = {
        "Accept": "application/vnd.github+json",
        "User-Agent": "pocketnt-lab-upstream-watch",
        "X-GitHub-Api-Version": "2022-11-28",
    }
    if token:
        headers["Authorization"] = "Bearer " + token
    request = urllib.request.Request(url, headers=headers)
    try:
        with urllib.request.urlopen(request, timeout=timeout) as response:
            return json.loads(response.read().decode("utf-8")), None
    except urllib.error.HTTPError as exc:
        try:
            body = exc.read().decode("utf-8", "replace").strip()
        except OSError:
            body = ""
        detail = body[:500] if body else ""
        message = f"HTTP {exc.code} {exc.reason}"
        if detail:
            message += f": {detail}"
        return None, message
    except (urllib.error.URLError, TimeoutError, OSError, json.JSONDecodeError) as exc:
        return None, f"{type(exc).__name__}: {exc}"


def classify_release_notes(text):
    """Return (priority_flags, highlight_lines) for release-note text."""
    flags = []
    highlights = []
    if not isinstance(text, str) or not text.strip():
        return flags, highlights
    for label, pattern in PRIORITY_PATTERNS:
        if pattern.search(text):
            flags.append(label)
    for raw in text.splitlines():
        line = re.sub(r"^\s*(?:[-*#>]+|\d+[.)])\s*", "", raw).strip()
        if not line:
            continue
        if any(pattern.search(line) for _, pattern in PRIORITY_PATTERNS):
            if len(line) > 160:
                line = line[:157] + "..."
            if line not in highlights:
                highlights.append(line)
        if len(highlights) >= 5:
            break
    return flags, highlights


def check_component(entry, token, timeout):
    name = entry["name"]
    repo = entry["repo"]
    pinned_tag = entry["pinned_tag"]
    advisory = entry.get("advisory", False)
    watch = entry.get("watch_releases", False)
    base = {
        "id": entry.get("id") or name.lower().replace(" ", "-"),
        "name": name,
        "repo": repo,
        "pinned_tag": pinned_tag,
        "pinned_sha": entry["pinned_sha"],
        "license": entry["license"],
        "milestone": entry["milestone"],
        "update_channel": entry["update_channel"],
        "target": entry.get("target"),
        "advisory": advisory,
        "watch_releases": watch,
        "tracking_url": entry.get("tracking_url"),
        "note": entry.get("note"),
        "priority_flags": [],
        "priority_highlights": [],
    }
    if advisory and not (watch and repo):
        tracking = entry.get("tracking_url") or (
            f"https://github.com/{repo}" if repo else ""
        )
        base.update(
            {
                "latest_tag": "manual tracking",
                "latest_release_url": tracking,
                "published_at": None,
                "status": "ADVISORY",
                "error": None,
            }
        )
        return base
    data, error = github_request(
        f"/repos/{urllib.parse.quote(repo, safe='/')}/releases/latest",
        token,
        timeout,
    )
    if error is not None:
        print(f"CHECK_FAILED {name} ({repo}): {error}", file=sys.stderr)
        base.update(
            {
                "latest_tag": None,
                "latest_release_url": f"https://github.com/{repo}/releases",
                "published_at": None,
                "status": "CHECK_FAILED",
                "error": error,
            }
        )
        return base
    latest_tag = data.get("tag_name")
    if not isinstance(latest_tag, str) or not latest_tag:
        error = "GitHub release response has no tag_name"
        print(f"CHECK_FAILED {name} ({repo}): {error}", file=sys.stderr)
        base.update(
            {
                "latest_tag": None,
                "latest_release_url": f"https://github.com/{repo}/releases",
                "published_at": None,
                "status": "CHECK_FAILED",
                "error": error,
            }
        )
        return base
    if advisory:
        status = "ADVISORY_UP_TO_DATE" if latest_tag == pinned_tag else "ADVISORY_UPDATE"
    else:
        status = "UP_TO_DATE" if latest_tag == pinned_tag else "UPDATE_AVAILABLE"
    notes = "\n".join(
        str(part) for part in (data.get("name"), data.get("body")) if part
    )
    flags, highlights = classify_release_notes(notes)
    base.update(
        {
            "latest_tag": latest_tag,
            "latest_release_url": data.get("html_url")
            or f"https://github.com/{repo}/releases/tag/{urllib.parse.quote(latest_tag)}",
            "published_at": data.get("published_at"),
            "status": status,
            "error": None,
            "priority_flags": flags,
            "priority_highlights": highlights,
        }
    )
    return base


def markdown_summary(results):
    lines = [
        "# Upstream component check",
        "",
        "| Component | Pinned version | Latest upstream version | Status | Release URL |",
        "| --- | --- | --- | --- | --- |",
    ]
    for item in results:
        name = item["name"]
        if item["repo"]:
            name += f" (`{item['repo']}`)"
        latest = item["latest_tag"] if item["latest_tag"] else "-"
        url = item["latest_release_url"] or ""
        url_cell = f"[release]({url})" if url else "-"
        lines.append(
            f"| {name} | `{item['pinned_tag']}` | `{latest}` | {item['status']} | {url_cell} |"
        )
    lines.extend(
        [
            "",
            "`pinned_sha: null` entries are tag-tracked only until a verified SHA is integrated.",
            "Advisory entries are never installed or auto-merged. PocketNT is advisory-only:",
            "feature-parity reference only - do not copy code.",
        ]
    )
    updates = [item for item in results if item["status"] in UPDATE_STATUSES]
    if updates:
        lines.extend(["", "## Updates available", ""])
        for item in updates:
            suffix = (
                " [advisory: feature-parity reference only - do not copy code]"
                if item.get("advisory")
                else ""
            )
            lines.append(
                f"- **{item['name']}**: `{item['pinned_tag']}` -> `{item['latest_tag']}` "
                f"({item['latest_release_url']}){suffix}"
            )
        priority = [
            item for item in updates
            if item.get("priority_flags") or item.get("priority_highlights")
        ]
        if priority:
            lines.extend(["", "## Priority release notes", ""])
            for item in priority:
                flags = ", ".join(item.get("priority_flags") or []) or "none"
                lines.append(f"- **{item['name']}**: {flags}")
                for highlight in item.get("priority_highlights") or []:
                    lines.append(f"  - {highlight}")
    failures = [item for item in results if item["status"] == "CHECK_FAILED"]
    if failures:
        lines.extend(["", "## Check failures", ""])
        for item in failures:
            lines.append(f"- **{item['name']}**: {item['error']}")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--config", default=str(DEFAULT_CONFIG))
    parser.add_argument("--json", action="store_true", help="emit JSON instead of Markdown")
    parser.add_argument("--timeout", type=float, default=20.0)
    args = parser.parse_args()

    try:
        raw = Path(args.config).read_text(encoding="utf-8")
        data = json.loads(raw)
        components = validate_config(data)
    except (OSError, json.JSONDecodeError, ConfigError) as exc:
        print(f"CONFIG_ERROR: {exc}", file=sys.stderr)
        return 2

    token = os.environ.get("GITHUB_TOKEN") or ""
    results = [check_component(entry, token, args.timeout) for entry in components]
    has_updates = any(item["status"] in UPDATE_STATUSES for item in results)
    has_failures = any(item["status"] == "CHECK_FAILED" for item in results)
    update_count = sum(1 for item in results if item["status"] in UPDATE_STATUSES)

    github_output = os.environ.get("GITHUB_OUTPUT")
    if github_output:
        with open(github_output, "a", encoding="utf-8") as output:
            output.write(f"has_updates={'true' if has_updates else 'false'}\n")
            output.write(f"has_check_failures={'true' if has_failures else 'false'}\n")
            output.write(f"update_count={update_count}\n")

    if args.json:
        payload = {
            "generated_at": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "has_updates": has_updates,
            "has_check_failures": has_failures,
            "update_count": update_count,
            "results": results,
        }
        print(json.dumps(payload, indent=2))
    else:
        print(markdown_summary(results), end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
