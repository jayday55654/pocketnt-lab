#!/usr/bin/env bash
# Upload files to a GitHub branch in one commit, keeping executable bits.
# Usage: scripts/github-upload.sh <branch> <message> <file>...
# A path missing from the worktree is deleted on the branch.
set -euo pipefail

usage() {
  echo "usage: $0 <branch> <message> <file>...   (missing files are deleted)" >&2
  exit 2
}

[ "$#" -ge 3 ] || usage
BRANCH="$1"
MESSAGE="$2"
shift 2

TOKEN="${GH_TOKEN:-${GITHUB_TOKEN:-}}"
if [ -z "$TOKEN" ]; then
  echo "GH_TOKEN or GITHUB_TOKEN is required" >&2
  exit 2
fi

REMOTE_URL="$(git remote get-url origin)"
REPO_PATH="${REMOTE_URL%.git}"
if [[ "$REPO_PATH" =~ github\.com[:/]([^/]+)/([^/]+)$ ]]; then
  OWNER="${BASH_REMATCH[1]}"
  REPO="${BASH_REMATCH[2]}"
else
  echo "origin is not a GitHub URL: $REMOTE_URL" >&2
  exit 2
fi

API_URL="${GITHUB_API_URL:-https://api.github.com}"
export TOKEN OWNER REPO BRANCH MESSAGE API_URL

python3 - "$@" <<'PY'
import base64
import json
import os
import subprocess
import sys
import urllib.error
import urllib.request

token = os.environ["TOKEN"]
owner = os.environ["OWNER"]
repo = os.environ["REPO"]
branch = os.environ["BRANCH"]
message = os.environ["MESSAGE"]
api = os.environ["API_URL"].rstrip("/")
paths = sys.argv[1:]


def call(method, path, payload=None):
    data = None if payload is None else json.dumps(payload).encode()
    req = urllib.request.Request(
        f"{api}/repos/{owner}/{repo}{path}",
        data=data,
        method=method,
        headers={
            "Authorization": f"Bearer {token}",
            "Accept": "application/vnd.github+json",
            "Content-Type": "application/json",
            "X-GitHub-Api-Version": "2022-11-28",
        },
    )
    try:
        with urllib.request.urlopen(req) as resp:
            body = resp.read().decode()
            return json.loads(body) if body else {}
    except urllib.error.HTTPError as err:
        sys.exit(f"GitHub API {method} {path} failed: HTTP {err.code} {err.read().decode(errors='replace')}")


def local_mode(path):
    out = subprocess.run(
        ["git", "ls-files", "-s", "--", path], capture_output=True, text=True
    ).stdout.strip()
    if out:
        mode = out.split()[0]
        if mode in ("100644", "100755"):
            return mode
    return "100755" if os.access(path, os.X_OK) else "100644"


ref = call("GET", f"/git/ref/heads/{branch}")
head = ref["object"]["sha"]
base_tree = call("GET", f"/git/commits/{head}")["tree"]["sha"]

entries = []
expected = {}
for raw in paths:
    path = raw.rstrip("/")
    if os.path.isfile(path):
        content = base64.b64encode(open(path, "rb").read()).decode()
        blob = call("POST", "/git/blobs", {"content": content, "encoding": "base64"})
        mode = local_mode(path)
        entries.append({"path": path, "mode": mode, "type": "blob", "sha": blob["sha"]})
        expected[path] = (mode, blob["sha"])
    elif os.path.exists(path):
        sys.exit(f"not a regular file: {path}")
    else:
        entries.append({"path": path, "mode": "100644", "type": "blob", "sha": None})
        expected[path] = None

if not entries:
    sys.exit("no files given")

tree = call("POST", "/git/trees", {"base_tree": base_tree, "tree": entries})
verify = call("GET", f"/git/trees/{tree['sha']}?recursive=1")
got = {
    e["path"]: (e["mode"], e["sha"])
    for e in verify.get("tree", [])
    if e.get("type") == "blob"
}
for path, want in expected.items():
    if got.get(path) != want:
        sys.exit(f"tree verification failed for {path}: expected {want}, got {got.get(path)}")

commit = call(
    "POST",
    "/git/commits",
    {"message": message, "tree": tree["sha"], "parents": [head]},
)
call("PATCH", f"/git/refs/heads/{branch}", {"sha": commit["sha"], "force": False})

print(f"Uploaded {len(entries)} path(s) to {owner}/{repo}@{branch} in commit {commit['sha']}")
for path, want in sorted(expected.items()):
    print(f"  {'delete' if want is None else want[0]} {path}")
PY
